// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings-config.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>

namespace settings_config {

std::string trim(const std::string &s) {
  auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == s.npos ? "" : s.substr(a, b - a + 1);
}

static std::string lowerAscii(std::string text) {
  for (char &ch : text)
    if (ch >= 'A' && ch <= 'Z')
      ch = char(ch - 'A' + 'a');
  return text;
}

IniKey iniKey(const std::string &section, const std::string &key, bool mupen) {
  return mupen ? IniKey{lowerAscii(section), lowerAscii(key)} : IniKey{section, key};
}

// Mupen64Plus keeps the first assignment, ignoring case. Holly reads the last.
Entries iniEntries(const std::string &source, bool mupen) {
  Entries entries;
  std::string section;
  for (size_t a = 0; a < source.size();) {
    auto b = source.find('\n', a);
    if (b == source.npos)
      b = source.size();
    auto end = b;
    if (end > a && source[end - 1] == '\r')
      --end;
    auto line = trim(source.substr(a, end - a));
    const auto closing = line.find(']');
    if (!line.empty() && line.front() == '[' && closing != line.npos &&
        (!mupen || line.back() == ']')) {
      section = mupen ? trim(line.substr(1, line.size() - 2)) : line.substr(1, closing - 1);
    } else if (!line.empty() && line[0] != ';' && line[0] != '#') {
      auto eq = source.find('=', a);
      if (eq < end) {
        auto key = trim(source.substr(a, eq - a));
        auto pos = eq + 1;
        while (pos < end && (source[pos] == ' ' || source[pos] == '\t'))
          ++pos;
        if (!key.empty()) {
          Entry entry{trim(source.substr(pos, end - pos)), pos, end};
          auto id = iniKey(section, key, mupen);
          if (mupen)
            entries.try_emplace(std::move(id), std::move(entry));
          else
            entries.insert_or_assign(std::move(id), std::move(entry));
        }
      }
    }
    a = b + 1;
  }
  return entries;
}

void validateValue(const std::string &kind, const std::vector<std::string> &choices,
                   const std::string &value) {
  if (kind == "enum" &&
      std::find(choices.begin(), choices.end(), value) == choices.end())
    throw std::runtime_error("Choose a listed value.");
  if (kind == "integer") {
    long long n;
    auto parsed =
        std::from_chars(value.data(), value.data() + value.size(), n);
    if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
      throw std::runtime_error("Enter a whole number.");
  }
  if (kind == "number" || kind == "float") {
    std::istringstream in(value);
    double n;
    if (!(in >> n) || !in.eof() || !std::isfinite(n))
      throw std::runtime_error("Enter a finite number.");
  }
}

bool mupenBool(const std::string &value) {
  const auto text = trim(value);
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"')
    return lowerAscii(text.substr(1, text.size() - 2)) == "true";
  if (lowerAscii(text) == "true")
    return true;

  // Match Mupen64Plus's INI type inference before reading the value as a bool.
  float number;
  char extra;
  if (std::sscanf(text.c_str(), "%f %c", &number, &extra) != 1)
    return false;
  if (text.find(std::localeconv()->decimal_point) != text.npos)
    return number != 0;
  return static_cast<int>(std::strtol(text.c_str(), nullptr, 10)) != 0;
}

std::string mupenLiteral(const std::string &kind, const std::string &value) {
  if (kind != "enum" && kind != "string")
    return value;
  if (value.find('"') != value.npos || value.find('\n') != value.npos)
    throw std::runtime_error("This value cannot contain quotes or line breaks.");
  const bool number = !value.empty() && value.find_first_not_of("-0123456789.") == value.npos;
  return number ? value : "\"" + value + "\"";
}

std::string insertAssignment(std::string source, const std::string &section, const std::string &key,
                             const std::string &literal, bool toml, bool mupen) {
  const auto nl = source.find("\r\n") == source.npos ? "\n" : "\r\n";
  const auto heading = "[" + section + "]";
  const auto assignment = key + " = " + literal + nl;
  for (std::size_t a = 0; a < source.size();) {
    auto b = source.find('\n', a);
    if (b == source.npos)
      b = source.size();
    auto line = trim(source.substr(a, b - a));
    const bool mupenSection = mupen && line.size() >= 2 && line.front() == '[' &&
        line.back() == ']' && lowerAscii(trim(line.substr(1, line.size() - 2))) == lowerAscii(section);
    if (mupenSection || line == heading ||
        (toml && line.compare(0, heading.size(), heading) == 0 &&
         trim(line.substr(heading.size())).compare(0, 1, "#") == 0)) {
      source.insert(std::min(b + 1, source.size()),
                    (b == source.size() ? std::string(nl) : "") + assignment);
      return source;
    }
    a = b + 1;
  }
  return source + nl + heading + nl + assignment;
}

std::string setIniValue(std::string source, const Entries &entries, const std::string &section,
                        const std::string &key, const std::string &literal, bool mupen) {
  const auto it = entries.find(iniKey(section, key, mupen));
  if (it == entries.end())
    return insertAssignment(std::move(source), section, key, literal, false, mupen);
  source.replace(it->second.start, it->second.end - it->second.start, literal);
  return source;
}

void validateMupenChoiceEdit(const Entries &before, const Entries &after, const std::string &section,
                             const std::string &key, const std::vector<std::string> &choices) {
  const auto id = iniKey(section, key, true);
  const auto next = after.find(id);
  if (next == after.end())
    return;
  const auto prev = before.find(id);
  if (prev == before.end() || next->second.value != prev->second.value) {
    try {
      validateValue("enum", choices, next->second.value);
    } catch (const std::runtime_error &) {
      std::string allowed;
      for (const auto &choice : choices)
        allowed += (allowed.empty() ? "" : ", ") + choice;
      throw std::runtime_error(key + " must be one of " + allowed + ".");
    }
  }
}

namespace {

struct YamlLine {
  std::size_t start, end; // the line, without its line break
  std::size_t indent;
  std::string key;        // empty for blank, comment and sequence lines
  std::size_t valueStart, valueEnd;
  bool opensMap;          // "Key:" with nothing after it
};

// Where a mapping key ends: the first ':' followed by a space or the end of the line,
// outside quotes.
std::size_t yamlColon(const std::string &line, std::size_t from) {
  char quote = 0;
  for (std::size_t i = from; i < line.size(); ++i) {
    const char c = line[i];
    if (quote) {
      if (c == quote)
        quote = 0;
      else if (c == '\\' && quote == '"')
        ++i;
    } else if ((c == '"' || c == '\'') && i == from) {
      quote = c;
    } else if (c == ':' && (i + 1 == line.size() || line[i + 1] == ' ' || line[i + 1] == '\t')) {
      return i;
    } else if (c == '#' && i > from && (line[i - 1] == ' ' || line[i - 1] == '\t')) {
      return std::string::npos;
    }
  }
  return std::string::npos;
}

std::vector<YamlLine> yamlLines(const std::string &source) {
  std::vector<YamlLine> lines;
  for (std::size_t a = 0; a <= source.size();) {
    auto b = source.find('\n', a);
    if (b == source.npos)
      b = source.size();
    auto end = b;
    if (end > a && source[end - 1] == '\r')
      --end;
    YamlLine l{a, end, 0, {}, 0, 0, false};
    const std::string line = source.substr(a, end - a);
    const auto first = line.find_first_not_of(' ');
    if (first != std::string::npos && line[first] != '#' && line[first] != '-' && line.compare(first, 3, "---") != 0 &&
        line.compare(first, 3, "...") != 0) {
      l.indent = first;
      const auto colon = yamlColon(line, first);
      if (colon != std::string::npos) {
        l.key = trim(line.substr(first, colon - first));
        if (l.key.size() >= 2 && (l.key.front() == '"' || l.key.front() == '\'') && l.key.back() == l.key.front())
          l.key = yamlValue(l.key);
        auto v = colon + 1;
        while (v < line.size() && (line[v] == ' ' || line[v] == '\t'))
          ++v;
        auto ve = line.size();
        // A plain value ends at a comment; a quoted one at its closing quote.
        if (v < line.size() && (line[v] == '"' || line[v] == '\'')) {
          const char q = line[v];
          for (auto i = v + 1; i < line.size(); ++i) {
            if (line[i] == '\\' && q == '"') {
              ++i;
              continue;
            }
            if (line[i] == q) {
              if (q == '\'' && i + 1 < line.size() && line[i + 1] == '\'') {
                ++i;
                continue;
              }
              ve = i + 1;
              break;
            }
          }
        } else {
          for (auto i = v; i < line.size(); ++i)
            if (line[i] == '#' && i > v && (line[i - 1] == ' ' || line[i - 1] == '\t')) {
              ve = i;
              break;
            }
          while (ve > v && (line[ve - 1] == ' ' || line[ve - 1] == '\t'))
            --ve;
        }
        l.valueStart = a + v;
        l.valueEnd = a + ve;
        l.opensMap = v >= ve;
      }
    }
    lines.push_back(std::move(l));
    if (b == source.size())
      break;
    a = b + 1;
  }
  return lines;
}

std::string joinSection(const std::vector<std::pair<std::size_t, std::string>> &stack) {
  std::string section;
  for (const auto &level : stack)
    section += (section.empty() ? "" : yamlSectionSeparator) + level.second;
  return section;
}

bool yamlPlainSafe(const std::string &value) {
  if (value.empty() || value != trim(value))
    return false;
  if (std::string("-?:,[]{}#&*!|>'\"%@`~").find(value.front()) != std::string::npos)
    return false;
  if (value.find(": ") != value.npos || value.find(" #") != value.npos || value.back() == ':')
    return false;
  for (unsigned char c : value)
    if (c < 0x20)
      return false;
  const auto lower = lowerAscii(value);
  for (const char *word : {"true", "false", "yes", "no", "on", "off", "null", "y", "n"})
    if (lower == word)
      return false;
  // A string that reads as a number must stay a string.
  std::string digits = lower;
  if (!digits.empty() && (digits[0] == '+' || digits[0] == '-'))
    digits.erase(0, 1);
  if (digits == ".inf" || digits == ".nan")
    return false;
  if (digits.size() > 2 && digits[0] == '0' && (digits[1] == 'x' || digits[1] == 'o') &&
      digits.find_first_not_of(digits[1] == 'x' ? "0123456789abcdef" : "01234567", 2) == digits.npos)
    return false;
  char *end = nullptr;
  std::strtod(value.c_str(), &end);
  return end != value.c_str() + value.size();
}

} // namespace

Entries yamlEntries(const std::string &source) {
  Entries entries;
  std::vector<std::pair<std::size_t, std::string>> stack; // indent and name of each open map
  for (const auto &l : yamlLines(source)) {
    if (l.key.empty())
      continue;
    while (!stack.empty() && stack.back().first >= l.indent)
      stack.pop_back();
    if (l.opensMap) {
      stack.emplace_back(l.indent, l.key);
      continue;
    }
    const std::string value = source.substr(l.valueStart, l.valueEnd - l.valueStart);
    // Flow collections, anchors and block scalars are not settings Arcadia edits.
    if (!value.empty() && std::string("[{&*|>!").find(value.front()) != std::string::npos)
      continue;
    entries.insert_or_assign(IniKey{joinSection(stack), l.key}, Entry{value, l.valueStart, l.valueEnd});
  }
  return entries;
}

std::string yamlValue(const std::string &literal) {
  const auto text = trim(literal);
  if (text.size() >= 2 && text.front() == '\'' && text.back() == '\'') {
    std::string out;
    for (std::size_t i = 1; i + 1 < text.size(); ++i) {
      out += text[i];
      if (text[i] == '\'' && text[i + 1] == '\'')
        ++i;
    }
    return out;
  }
  if (text.size() >= 2 && text.front() == '"' && text.back() == '"') {
    std::string out;
    for (std::size_t i = 1; i + 1 < text.size(); ++i) {
      if (text[i] != '\\' || i + 2 >= text.size()) {
        out += text[i];
        continue;
      }
      const char c = text[++i];
      switch (c) {
      case 'n': out += '\n'; break;
      case 't': out += '\t'; break;
      case 'r': out += '\r'; break;
      case '0': out += '\0'; break;
      case 'x':
      case 'u': {
        const std::size_t digits = c == 'x' ? 2 : 4;
        unsigned code = 0;
        if (i + digits < text.size() &&
            std::from_chars(text.data() + i + 1, text.data() + i + 1 + digits, code, 16).ec == std::errc{}) {
          i += digits;
          if (code < 0x80)
            out += char(code);
          else if (code < 0x800) {
            out += char(0xC0 | (code >> 6));
            out += char(0x80 | (code & 0x3F));
          } else {
            out += char(0xE0 | (code >> 12));
            out += char(0x80 | ((code >> 6) & 0x3F));
            out += char(0x80 | (code & 0x3F));
          }
        }
        break;
      }
      default: out += c; break;
      }
    }
    return out;
  }
  return text;
}

std::string yamlLiteral(const std::string &kind, const std::string &value) {
  if (kind == "bool")
    return value == "true" || value == "True" || value == "1" ? "true" : "false";
  if (kind != "enum" && kind != "string")
    return value;
  if (value.find('\n') != value.npos)
    throw std::runtime_error("This value cannot contain line breaks.");
  if (yamlPlainSafe(value))
    return value;
  std::string out = "\"";
  for (const char c : value) {
    if (c == '"' || c == '\\')
      out += '\\';
    out += c;
  }
  return out + "\"";
}

std::string setYamlValue(std::string source, const Entries &entries, const std::string &section,
                         const std::string &key, const std::string &literal) {
  const auto it = entries.find(IniKey{section, key});
  if (it != entries.end()) {
    source.replace(it->second.start, it->second.end - it->second.start, literal);
    return source;
  }

  // Not in the file yet: add it at the end of its map, creating the maps it needs.
  std::vector<std::string> path;
  for (std::size_t a = 0; !section.empty();) {
    const auto b = section.find(yamlSectionSeparator, a);
    path.push_back(section.substr(a, b == section.npos ? b : b - a));
    if (b == section.npos)
      break;
    a = b + std::string(yamlSectionSeparator).size();
  }
  const auto nl = source.find("\r\n") == source.npos ? "\n" : "\r\n";
  const auto lines = yamlLines(source);

  // Find the deepest existing map of the path, and where its block ends.
  std::size_t depth = 0, insertAt = source.size(), childIndent = 0;
  bool found = path.empty();
  {
    std::vector<std::pair<std::size_t, std::string>> stack;
    std::size_t mapLine = std::string::npos;
    for (std::size_t i = 0; i < lines.size(); ++i) {
      const auto &l = lines[i];
      if (l.key.empty())
        continue;
      while (!stack.empty() && stack.back().first >= l.indent)
        stack.pop_back();
      if (!l.opensMap)
        continue;
      stack.emplace_back(l.indent, l.key);
      // Does this map continue the path from the top?
      if (stack.size() <= path.size()) {
        bool matches = true;
        for (std::size_t k = 0; k < stack.size(); ++k)
          matches = matches && stack[k].second == path[k];
        if (matches && stack.size() > depth) {
          depth = stack.size();
          mapLine = i;
        }
      }
    }
    if (mapLine != std::string::npos) {
      // The block runs to the last line indented deeper than the map's own line.
      const auto mapIndent = lines[mapLine].indent;
      std::size_t last = mapLine;
      childIndent = mapIndent + 2;
      bool sawChild = false;
      for (std::size_t i = mapLine + 1; i < lines.size(); ++i) {
        const auto &l = lines[i];
        const bool blank = trim(source.substr(l.start, l.end - l.start)).empty();
        if (blank)
          continue;
        const auto indent = source.find_first_not_of(' ', l.start) - l.start;
        if (indent <= mapIndent)
          break;
        if (!sawChild && !l.key.empty()) {
          childIndent = indent;
          sawChild = true;
        }
        last = i;
      }
      insertAt = std::min(lines[last].end + (source.compare(lines[last].end, 2, "\r\n") == 0 ? 2 : 1), source.size());
      found = depth == path.size();
    }
  }

  std::string text;
  if (insertAt == source.size() && !source.empty() && source.back() != '\n')
    text += nl;
  std::size_t indent = depth == 0 ? 0 : childIndent;
  for (std::size_t k = depth; k < path.size(); ++k) {
    text += std::string(indent, ' ') + path[k] + ":" + nl;
    indent += 2;
  }
  (void)found;
  text += std::string(indent, ' ') + key + ": " + literal + nl;
  source.insert(insertAt, text);
  return source;
}

} // namespace settings_config
