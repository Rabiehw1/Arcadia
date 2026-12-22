// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings-config.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cctype>
#include <clocale>
#include <cstdio>
#include <cstdlib>
#include <sstream>
#include <stdexcept>
#include <locale>
#include <set>
#include <yaml-cpp/yaml.h>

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

// Keep every occurrence available to list-valued profiles such as Wyvern.
template<typename Visit>
static void scanIni(const std::string &source, bool mupen, Visit visit) {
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
          visit(section, key, std::move(entry));
        }
      }
    }
    a = b + 1;
  }
}

// Mupen64Plus keeps the first assignment, ignoring case. Holly reads the last.
Entries iniEntries(const std::string &source, bool mupen) {
  Entries entries;
  scanIni(source, mupen, [&](const auto &section, const auto &key, Entry entry) {
    auto id = iniKey(section, key, mupen);
    if (mupen)
      entries.try_emplace(std::move(id), std::move(entry));
    else
      entries.insert_or_assign(std::move(id), std::move(entry));
  });
  return entries;
}

Entries wyvernPadEntries(const std::string &source, int port) {
  const auto section = "Pad" + std::to_string(port + 1);
  const auto device = "SDL-" + std::to_string(port) + "/";
  Entries entries;
  scanIni(source, false, [&](const auto &group, const auto &key, Entry entry) {
    if (group != section || entry.value.compare(0, device.size(), device) != 0 ||
        entry.value.find('&') != std::string::npos)
      return;
    // Do not silently pick a winner when one action has two buttons on the same device.
    if (!entries.emplace(IniKey{group, key}, std::move(entry)).second)
      throw std::runtime_error("Multiple bindings for " + key + " on this pad. Edit them in Wyvern's Controllers menu.");
  });
  return entries;
}

// Older profiles may contain nothing but Pad2.Type. Only initialize a blank map.
// A custom map, including a deliberately cleared value, belongs to the player.
std::string initializeWyvernPad2(std::string source) {
  static constexpr const char *buttons[][2] = {
      {"Up", "DPadUp"}, {"Right", "DPadRight"}, {"Down", "DPadDown"}, {"Left", "DPadLeft"},
      {"Triangle", "FaceNorth"}, {"Circle", "FaceEast"}, {"Cross", "FaceSouth"}, {"Square", "FaceWest"},
      {"Select", "Back"}, {"Start", "Start"}, {"L1", "LeftShoulder"}, {"L2", "+LeftTrigger"},
      {"R1", "RightShoulder"}, {"R2", "+RightTrigger"}, {"L3", "LeftStick"}, {"R3", "RightStick"},
      {"LUp", "-LeftY"}, {"LRight", "+LeftX"}, {"LDown", "+LeftY"}, {"LLeft", "-LeftX"},
      {"RUp", "-RightY"}, {"RRight", "+RightX"}, {"RDown", "+RightY"}, {"RLeft", "-RightX"},
      {"LargeMotor", "LargeMotor"}, {"SmallMotor", "SmallMotor"}};
  const auto ini = iniEntries(source);
  for (const auto &binding : buttons)
    if (ini.count({"Pad2", binding[0]}))
      return source;
  for (const auto &binding : buttons)
    source = insertAssignment(std::move(source), "Pad2", binding[0], std::string("SDL-1/") + binding[1], false, false);
  return source;
}

