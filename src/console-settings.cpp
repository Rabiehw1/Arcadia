// SPDX-License-Identifier: GPL-2.0-or-later
#include "console-settings.h"
#include <nlohmann/json.hpp>
#include <stdexcept>

using nlohmann::json;

namespace {

std::string text(const json &j) {
  if (j.is_string())
    return j.get<std::string>();
  if (j.is_boolean())
    return j.get<bool>() ? "true" : "false";
  return j.is_null() ? "" : j.dump();
}

std::vector<std::string> strings(const json &j, const char *key) {
  std::vector<std::string> out;
  if (j.contains(key))
    for (const auto &item : j.at(key))
      out.push_back(text(item));
  return out;
}

SettingField field(const json &j) {
  SettingField f;
  f.section = j.at("section").get<std::string>();
  f.key = j.at("key").get<std::string>();
  f.kind = j.value("kind", std::string("string"));
  f.initial = j.contains("default") ? text(j.at("default")) : "";
  f.choices = strings(j, "choices");
  f.labels = strings(j, "labels");
  f.title = j.value("title", std::string());
  if (f.section.empty() || f.key.empty())
    throw std::runtime_error("a setting needs a section and a key");
  if (!f.labels.empty() && f.labels.size() != f.choices.size())
    throw std::runtime_error(f.section + "." + f.key + ": labels and choices differ in number");
  if (!f.choices.empty() && f.labels.empty())
    f.labels = f.choices;
  return f;
}

std::vector<SettingField> fields(const json &j, const char *key) {
  std::vector<SettingField> out;
  if (j.contains(key))
    for (const auto &item : j.at(key))
      out.push_back(field(item));
  return out;
}

// "ports" describes every port with one template: {n} and {letter} in the
// section, key and title are replaced per port; "defaults" can differ per port.
std::vector<SettingField> ports(const json &j) {
  std::vector<SettingField> out;
  const int count = j.value("count", 0);
  if (count < 1 || count > 8)
    throw std::runtime_error("ports.count must be 1 to 8");
  const auto base = field(j);
  const auto defaults = strings(j, "defaults");
  if (!defaults.empty() && int(defaults.size()) != count)
    throw std::runtime_error("ports.defaults needs one value per port");
  for (int port = 1; port <= count; ++port) {
    auto f = base;
    f.section = portText(f.section, port);
    f.key = portText(f.key, port);
    f.title = portText(f.title.empty() ? "Port {n}" : f.title, port);
    if (!defaults.empty())
      f.initial = defaults[port - 1];
    out.push_back(std::move(f));
  }
  return out;
}

SettingsFormat format(const std::string &name) {
  if (name == "toml")
    return SettingsFormat::Toml;
  if (name == "ini")
    return SettingsFormat::Ini;
  if (name == "mupen-ini")
    return SettingsFormat::MupenIni;
  if (name == "yaml")
    return SettingsFormat::Yaml;
  if (name == "xml")
    return SettingsFormat::Xml;
  throw std::runtime_error("unknown settings format \"" + name + "\"");
}

BindingStorage storage(const std::string &name) {
  if (name == "sdl-names")
    return BindingStorage::SdlNames;
  if (name == "coppermine")
    return BindingStorage::Coppermine;
  if (name == "titan")
    return BindingStorage::Titan;
  if (name == "holly")
    return BindingStorage::Holly;
  if (name == "wyvern")
    return BindingStorage::Wyvern;
  throw std::runtime_error("unknown remap storage \"" + name + "\"");
}

void remap(const json &j, ConsoleSettings &s) {
  s.bindings = storage(j.at("storage").get<std::string>());
  s.bindingSection = j.value("section", std::string());
  s.bindingPorts = j.value("ports", 1);
  s.backIsGameButton = j.value("back_is_game_button", false);
  s.bindingNote = j.value("note", std::string());
  for (const auto &action : j.at("actions"))
    s.actions.push_back({action.at("label").get<std::string>(), action.at("key").get<std::string>(),
                         action.value("default", std::string())});
  if (s.actions.empty())
    throw std::runtime_error("remap.actions is empty");
  if (s.bindingPorts < 1 || s.bindingPorts > 8)
    throw std::runtime_error("remap.ports must be 1 to 8");
  if ((s.bindings == BindingStorage::SdlNames || s.bindings == BindingStorage::Wyvern) && s.bindingSection.empty())
    throw std::runtime_error("remap.section is required for sdl-names and wyvern");
}

void pages(const json &j, ConsoleSettings &s) {
  s.pages = strings(j, "list");
  s.directPages = j.value("direct", false) && !s.pages.empty();
  if (j.contains("group_order"))
    for (const auto &[page, groups] : j.at("group_order").items())
      s.groupOrder[page] = groups.get<std::vector<std::string>>();
  if (j.contains("actions"))
    for (const auto &[page, label] : j.at("actions").items())
      s.pageActions[page] = label.get<std::string>();
  if (j.contains("about")) {
    s.aboutLog = j.at("about").value("log", std::string());
    s.aboutLines = strings(j.at("about"), "lines");
  }
}

} // namespace

