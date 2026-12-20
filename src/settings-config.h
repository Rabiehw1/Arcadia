// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once

#include <cstddef>
#include <map>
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
void validateValue(const std::string &kind, const std::vector<std::string> &choices,
                   const std::string &value);
bool mupenBool(const std::string &value);
std::string mupenLiteral(const std::string &kind, const std::string &value);
std::string insertAssignment(std::string source, const std::string &section, const std::string &key,
                             const std::string &literal, bool toml, bool mupen);
std::string setIniValue(std::string source, const Entries &entries, const std::string &section,
                        const std::string &key, const std::string &literal, bool mupen);
void validateMupenChoiceEdit(const Entries &before, const Entries &after, const std::string &section,
                             const std::string &key, const std::vector<std::string> &choices);

} // namespace settings_config