void validateValue(const std::string &kind, const std::vector<std::string> &choices,
                   const std::string &value, std::optional<NumericRange> range) {
  if (kind == "enum" &&
      std::find(choices.begin(), choices.end(), value) == choices.end())
    throw std::runtime_error("Choose a listed value.");
  auto inRange = [&](double n) {
    if (range && (n < range->lower || n > range->upper))
      throw std::runtime_error("The value is outside the emulator's supported range.");
  };
  if (kind == "integer") {
    auto parse = [&](auto n) {
      auto parsed = std::from_chars(value.data(), value.data() + value.size(), n);
      if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
        throw std::runtime_error("Enter a whole number.");
      inRange(static_cast<double>(n));
    };
    if (range && range->lower >= 0)
      parse(0ull);
    else
      parse(0ll);
  }
  if (kind == "number" || kind == "float") {
    std::istringstream in(value);
    in.imbue(std::locale::classic());
    double n;
    if (!(in >> n) || !in.eof() || !std::isfinite(n))
      throw std::runtime_error("Enter a finite number.");
    inRange(n);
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

// Use the emulator's parser to identify real mapping keys and scalar positions.
// Keep byte ranges for edits so comments, line endings and unknown values survive.
std::size_t bomSize(const std::string &s) {
  return s.compare(0, 3, "\xEF\xBB\xBF") == 0 ? 3 : 0;
}

YAML::Node yamlRoot(const std::string &source) {
  const auto docs = YAML::LoadAll(source.substr(bomSize(source)));
  if (docs.empty())
    return YAML::Node(YAML::NodeType::Map);
  if (docs.size() != 1 || !docs.front().IsMap())
    throw std::runtime_error("The profile must contain a single YAML mapping.");
  return docs.front();
}

std::size_t scalarEnd(const std::string &s, std::size_t start) {
  if (start >= s.size() || std::string("|>&*!").find(s[start]) != s.npos)
    return start;
  const char quote = s[start] == '"' || s[start] == '\'' ? s[start] : 0;
  auto end = s.find_first_of("\r\n", start);
  if (end == s.npos)
    end = s.size();
  for (auto i = start + 1; i < end; ++i) {
    if (quote) {
      if (s[i] == '\\' && quote == '"')
        ++i;
      else if (s[i] == quote) {
        if (quote == '\'' && i + 1 < end && s[i + 1] == '\'')
          ++i;
        else
          return i + 1;
      }
    } else if (s[i] == '#' && (s[i - 1] == ' ' || s[i - 1] == '\t')) {
      end = i;
      break;
    }
  }
  if (quote)
    return start; // multi-line string
  while (end > start && (s[end - 1] == ' ' || s[end - 1] == '\t'))
    --end;
  return end;
}

void indexYaml(const std::string &source, const YAML::Node &node, const std::string &section,
               Entries *entries, unsigned depth) {
  if (depth > 64)
    throw std::runtime_error("Too many nested YAML collections.");
  if (node.IsSequence()) {
    for (const auto &child : node) {
      if (child.Mark().pos <= node.Mark().pos)
        throw std::runtime_error("YAML aliases cannot be edited independently.");
      indexYaml(source, child, section, nullptr, depth + 1);
    }
    return;
  }
  if (!node.IsMap())
    return;
  if (node.Style() == YAML::EmitterStyle::Flow)
    entries = nullptr;
  std::set<std::string> seen;
  for (const auto &item : node) {
    if (!item.first.IsScalar())
      throw std::runtime_error("Use text keys in the YAML profile.");
    const auto &key = item.first.Scalar();
    if (!seen.insert(key).second)
      throw std::runtime_error("Duplicate YAML key on line " + std::to_string(item.first.Mark().line + 1) + ": " + key);
    const auto &value = item.second;
    const auto mark = value.Mark();
    if (mark.pos < item.first.Mark().pos)
      throw std::runtime_error("YAML aliases cannot be edited independently.");
    if (value.IsMap() || value.IsSequence()) {
      indexYaml(source, value, section.empty() ? key : section + yamlSectionSeparator + key, entries, depth + 1);
    } else if (entries && mark.line == item.first.Mark().line && mark.pos >= 0) {
      const std::size_t start = bomSize(source) + mark.pos;
      const auto end = scalarEnd(source, start);
      if (end == start)
        continue;
      const auto literal = source.substr(start, end - start);
      // A plain scalar may continue on subsequent lines.
      if (value.IsScalar() && yamlValue(literal) != value.Scalar())
        continue;
      if (!entries->emplace(IniKey{section, key}, Entry{literal, start, end}).second)
        throw std::runtime_error("Ambiguous YAML setting: " + key);
    }
  }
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
  indexYaml(source, yamlRoot(source), "", &entries, 0);
  return entries;
}

std::string yamlValue(const std::string &literal) {
  const auto text = trim(literal);
  if (text.size() >= 2 && (text.front() == '\'' || text.front() == '"'))
    return YAML::Load(text).Scalar();
  return text;
}

std::string yamlLiteral(const std::string &kind, const std::string &value) {
  if (kind == "bool")
    return value == "true" || value == "True" || value == "1" ? "true" : "false";
  if (kind != "enum" && kind != "string")
    return value;
  if (value.find_first_of("\r\n") != value.npos)
    throw std::runtime_error("This value cannot contain line breaks.");
  if (yamlPlainSafe(value))
    return value;
  YAML::Emitter out;
  out << YAML::DoubleQuoted << value;
  if (!out.good())
    throw std::runtime_error("Cannot encode the YAML value.");
  return out.c_str();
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
  auto map = yamlRoot(source);
  std::size_t depth = 0, insertAt = source.size(), indent = 0;
  // Insert before a YAML document terminator, if present.
  const auto terminator = source.rfind("\n...");
  if (terminator != source.npos)
    insertAt = terminator + 1;
  for (;;) {
    if (!map.IsMap() || map.Style() == YAML::EmitterStyle::Flow)
      throw std::runtime_error("Edit this mapping in the configuration file view.");
    if (map.size())
      indent = map.begin()->first.Mark().column;
    const auto &target = depth < path.size() ? path[depth] : key;
    auto childIt = map.begin();
    while (childIt != map.end() && childIt->first.Scalar() != target)
      ++childIt;
    if (childIt == map.end())
      break;
    if (depth == path.size())
      throw std::runtime_error("Edit this value in the configuration file view.");
    const auto child = childIt->second;
    // The following sibling starts after the last line of this map.
    if (++childIt != map.end()) {
      const auto mark = childIt->first.Mark();
      if (mark.pos < mark.column || mark.column < 0)
        throw std::runtime_error("Invalid YAML key position.");
      insertAt = bomSize(source) + mark.pos - mark.column;
    }
    map.reset(child);
    ++depth;
  }
  std::string text;
  if (insertAt > bomSize(source) && source.at(insertAt - 1) != '\n')
    text += nl;
  for (std::size_t k = depth; k < path.size(); ++k) {
    text += std::string(indent, ' ') + yamlLiteral("string", path[k]) + ":" + nl;
    indent += 2;
  }
  text += std::string(indent, ' ') + yamlLiteral("string", key) + ": " + literal + nl;
  source.insert(insertAt, text);
  return source;
}

// ---- XML (Espresso's settings.xml) ----------------------------------------------------------

namespace {

struct XmlNode {
  std::string name, path;      // path includes the node's own name: "content/Graphic"
  std::size_t openStart = 0;   // '<' of the start tag
  std::size_t attrInsert = 0;  // where a new attribute goes: before "/>" or ">"
  std::size_t openEnd = 0;     // just after the start tag's '>'
  std::size_t closeStart = std::string::npos; // '<' of the end tag; npos when self-closing
  bool selfClosing = false, hasChildren = false, hasCdata = false;
  std::string indent;          // whitespace before the start tag on its line
  std::vector<std::pair<std::string, std::pair<std::size_t, std::size_t>>> attributes;
};

bool xmlNameChar(char ch) {
  return std::isalnum(static_cast<unsigned char>(ch)) || ch == '_' || ch == '-' || ch == '.' || ch == ':' ||
         static_cast<unsigned char>(ch) >= 0x80;
}

std::string lineIndent(const std::string &source, std::size_t at) {
  std::size_t a = at;
  while (a > 0 && (source[a - 1] == ' ' || source[a - 1] == '\t'))
    --a;
  if (a == 0 || source[a - 1] == '\n')
    return source.substr(a, at - a);
  return {};
}

// Every element in document order; throws when the file is not well-formed enough to edit.
std::vector<XmlNode> xmlNodes(const std::string &source) {
  std::vector<XmlNode> nodes;
  std::vector<std::size_t> open;
  const auto bad = [](const std::string &why) { return std::runtime_error("The settings file isn't valid XML: " + why); };
  std::size_t i = bomSize(source);
  bool rootClosed = false;
  while (i < source.size()) {
    const auto lt = source.find('<', i);
    if (lt == source.npos)
      break;
    if (source.compare(lt, 4, "<!--") == 0) {
      const auto e = source.find("-->", lt + 4);
      if (e == source.npos)
        throw bad("an unclosed comment");
      i = e + 3;
      continue;
    }
    if (source.compare(lt, 2, "<?") == 0) {
      const auto e = source.find("?>", lt + 2);
      if (e == source.npos)
        throw bad("an unclosed declaration");
      i = e + 2;
      continue;
    }
    if (source.compare(lt, 9, "<![CDATA[") == 0) {
      const auto e = source.find("]]>", lt + 9);
      if (e == source.npos || open.empty())
        throw bad("misplaced CDATA");
      nodes[open.back()].hasCdata = true;
      i = e + 3;
      continue;
    }
    if (source.compare(lt, 2, "<!") == 0) {
      const auto e = source.find('>', lt + 2);
      if (e == source.npos)
        throw bad("an unclosed declaration");
      i = e + 1;
      continue;
    }
    if (source.compare(lt, 2, "</") == 0) {
      std::size_t a = lt + 2, b = a;
      while (b < source.size() && xmlNameChar(source[b]))
        ++b;
      const auto name = source.substr(a, b - a);
      const auto e = source.find('>', b);
      if (e == source.npos || open.empty() || nodes[open.back()].name != name)
        throw bad("a mismatched end tag </" + name + ">");
      nodes[open.back()].closeStart = lt;
      open.pop_back();
      if (open.empty())
        rootClosed = true;
      i = e + 1;
      continue;
    }
    // a start tag
    if (rootClosed)
      throw bad("more than one root element");
    XmlNode node;
    node.openStart = lt;
    node.indent = lineIndent(source, lt);
    std::size_t a = lt + 1, b = a;
    while (b < source.size() && xmlNameChar(source[b]))
      ++b;
    if (b == a)
      throw bad("a stray '<'");
    node.name = source.substr(a, b - a);
    node.path = open.empty() ? node.name : nodes[open.back()].path + "/" + node.name;
    std::size_t k = b;
    for (;;) {
      while (k < source.size() && std::isspace(static_cast<unsigned char>(source[k])))
        ++k;
      if (k >= source.size())
        throw bad("an unclosed start tag <" + node.name + ">");
      if (source[k] == '>') {
        node.attrInsert = k;
        node.openEnd = k + 1;
        break;
      }
      if (source.compare(k, 2, "/>") == 0) {
        node.attrInsert = k;
        node.openEnd = k + 2;
        node.selfClosing = true;
        break;
      }
      std::size_t n = k;
      while (n < source.size() && xmlNameChar(source[n]))
        ++n;
      if (n == k)
        throw bad("an attribute without a name in <" + node.name + ">");
      const auto attr = source.substr(k, n - k);
      while (n < source.size() && std::isspace(static_cast<unsigned char>(source[n])))
        ++n;
      if (n >= source.size() || source[n] != '=')
        throw bad("an attribute without a value in <" + node.name + ">");
      ++n;
      while (n < source.size() && std::isspace(static_cast<unsigned char>(source[n])))
        ++n;
      if (n >= source.size() || (source[n] != '"' && source[n] != '\''))
        throw bad("an unquoted attribute in <" + node.name + ">");
      const char quote = source[n];
      const auto close = source.find(quote, n + 1);
      if (close == source.npos)
        throw bad("an unclosed attribute in <" + node.name + ">");
      node.attributes.push_back({attr, {n + 1, close}});
      k = close + 1;
    }
    if (!open.empty())
      nodes[open.back()].hasChildren = true;
    nodes.push_back(node);
    if (!node.selfClosing)
      open.push_back(nodes.size() - 1);
    else if (open.empty())
      rootClosed = true;
    i = node.openEnd;
  }
  if (!open.empty())
    throw bad("<" + nodes[open.back()].name + "> is never closed");
  return nodes;
}

std::string xmlEscape(const std::string &value) {
  std::string out;
  for (char ch : value) {
    switch (ch) {
    case '&': out += "&amp;"; break;
    case '<': out += "&lt;"; break;
    case '>': out += "&gt;"; break;
    case '"': out += "&quot;"; break;
    default: out += ch;
    }
  }
  return out;
}

void appendUtf8(std::string &out, unsigned long cp) {
  if (cp < 0x80) {
    out += char(cp);
  } else if (cp < 0x800) {
    out += char(0xC0 | (cp >> 6));
    out += char(0x80 | (cp & 0x3F));
  } else if (cp < 0x10000) {
    out += char(0xE0 | (cp >> 12));
    out += char(0x80 | ((cp >> 6) & 0x3F));
    out += char(0x80 | (cp & 0x3F));
  } else {
    out += char(0xF0 | (cp >> 18));
    out += char(0x80 | ((cp >> 12) & 0x3F));
    out += char(0x80 | ((cp >> 6) & 0x3F));
    out += char(0x80 | (cp & 0x3F));
  }
}

std::vector<std::string> splitPath(const std::string &section) {
  std::vector<std::string> parts;
  for (std::size_t a = 0; a <= section.size();) {
    const auto b = section.find('/', a);
    const auto part = section.substr(a, b == section.npos ? b : b - a);
    if (!part.empty())
      parts.push_back(part);
    if (b == section.npos)
      break;
    a = b + 1;
  }
  return parts;
}

} // namespace

Entries xmlEntries(const std::string &source) {
  Entries entries;
  std::set<IniKey> repeated;
  const auto add = [&](IniKey id, Entry entry) {
    if (repeated.count(id))
      return;
    if (!entries.emplace(id, std::move(entry)).second) {
      entries.erase(id);
      repeated.insert(id);
    }
  };
  const auto nodes = xmlNodes(source);
  for (const auto &node : nodes) {
    for (const auto &[attr, range] : node.attributes)
      add({node.path, "@" + attr}, Entry{source.substr(range.first, range.second - range.first), range.first, range.second});
    const auto slash = node.path.rfind('/');
    if (slash == node.path.npos || node.hasChildren || node.hasCdata)
      continue; // the root, or an element that holds others
    const auto section = node.path.substr(0, slash);
    if (node.selfClosing)
      add({section, node.name}, Entry{"", node.attrInsert, node.openEnd});
    else
      add({section, node.name}, Entry{source.substr(node.openEnd, node.closeStart - node.openEnd), node.openEnd, node.closeStart});
  }
  return entries;
}

std::string xmlValue(const std::string &literal) {
  const auto text = trim(literal);
  std::string out;
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] != '&') {
      out += text[i];
      continue;
    }
    const auto semi = text.find(';', i);
    if (semi == text.npos) {
      out += text[i];
      continue;
    }
    const auto name = text.substr(i + 1, semi - i - 1);
    if (name == "amp") out += '&';
    else if (name == "lt") out += '<';
    else if (name == "gt") out += '>';
    else if (name == "quot") out += '"';
    else if (name == "apos") out += '\'';
    else if (name.size() > 1 && name[0] == '#') {
      const bool hex = name[1] == 'x' || name[1] == 'X';
      const auto digits = name.substr(hex ? 2 : 1);
      char *end = nullptr;
      const unsigned long cp = std::strtoul(digits.c_str(), &end, hex ? 16 : 10);
      if (digits.empty() || *end || cp == 0 || cp > 0x10FFFF) {
        out += text.substr(i, semi - i + 1);
        i = semi;
        continue;
      }
      appendUtf8(out, cp);
    } else {
      out += text.substr(i, semi - i + 1);
    }
    i = semi;
  }
  return out;
}