std::string portText(const std::string &tmpl, int port) {
  std::string out = tmpl;
  auto replace = [&](const std::string &token, const std::string &value) {
    for (size_t at = out.find(token); at != std::string::npos; at = out.find(token, at + value.size()))
      out.replace(at, token.size(), value);
  };
  replace("{n}", std::to_string(port));
  replace("{index}", std::to_string(port - 1));
  replace("{letter}", std::string(1, char('A' + port - 1)));
  return out;
}

ConsoleSettings parseConsoleSettings(const json &j) {
  ConsoleSettings s;
  s.present = true;
  s.file = j.at("file").get<std::string>();
  if (s.file.empty() || s.file.find("..") != std::string::npos || s.file.find(':') != std::string::npos ||
      s.file.front() == '/' || s.file.front() == '\\')
    throw std::runtime_error("settings.file must be a path inside the data folder");
  s.format = format(j.at("format").get<std::string>());
  if (j.contains("booleans")) {
    if (s.format != SettingsFormat::Ini)
      throw std::runtime_error("settings.booleans is only for the ini format");
    const auto words = strings(j, "booleans");
    if (words.size() != 2)
      throw std::runtime_error("settings.booleans needs the words for on and off");
    s.trueText = words[0];
    s.falseText = words[1];
  } else if (s.format != SettingsFormat::Ini) {
    // TOML literals; MupenIni values are converted to True/False when written.
    s.trueText = "true";
    s.falseText = "false";
  }
  s.catalog = j.value("catalog", std::string());
  if (s.catalog.find_first_of("/\\:") != std::string::npos)
    throw std::runtime_error("settings.catalog must be a file name in assets");
  s.first = j.value("first", std::string());
  s.inArcadia = j.value("in_arcadia", false);
  if (j.contains("pages"))
    pages(j.at("pages"), s);

  s.fullscreen = field(j.at("fullscreen"));
  s.volume = field(j.at("volume"));
  s.volumeScale = j.at("volume").value("scale", 1);
  if (s.volumeScale != 1 && s.volumeScale != 100)
    throw std::runtime_error("volume.scale must be 1 or 100");
  s.volumeLabel = j.at("volume").value("label", std::string("Volume"));
  s.video = fields(j, "video");
  s.audio = fields(j, "audio");
  if (j.contains("ports")) {
    s.ports = ports(j.at("ports"));
    s.portsHeading = j.at("ports").value("heading", s.portsHeading);
  }
  if (j.contains("labels"))
    s.labels = j.at("labels").get<std::map<std::string, std::string>>();
  if (j.contains("choice_labels"))
    s.choiceLabels = j.at("choice_labels").get<std::map<std::string, std::map<std::string, std::string>>>();
  s.checkRawChoices = strings(j, "check_file_choices");
  if (j.contains("remap"))
    remap(j.at("remap"), s);
  return s;
}
