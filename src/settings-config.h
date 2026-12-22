// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <map>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace settings_config {

using IniKey = std::pair<std::string, std::string>;
struct Entry {
  std::string value;
  std::size_t start, end;
};
using Entries = std::map<IniKey, Entry>;

std::string trim(const std::string &s);
IniKey iniKey(const std::string &section, const std::string &key, bool mupen);
Entries iniEntries(const std::string &source, bool mupen = false);
Entries wyvernPadEntries(const std::string &source, int port);
std::string initializeWyvernPad2(std::string source);
struct NumericRange {
  double lower, upper;
};
void validateValue(const std::string &kind, const std::vector<std::string> &choices,
                   const std::string &value, std::optional<NumericRange> range = {});
bool mupenBool(const std::string &value);
std::string mupenLiteral(const std::string &kind, const std::string &value);
std::string insertAssignment(std::string source, const std::string &section, const std::string &key,
                             const std::string &literal, bool toml, bool mupen);
std::string setIniValue(std::string source, const Entries &entries, const std::string &section,
                        const std::string &key, const std::string &literal, bool mupen);
void validateMupenChoiceEdit(const Entries &before, const Entries &after, const std::string &section,
                             const std::string &key, const std::vector<std::string> &choices);

// YAML as RPCS3 and Kraken write config.yml: nested maps, two spaces per level, one
// "Key: value" per line. A setting's section is the path of maps above it, joined with
// " / " (for example "Video / Vulkan"). Sequences, flow collections and multi-line values
// are left alone: they are not settings Arcadia edits.
constexpr const char *yamlSectionSeparator = " / ";
Entries yamlEntries(const std::string &source);
std::string yamlValue(const std::string &literal);
std::string yamlLiteral(const std::string &kind, const std::string &value);
std::string setYamlValue(std::string source, const Entries &entries, const std::string &section,
                         const std::string &key, const std::string &literal);

// XML as Cemu and Espresso write settings.xml: nested elements, one value per leaf element
// ("<api>1</api>") or attribute. A setting's section is the path of elements above it,
// joined with "/" ("content/Graphic"), and an attribute's key starts with "@"
// ("content/Input/DSUC" and "@host"). Elements that repeat (lists) are left alone.
Entries xmlEntries(const std::string &source);
std::string xmlValue(const std::string &literal);
std::string xmlLiteral(const std::string &kind, const std::string &value);
std::string setXmlValue(std::string source, const Entries &entries, const std::string &section,
                        const std::string &key, const std::string &literal);

} // namespace settings_config
