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

} // namespace settings_config