std::string xmlLiteral(const std::string &kind, const std::string &value) {
  if (kind == "bool")
    return value == "true" || value == "True" || value == "1" ? "true" : "false";
  for (unsigned char ch : value)
    if (ch < 0x20)
      throw std::runtime_error("This value cannot contain line breaks or tabs.");
  return xmlEscape(value);
}

std::string setXmlValue(std::string source, const Entries &entries, const std::string &section,
                        const std::string &key, const std::string &literal) {
  if (key.empty() || section.empty())
    throw std::runtime_error("A setting needs a section and a key.");
  const bool attribute = key.front() == '@';
  const auto it = entries.find(IniKey{section, key});
  if (it != entries.end()) {
    // A self-closing element ("<name/>") gets its text and an end tag.
    if (!attribute && source.compare(it->second.start, 2, "/>") == 0)
      source.replace(it->second.start, it->second.end - it->second.start, ">" + literal + "</" + key + ">");
    else
      source.replace(it->second.start, it->second.end - it->second.start, literal);
    return source;
  }

  const auto nl = source.find("\r\n") == source.npos ? "\n" : "\r\n";
  auto path = splitPath(section);
  std::string attrName;
  if (attribute) {
    attrName = key.substr(1);
  } else {
    path.push_back(key);
  }
  const auto nodes = xmlNodes(source);
  const auto findNode = [&](const std::string &p) -> const XmlNode * {
    const XmlNode *found = nullptr;
    for (const auto &node : nodes)
      if (node.path == p) {
        if (found)
          throw std::runtime_error("Edit this value in the configuration file view.");
        found = &node;
      }
    return found;
  };

  // The new elements from path[from] on, opened and closed at base + unit per level.
  const auto elements = [&](std::size_t from, const std::string &base, const std::string &unit) {
    std::string text;
    const auto ind = [&](std::size_t d) {
      std::string out = base;
      for (std::size_t k = from; k <= d; ++k)
        out += unit;
      return out;
    };
    for (std::size_t d = from; d < path.size(); ++d) {
      const bool last = d + 1 == path.size();
      text += ind(d) + "<" + path[d];
      if (last && attribute)
        text += " " + attrName + "=\"" + literal + "\"/>";
      else if (last)
        text += ">" + literal + "</" + path[d] + ">";
      else
        text += ">";
      text += nl;
    }
    for (std::size_t d = path.size() - 1; d-- > from;)
      text += ind(d) + "</" + path[d] + ">" + nl;
    return text;
  };

  // No root element yet: write the whole document.
  if (nodes.empty()) {
    if (path.size() < 2 && !attribute)
      throw std::runtime_error("A setting needs a section and a key.");
    std::string text = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>";
    text += nl;
    // the root at no indent, its children four spaces in
    std::string root = elements(0, "", "    ");
    // elements() indents the root by one unit; take it back off every line
    std::string fixed;
    for (std::size_t a = 0; a < root.size();) {
      auto b = root.find('\n', a);
      if (b == root.npos)
        b = root.size() - 1;
      fixed += root.substr(a + 4, b + 1 - a - 4);
      a = b + 1;
    }
    return source + (source.empty() || source.back() == '\n' ? "" : nl) + text + fixed;
  }
  if (nodes.front().name != path.front())
    throw std::runtime_error("The settings file's root element is <" + nodes.front().name + ">, not <" + path.front() + ">.");

  // The deepest element that already exists.
  std::size_t depth = 1;
  const XmlNode *parent = findNode(path.front());
  while (depth < path.size()) {
    const auto *child = findNode(parent->path + "/" + path[depth]);
    if (!child)
      break;
    parent = child;
    ++depth;
  }
  if (attribute && depth == path.size()) {
    // The element is there without the attribute.
    source.insert(parent->attrInsert, " " + attrName + "=\"" + literal + "\"");
    return source;
  }
  if (!attribute && depth == path.size())
    throw std::runtime_error("Edit this value in the configuration file view.");

  // Indentation: one step more than the parent, as its other children use.
  std::string unit = "    ";
  for (const auto &node : nodes)
    if (node.path.rfind(parent->path + "/", 0) == 0 && node.path.find('/', parent->path.size() + 1) == node.path.npos &&
        node.indent.size() > parent->indent.size() && node.indent.compare(0, parent->indent.size(), parent->indent) == 0) {
      unit = node.indent.substr(parent->indent.size());
      break;
    }
  const std::string block = elements(depth, parent->indent, unit);

  if (parent->selfClosing) {
    // "<name .../>" becomes "<name ...>", the new element and "</name>".
    source.replace(parent->attrInsert, parent->openEnd - parent->attrInsert,
                   ">" + std::string(nl) + block + parent->indent + "</" + parent->name + ">");
    return source;
  }
  if (!parent->hasChildren && !trim(source.substr(parent->openEnd, parent->closeStart - parent->openEnd)).empty())
    throw std::runtime_error("Edit this value in the configuration file view.");
  // Before the end tag: at the start of its line when it is alone there.
  std::size_t at = parent->closeStart;
  std::size_t lineStart = at;
  while (lineStart > 0 && (source[lineStart - 1] == ' ' || source[lineStart - 1] == '\t'))
    --lineStart;
  if (lineStart > 0 && source[lineStart - 1] == '\n')
    source.insert(lineStart, block);
  else
    source.insert(at, std::string(nl) + block + parent->indent);
  return source;
}

} // namespace settings_config
