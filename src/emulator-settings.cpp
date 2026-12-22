// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by Arcadia contributors on 2026-12-18 for product settings and credits.
#include "emulator-settings.h"
#include "settings-config.h"
#include "desk.h"
#include "paths.h"
#include "app.h"
#include "artwork.h"
#include <SDL.h>
#ifdef _WIN32
#include <windows.h>
#include <xinput.h>
#endif
#include <fstream>
#include <iomanip>
#include <locale>
#include <memory>
#include <string_view>
#include <algorithm>
#include <cctype>
#include <cmath>
#include <imgui.h>
#include <map>
#include <misc/cpp/imgui_stdlib.h>
#include <nlohmann/json.hpp>
#include <sstream>
#include <toml++/toml.hpp>

namespace {
using Json = nlohmann::json;
using settings_config::Entry;
using settings_config::Entries;
using settings_config::iniEntries;
using settings_config::trim;

struct Field {
  std::string section, key, kind, initial;
  std::vector<std::string> choices;
  std::string page, group, title, hint;
  std::optional<settings_config::NumericRange> range;
  std::string name() const { return section + "." + key; }
};

Field fieldOf(const SettingField &setting) {
  return {setting.section, setting.key, setting.kind, setting.initial, setting.choices,
          "", "", setting.title, ""};
}

// What the full list calls a setting: the console's own label, else the
// catalogue's title, followed by the stored name so it can be searched.
std::string fieldLabel(const ConsoleSettings &settings, const Field &field) {
  const auto label = settings.labels.find(field.name());
  const std::string &text = label != settings.labels.end() ? label->second : field.title;
  return text.empty() ? field.name() : text + "  (" + field.name() + ")";
}

std::string choiceLabel(const ConsoleSettings &settings, const Field &field, const std::string &option) {
  const auto labels = settings.choiceLabels.find(field.name());
  if (labels != settings.choiceLabels.end()) {
    const auto label = labels->second.find(option);
    if (label != labels->second.end())
      return label->second;
  }
  return option;
}

// Emulators spell switches differently: true, True, yes, on, 1.
bool isOn(std::string value) {
  std::transform(value.begin(), value.end(), value.begin(),
                 [](unsigned char ch) { return char(std::tolower(ch)); });
  return value == "true" || value == "yes" || value == "on" || value == "1";
}

// Reality and Scarab store SDL's names; Wyvern stores its own "SDL-<port>/<button>". Both bind the triggers.
bool sdlNamedBindings(const Console &c) {
  return c.settings.bindings == BindingStorage::SdlNames || c.settings.bindings == BindingStorage::Wyvern;
}

size_t offset(const std::string &s, toml::source_position p) {
  size_t i = 0;
  for (unsigned n = 1; n < p.line && i < s.size(); ++n) {
    auto e = s.find('\n', i);
    i = e == s.npos ? s.size() : e + 1;
  }
  for (unsigned n = 1; n < p.column && i < s.size(); ++n) {
    ++i;
    while (i < s.size() && (static_cast<unsigned char>(s[i]) & 0xc0) == 0x80)
      ++i;
  }
  return i;
}

std::string jsonText(const Json &j) {
  return j.is_string() ? j.get<std::string>() : j.is_null() ? "" : j.dump();
}

struct Editor {
  bool paged = false, tomlFormat = false, loaded = false, raw = false, dirty = false;
  // YAML (Kraken's config.yml): sections are map paths, values are YAML scalars.
  bool yamlFormat = false;
  // XML (Espresso's settings.xml): sections are element paths, "@name" keys are attributes.
  bool xmlFormat = false;
  int volumeLimit = 100;
  // Mupen64Plus INI (Reality, Scarab): True/False and quoted strings.
  bool mupen = false;
  std::string trueText = "yes", falseText = "no";
  bool baseExists = false;
  int frame = -2, selected = -1;
  fs::path file;
  std::string base, draft, value, notice, error;
  std::vector<Field> fields;
  toml::table table;
  Entries ini;
  ImGuiTextFilter filter;
  std::map<std::string,std::string> pending;

  std::string current(const Field &f) const {
    if (yamlFormat || xmlFormat) {
      auto it = ini.find({f.section, f.key});
      if (it == ini.end())
        return f.initial;
      return yamlFormat ? settings_config::yamlValue(it->second.value) : settings_config::xmlValue(it->second.value);
    }
    if (!tomlFormat) {
      auto it = ini.find(settings_config::iniKey(f.section, f.key, mupen));
      if (it == ini.end())
        return f.initial;
      if (!mupen)
        return it->second.value;
      if (f.kind == "bool")
        return settings_config::mupenBool(it->second.value) ? "true" : "false";
      return mupenValue(it->second.value);
    }
    auto node = table.at_path(f.name());
    if (!node)
      return f.initial;
    if (auto s = node.value<std::string>())
      return *s;
    std::ostringstream out;
    out << toml::toml_formatter(*node.node());
    return out.str();
  }
  static std::string mupenValue(const std::string &v) {
    if (v.size() >= 2 && v.front() == '"' && v.back() == '"')
      return v.substr(1, v.size() - 2);
    std::string lower = v;
    std::transform(lower.begin(), lower.end(), lower.begin(),
                   [](unsigned char ch) { return char(std::tolower(ch)); });
    return lower == "true" || lower == "false" ? lower : v;
  }
  // The values in a YAML, XML or INI draft.
  Entries entriesOf(const std::string &text) const {
    if (yamlFormat)
      return settings_config::yamlEntries(text);
    if (xmlFormat)
      return settings_config::xmlEntries(text);
    return iniEntries(text, mupen);
  }
  // Text for a boolean in this file's format.
  const std::string &boolText(bool on) const { return on ? trueText : falseText; }
  void select(int i) {
    selected = i;
    value = fields.empty() ? "" : current(fields[i]);
    dirty = false;
  }
  void configure(const Console &c) {
    const auto &settings = c.settings;
    paged = !settings.pages.empty();
    mupen = settings.format == SettingsFormat::MupenIni;
    tomlFormat = settings.format == SettingsFormat::Toml;
    yamlFormat = settings.format == SettingsFormat::Yaml;
    xmlFormat = settings.format == SettingsFormat::Xml;
    trueText = settings.trueText;
    falseText = settings.falseText;
    file = paths::consoleRoot(c.id) / "data" / paths::fromUtf8(settings.file);
  }
  // Read the same first-run defaults for Settings and the Power On cover.
  // App::startEmulator writes initial_files only after the intro ends.
  void readProfile(const Console &c) {
    base.clear();
    baseExists = fs::exists(file);
    if (baseExists && !paths::readFile(file, base))
      throw std::runtime_error("Could not read the profile.");
    draft = base;
    if (!baseExists) {
      auto it = c.initialFiles.find(c.settings.file);
      if (it != c.initialFiles.end())
        draft = it->second;
    }
  }
  void load(const Console &c) {
    configure(c);
    const auto &settings = c.settings;
    loaded = false;
    error.clear();
    try {
      readProfile(c);
      fields.clear();
      volumeLimit = 100;
      if (!settings.catalog.empty()) {
        std::string schema;
        if (!paths::readFile(paths::exeDir() / "assets" / paths::fromUtf8(settings.catalog), schema))
          throw std::runtime_error("The settings catalog is missing.");
        for (const auto &j : Json::parse(schema)) {
          if (j.value("scope", "") == "game")
            continue;
          fields.push_back({j.at("section"), j.at("key"), j.at("kind"),
                            jsonText(j.at("default")), j.at("choices"),
                            j.value("page",""), j.value("group",""), j.value("title",""), j.value("hint","")});
          auto &f = fields.back();
          if (j.contains("min") && j.contains("max")) {
            f.range = settings_config::NumericRange{j.at("min").get<double>(), j.at("max").get<double>()};
            if (f.section == settings.volume.section && f.key == settings.volume.key &&
                f.range->upper >= settings.volumeScale && f.range->upper <= 100 * settings.volumeScale)
              volumeLimit = int(std::lround(f.range->upper * 100 / settings.volumeScale));
          }
        }
      }
      auto addField = [&](const SettingField &setting) {
        const auto field = fieldOf(setting);
        if (std::none_of(fields.begin(), fields.end(), [&](const Field &f) {
              return f.name() == field.name();
            }))
          fields.push_back(field);
      };
      addField(settings.fullscreen);
      addField(settings.volume);
      for (const auto *group : {&settings.video, &settings.audio, &settings.ports})
        for (const auto &setting : *group)
          addField(setting);
      if (tomlFormat) {
        try {
          table = toml::parse(draft);
        } catch (const toml::parse_error &e) {
          raw = true;
          error = e.what();
          table.clear();
        }
      } else {
        try {
          ini = entriesOf(draft);
        } catch (const std::exception &e) {
          raw = true;
          error = e.what();
          ini.clear();
        }
        for (const auto &item : ini) {
          const auto &key = item.first;
          // Preserve existing overrides in the file without offering them as global controls.
          if (settings.bindings == BindingStorage::Wyvern && key.first == "EmuCore/Gamefixes")
            continue;
          if (std::none_of(fields.begin(), fields.end(), [&](const Field &f) {
                return settings_config::iniKey(f.section, f.key, mupen) == key;
              }))
            fields.push_back({key.first, key.second, "string", "", {}});
        }
      }
      loaded = true;
      if (selected < 0) {
        const auto first =
            std::find_if(fields.begin(), fields.end(), [&](const Field &f) {
              return f.name() == settings.first;
            });
        selected = first == fields.end() ? 0 : int(first - fields.begin());
      }
      select(std::min(selected, int(fields.size()) - 1));
    } catch (const std::exception &e) {
      error = e.what();
    }
  }
  std::string change(const Field &f) {
    settings_config::validateValue(f.kind, f.choices, value, f.range);
    if (yamlFormat)
      return settings_config::setYamlValue(draft, ini, f.section, f.key,
                                           settings_config::yamlLiteral(f.kind, value));
    if (xmlFormat)
      return settings_config::setXmlValue(draft, ini, f.section, f.key,
                                          settings_config::xmlLiteral(f.kind, value));
    if (!tomlFormat) {
      const auto literal = mupen ? settings_config::mupenLiteral(f.kind, value) : value;
      return settings_config::setIniValue(draft, ini, f.section, f.key, literal, mupen);
    }

    const auto literal = f.kind == "enum" || f.kind == "string" ? Json(value).dump() : value;
    auto test = toml::parse("value = " + literal);
    if (test.size() != 1 || (f.kind == "array" && !test["value"].is_array()))
      throw std::runtime_error("Enter a TOML array.");
    auto existing = table.at_path(f.name());
    if (existing) {
      const auto region = existing.node()->source();
      auto a = offset(draft, region.begin), b = offset(draft, region.end);
      auto result = draft;
      result.replace(a, b - a, literal);
      auto checked = toml::parse(result);
      if (checked.at_path(f.name()) != test["value"])
        throw std::runtime_error(
            "Edit this value in the configuration file view.");
      return result;
    }
    return settings_config::insertAssignment(draft, f.section, f.key, literal, true, false);
  }
  void save(const Console &c) {
    try {
      std::string disk;
      const bool diskExists = fs::exists(file);
      if (diskExists && !paths::readFile(file, disk))
        throw std::runtime_error("Could not read the profile.");
      if (diskExists != baseExists || disk != base)
        throw std::runtime_error(
            "The emulator changed this file. Reload it before saving.");
      std::string result;
      if (!raw && !pending.empty()) {
        Editor edits(*this);
        if (tomlFormat)
          edits.table = toml::parse(edits.draft);
        for (const auto& f : fields) {
          auto it = pending.find(f.name());
          if (it == pending.end()) continue;
          edits.value = it->second;
          edits.draft = edits.change(f);
          if (tomlFormat)
            edits.table = toml::parse(edits.draft);
          else
            edits.ini = edits.entriesOf(edits.draft);
        }
        result = std::move(edits.draft);
      } else {
        result = raw ? draft : change(fields.at(selected));
      }
      if (!raw && c.settings.bindings == BindingStorage::Wyvern) {
        const auto profile = iniEntries(result);
        auto type = profile.find({"Pad2", "Type"});
        if (type != profile.end() && type->second.value == "DualShock2")
          result = settings_config::initializeWyvernPad2(std::move(result));
      }
      if (tomlFormat)
        (void)toml::parse(result);
      else if (yamlFormat || xmlFormat) {
        // Also checks that the file still reads.
        const auto updated = entriesOf(result);
        if (raw) {
          for (const auto &f : fields) {
            if (!f.range)
              continue;
            const auto next = updated.find({f.section, f.key});
            if (next == updated.end())
              continue;
            const auto prev = ini.find(next->first);
            if (prev != ini.end() && next->second.value == prev->second.value)
              continue;
            try {
              settings_config::validateValue(f.kind, f.choices,
                                             yamlFormat ? settings_config::yamlValue(next->second.value)
                                                        : settings_config::xmlValue(next->second.value),
                                             f.range);
            } catch (const std::exception &ex) {
              throw std::runtime_error(f.name() + " - " + ex.what());
            }
          }
        }
      } else if (raw) {
        std::istringstream input(result);
        std::string line;
        unsigned n = 0;
        while (std::getline(input, line)) {
          ++n;
          line = trim(line);
          if (line.empty() || line[0] == ';' || line[0] == '#')
            continue;
          if (line[0] == '[' ? line.find(']') == line.npos
                             : line.find('=') == line.npos)
            throw std::runtime_error("Invalid INI entry on line " +
                                     std::to_string(n));
        }
      }
      if (mupen && raw) {
        const auto updated = iniEntries(result, true);
        const auto &checked = c.settings.checkRawChoices;
        for (const auto &field : fields)
          if (std::find(checked.begin(), checked.end(), field.name()) != checked.end())
            settings_config::validateMupenChoiceEdit(ini, updated, field.section, field.key,
                                                     field.choices);
      }
      if (!paths::writeFileAtomic(file, result))
        throw std::runtime_error("Could not save the profile.");
      dirty = false;
      pending.clear();
      load(c);
      notice = "Saved. Changes apply on the next launch.";
    } catch (const std::exception &e) {
      notice = e.what();
    }
  }
};
// SDL's standardized button numbers 0–14 agree with Coppermine's SDL3 mapping.
constexpr const char *buttonNames[] = {
    "A", "B", "X", "Y", "View", "Guide", "Start", "Left stick click",
    "Right stick click", "LB", "RB", "D-pad Up", "D-pad Down", "D-pad Left", "D-pad Right"};
constexpr const char *titanButtons[] = {
    "A", "B", "X", "Y", "Back", "Guide", "Start", "LeftThumb", "RightThumb",
    "LeftBumper", "RightBumper", "DpadUp", "DpadDown", "DpadLeft", "DpadRight"};
constexpr int buttonCount = int(std::size(buttonNames));
// Reality and Scarab also bind the triggers; they follow the buttons as 15 and 16.
constexpr int leftTrigger = buttonCount, rightTrigger = buttonCount + 1;

const char *bindingLabel(int binding) {
  if (binding >= 0 && binding < buttonCount)
    return buttonNames[binding];
  return binding == leftTrigger ? "Left trigger" : binding == rightTrigger ? "Right trigger" : "Not bound";
}

// Reality and Scarab store SDL's controller names ("a", "leftshoulder", "lefttrigger"...).
std::string realityName(int binding) {
  if (binding == leftTrigger)
    return "lefttrigger";
  if (binding == rightTrigger)
    return "righttrigger";
  const char *name = SDL_GameControllerGetStringForButton(SDL_GameControllerButton(binding));
  return name ? name : "none";
}

int realityBinding(const std::string &name) {
  if (name == "lefttrigger")
    return leftTrigger;
  if (name == "righttrigger")
    return rightTrigger;
  const int button = SDL_GameControllerGetButtonFromString(name.c_str());
  return button >= 0 && button < buttonCount ? button : -1;
}

// Wyvern's names for SDL's standard buttons 0-14, then the triggers.
constexpr const char *wyvernButtons[] = {
    "FaceSouth", "FaceEast", "FaceWest", "FaceNorth", "Back", "Guide", "Start", "LeftStick",
    "RightStick", "LeftShoulder", "RightShoulder", "DPadUp", "DPadDown", "DPadLeft", "DPadRight"};
static_assert(std::size(wyvernButtons) == size_t(buttonCount));

// Wyvern binds port N to the Nth controller: "SDL-0/FaceSouth" for port 1's A button.
std::string wyvernName(int binding, int port) {
  const std::string device = "SDL-" + std::to_string(port) + "/";
  if (binding == leftTrigger)
    return device + "+LeftTrigger";
  if (binding == rightTrigger)
    return device + "+RightTrigger";
  return binding >= 0 && binding < buttonCount ? device + wyvernButtons[binding] : std::string();
}

int wyvernBinding(const std::string &value) {
  const auto slash = value.find('/');
  if (value.rfind("SDL-", 0) != 0 || slash == std::string::npos)
    return -1;
  const std::string name = value.substr(slash + 1);
  if (name == "+LeftTrigger")
    return leftTrigger;
  if (name == "+RightTrigger")
    return rightTrigger;
  for (int i = 0; i < buttonCount; ++i)
    if (name == wyvernButtons[i])
      return i;
  return -1;
}

int defaultBinding(const RemapAction &action) {
  return action.defaultControl.empty() ? -1 : realityBinding(action.defaultControl);
}

std::string titanButton(int button, int port) {
  return "Gamepad" + std::string(titanButtons[button]) + "@" + std::to_string(port);
}

int hollyButton(SDL_GameController *pad, int button) {
  const auto bind = SDL_GameControllerGetBindForButton(pad, SDL_GameControllerButton(button));
  if (bind.bindType == SDL_CONTROLLER_BINDTYPE_BUTTON)
    return bind.value.button;
  if (bind.bindType == SDL_CONTROLLER_BINDTYPE_HAT) {
    const int mask = bind.value.hat.hat_mask;
    const int dir = mask == SDL_HAT_UP ? 0 : mask == SDL_HAT_DOWN ? 1 :
                    mask == SDL_HAT_LEFT ? 2 : mask == SDL_HAT_RIGHT ? 3 : -1;
    if (dir >= 0)
      return ((bind.value.hat.hat + 1) << 8) | dir;
  }
  return -1;
}

std::string hollyDefaultBindings(SDL_GameController *pad) {
  std::string digital, analog;
  int buttons = 0, axes = 0;
  auto addButton = [&](int button, const char *key) {
    const int raw = hollyButton(pad, button);
    if (raw >= 0)
      digital += "bind" + std::to_string(buttons++) + " = " + std::to_string(raw) + ":" + key + "\n";
  };
  char *rawMapping = SDL_GameControllerMapping(pad);
  const std::string mapping = rawMapping ? rawMapping : "";
  SDL_free(rawMapping);
  auto addAxis = [&](const char *name, const char *negative, const char *positive) {
    // Read the raw axis and direction from the SDL mapping rather than assuming
    // that its standardized axis index is also the joystick axis index.
    const std::string prefix = "," + std::string(name) + ":";
    const auto start = mapping.find(prefix);
    if (start == std::string::npos)
      throw std::runtime_error("Create this controller's native Holly profile first.");
    const auto begin = start + prefix.size();
    const auto end = mapping.find(',', begin);
    const std::string value = mapping.substr(begin, end - begin);
    if (value.empty() || value[0] != 'a')
      throw std::runtime_error("Create this controller's native Holly profile first.");
    const bool inverted = value.back() == '~';
    const auto number = value.substr(1, value.size() - 1 - inverted);
    if (number.empty() || number.find_first_not_of("0123456789") != number.npos)
      throw std::runtime_error("Create this controller's native Holly profile first.");
    if (negative)
      analog += "bind" + std::to_string(axes++) + " = " + number + (inverted ? "+" : "-") + ":" + negative + "\n";
    analog += "bind" + std::to_string(axes++) + " = " + number + (inverted ? "-" : "+") + ":" + positive + "\n";
  };
  addButton(SDL_CONTROLLER_BUTTON_A, "btn_a");
  addButton(SDL_CONTROLLER_BUTTON_B, "btn_b");
  addButton(SDL_CONTROLLER_BUTTON_X, "btn_x");
  addButton(SDL_CONTROLLER_BUTTON_Y, "btn_y");
  addButton(SDL_CONTROLLER_BUTTON_LEFTSHOULDER, "btn_z");
  addButton(SDL_CONTROLLER_BUTTON_RIGHTSHOULDER, "btn_c");
  addButton(SDL_CONTROLLER_BUTTON_START, "btn_start");
  addButton(SDL_CONTROLLER_BUTTON_BACK, "btn_menu");
  addButton(SDL_CONTROLLER_BUTTON_GUIDE, "btn_dpad2_up");
  addButton(SDL_CONTROLLER_BUTTON_DPAD_UP, "btn_dpad1_up");
  addButton(SDL_CONTROLLER_BUTTON_DPAD_DOWN, "btn_dpad1_down");
  addButton(SDL_CONTROLLER_BUTTON_DPAD_LEFT, "btn_dpad1_left");
  addButton(SDL_CONTROLLER_BUTTON_DPAD_RIGHT, "btn_dpad1_right");
  addAxis("leftx", "axis_left", "axis_right");
  addAxis("lefty", "axis_up", "axis_down");
  addAxis("rightx", "axis2_left", "axis2_right");
  addAxis("righty", "axis2_up", "axis2_down");
  addAxis("lefttrigger", nullptr, "axis_trigger_left");
  addAxis("righttrigger", nullptr, "axis_trigger_right");
  return "[emulator]\nmapping_name = Arcadia controller\nversion = 4\n\n[digital]\n" +
      digital + "\n[analog]\n" + analog;
}

struct ButtonMapping {
  const Console &console;
  Editor &editor;
  SDL_GameController *pad;
  int port;
  toml::array xboxDevices;
  toml::table *xboxMap = nullptr;
  std::string titanTable;
  fs::path hollyFile;
  std::string hollyBase, hollySource;
  bool hollyExists = false;
  Entries hollyEntries, wyvernEntries;

  ButtonMapping(const Console &c, Editor &e, SDL_GameController *controller, int player)
      : console(c), editor(e), pad(controller), port(player) {
    auto *joystick = SDL_GameControllerGetJoystick(pad);
    const auto storage = console.settings.bindings;
    if (storage == BindingStorage::Coppermine) {
      if (const auto *devices = editor.table.at_path("input.gamepad_mappings").as_array())
        xboxDevices = *devices;
      const auto guid = editor.table.at_path("input.bindings.port" + std::to_string(port + 1))
                            .value_or(std::string{});
      // SDL2 and SDL3 can assign different GUIDs to the same physical controller.
      // Use Coppermine's native port assignment and confirm the hardware identity.
      Uint16 vendor = 0, product = 0;
      SDL_GetJoystickGUIDInfo(SDL_JoystickGetGUIDFromString(guid.c_str()),
                              &vendor, &product, nullptr, nullptr);
      if (guid.size() != 32 || !vendor || !product || vendor != SDL_JoystickGetVendor(joystick) ||
          product != SDL_JoystickGetProduct(joystick))
        throw std::runtime_error("Connect this controller to the selected port in Coppermine first.");
      toml::table *device = nullptr;
      for (auto &node : xboxDevices) {
        auto *existing = node.as_table();
        if (existing && (*existing)["gamepad_id"].value_or(std::string{}) == guid) {
          device = existing;
          break;
        }
      }
      if (!device) {
        xboxDevices.push_back(toml::table{{"gamepad_id", std::string(guid)}});
        device = xboxDevices.back().as_table();
        device->is_inline(true);
      }
      if (!device->contains("controller_mapping")) {
        toml::table table;
        table.is_inline(true);
        device->insert("controller_mapping", std::move(table));
      }
      xboxMap = (*device)["controller_mapping"].as_table();
      if (!xboxMap)
        throw std::runtime_error("The Coppermine controller mapping is invalid.");
    } else if (storage == BindingStorage::Titan) {
      const std::string root = "Input.Port" + std::to_string(port + 1);
      const auto peripheral = editor.table.at_path(root + ".PeripheralType").value_or(std::string{});
      if (peripheral != "ControlPad" && peripheral != "AnalogPad")
        throw std::runtime_error("Select a Control Pad or 3D Control Pad and save it first.");
      titanTable = root + "." + peripheral + ".Binds";
      if (!editor.table.at_path(titanTable).is_table())
        throw std::runtime_error("Start Titan once to create its default controller bindings.");
    } else if (storage == BindingStorage::Wyvern) {
      wyvernEntries = settings_config::wyvernPadEntries(editor.draft, port);
    } else if (storage == BindingStorage::SdlNames) {
      // Each port's buttons are in the settings file, read through the editor.
      (void)joystick;
    } else if (storage == BindingStorage::Holly) {
      const auto custom = editor.ini.find({"config", "Dreamcast.MappingsPath"});
      if (custom != editor.ini.end() && !custom->second.value.empty())
        throw std::runtime_error("Open Holly settings to edit a controller map in a custom folder.");
      const char *rawName = SDL_JoystickName(joystick);
      std::string name = "SDL_" + std::string(rawName ? rawName : "");
      for (char &ch : name)
        if (std::string_view("/\\:?*|\"<>").find(ch) != std::string_view::npos ||
            static_cast<unsigned char>(ch) < 32)
          ch = '-';
      const auto directory = editor.file.parent_path() / "mappings";
      const auto instance = directory / paths::fromUtf8(
          name + "-sdl_joystick_" + std::to_string(SDL_JoystickInstanceID(joystick)) + ".cfg");
      hollyFile = fs::exists(instance) ? instance : directory / paths::fromUtf8(name + ".cfg");
      hollyExists = fs::exists(hollyFile);
      if (hollyExists && !paths::readFile(hollyFile, hollyBase))
        throw std::runtime_error("Could not read the Holly controller profile.");
      hollySource = hollyExists ? hollyBase : hollyDefaultBindings(pad);
      hollyEntries = iniEntries(hollySource);
      const auto version = hollyEntries.find({"emulator", "version"});
      if (version == hollyEntries.end() || (version->second.value != "3" && version->second.value != "4"))
        throw std::runtime_error("Open and save this legacy controller map in Holly first.");
    } else {
      throw std::runtime_error("Arcadia can't remap this emulator's buttons.");
    }
  }

  const Entry *hollyEntry(const std::string &action) const {
    for (int i = 0;; ++i) {
      const auto it = hollyEntries.find({"digital", "bind" + std::to_string(i)});
      if (it == hollyEntries.end())
        return nullptr;
      const auto delimiter = it->second.value.find(':');
      if (delimiter != std::string::npos && it->second.value.substr(delimiter + 1) == action)
        return &it->second;
    }
  }

  Field realityField(const RemapAction &action) const {
    const int binding = defaultBinding(action);
    return {portText(console.settings.bindingSection, port + 1), action.key, "string", bindingText(binding), {}};
  }

  // How the settings file spells a binding.
  std::string bindingText(int binding) const {
    if (console.settings.bindings == BindingStorage::Wyvern)
      return wyvernName(binding, port);
    return binding >= 0 ? realityName(binding) : "none";
  }

  int current(const RemapAction &action) const {
    if (console.settings.bindings == BindingStorage::Wyvern) {
      const auto field = realityField(action);
      const auto it = wyvernEntries.find({field.section, field.key});
      if (it != wyvernEntries.end())
        return wyvernBinding(it->second.value);
      // Wyvern supplies defaults once, when it upgrades Arcadia's unversioned seed.
      if (editor.ini.count({"UI", "SettingsVersion"}) || editor.ini.count({field.section, field.key}) || port != 0)
        return -1;
      return defaultBinding(action);
    }
    if (console.settings.bindings == BindingStorage::SdlNames) {
      const auto field = realityField(action);
      auto it = editor.pending.find(field.name());
      return realityBinding(it == editor.pending.end() ? editor.current(field) : it->second);
    }
    if (xboxMap)
      return (*xboxMap)[action.key].value_or(defaultBinding(action));
    if (console.settings.bindings == BindingStorage::Titan) {
      const auto *inputs = editor.table.at_path(titanTable + "." + action.key).as_array();
      if (inputs)
        for (const auto &entry : *inputs)
          for (int i = 0; i < buttonCount; ++i)
            if (entry.value_or(std::string{}) == titanButton(i, port))
              return i;
    } else if (const auto *entry = hollyEntry(action.key)) {
      const auto raw = entry->value.substr(0, entry->value.find(':'));
      for (int i = 0; i < buttonCount; ++i)
        if (raw == std::to_string(hollyButton(pad, i)))
          return i;
    }
    return -1;
  }

  void save(const RemapAction &action, int button) {
    // Prepare legacy blank second ports before conflict detection, including a swap
    // onto a default button. Never report inferred mappings as already saved.
    const bool wyvern = console.settings.bindings == BindingStorage::Wyvern;
    std::string initialized;
    if (wyvern && port == 1 && wyvernEntries.empty()) {
      initialized = settings_config::initializeWyvernPad2(editor.draft);
      if (initialized != editor.draft)
        wyvernEntries = settings_config::wyvernPadEntries(initialized, port);
      else
        initialized.clear();
    }
    const int previous = current(action);
    if (previous == button && initialized.empty())
      return;
    const RemapAction *swap = nullptr;
    for (const auto &other : console.settings.actions) {
      if (&other == &action || current(other) != button)
        continue;
      // Back is a game button on some consoles (PlayStation Select); elsewhere it is a hotkey.
      if (swap || previous < 0 || (previous >= buttonCount && !sdlNamedBindings(console)) ||
          (previous == SDL_CONTROLLER_BUTTON_BACK && !console.settings.backIsGameButton) ||
          previous == SDL_CONTROLLER_BUTTON_GUIDE)
        throw std::runtime_error("That button is already in use. Choose an unused button.");
      swap = &other;
    }
    if (sdlNamedBindings(console)) {
      Editor updated(editor);
      if (!initialized.empty())
        updated.draft = std::move(initialized);
      auto assign = [&](const RemapAction &item, int binding) {
        if (wyvern) {
          const auto field = realityField(item);
          const auto entries = settings_config::wyvernPadEntries(updated.draft, port);
          updated.draft = settings_config::setIniValue(std::move(updated.draft), entries,
                                                       field.section, field.key, bindingText(binding), false);
          return;
        }
        updated.value = bindingText(binding);
        updated.draft = updated.change(realityField(item));
        updated.ini = iniEntries(updated.draft, updated.mupen);
      };
      assign(action, button);
      if (swap)
        assign(*swap, previous);
      writeMapping(editor.file, editor.baseExists, editor.base, updated.draft);
      editor.load(console);
      editor.notice = "Binding saved. It applies on the next launch.";
      return;
    }
    if (xboxMap) {
      xboxMap->insert_or_assign(action.key, button);
      if (swap)
        xboxMap->insert_or_assign(swap->key, previous);
      const Field field{"input", "gamepad_mappings", "array", "", {}};
      std::ostringstream literal;
      literal << toml::toml_formatter(xboxDevices);
      editor.value = literal.str();
      writeConfig(editor.change(field));
    } else if (console.settings.bindings == BindingStorage::Titan) {
      Editor updated(editor);
      updated.table = toml::parse(updated.draft); // Restore source ranges after copying the tree.
      auto replace = [&](const RemapAction &item, int from, int to) {
        const auto path = titanTable + "." + item.key;
        const auto *existing = updated.table.at_path(path).as_array();
        if (!existing)
          throw std::runtime_error("Start Titan once to create its default controller bindings.");
        toml::array inputs = *existing;
        bool replaced = false;
        for (auto &entry : inputs) {
          const auto value = entry.value_or(std::string{});
          if (from >= 0 && value == titanButton(from, port)) {
            *entry.as_string() = titanButton(to, port);
            replaced = true;
            break;
          }
        }
        if (!replaced)
          inputs.push_back(titanButton(to, port));
        std::ostringstream literal;
        literal << toml::toml_formatter(inputs);
        updated.value = literal.str();
        updated.draft = updated.change({titanTable, item.key, "array", "", {}});
        updated.table = toml::parse(updated.draft);
      };
      replace(action, previous, button);
      if (swap)
        replace(*swap, button, previous);
      writeConfig(updated.draft);
    } else {
      const int raw = hollyButton(pad, button);
      if (raw < 0)
        throw std::runtime_error("Holly does not expose this control as a digital button.");
      const auto *source = hollyEntry(action.key);
      const auto *other = swap ? hollyEntry(swap->key) : nullptr;
      // A raw button already mapped to a non-editable action must not overwrite
      // emulator hotkeys or any other device's mapping.
      for (int i = 0;; ++i) {
        const auto it = hollyEntries.find({"digital", "bind" + std::to_string(i)});
        if (it == hollyEntries.end())
          break;
        if (&it->second != source && &it->second != other &&
            it->second.value.compare(0, std::to_string(raw).size() + 1, std::to_string(raw) + ":") == 0)
          throw std::runtime_error("This button is assigned to another Holly action.");
      }
      std::vector<std::pair<Entry, std::string>> changes;
      if (source)
        changes.emplace_back(*source, std::to_string(raw) + ":" + action.key);
      else {
        const auto heading = hollySource.find("[digital]");
        if (heading == std::string::npos)
          throw std::runtime_error("Create this controller's native Holly profile first.");
        size_t index = 0;
        while (hollyEntries.count({"digital", "bind" + std::to_string(index)}))
          ++index;
        const auto end = hollySource.find('\n', heading);
        if (end == std::string::npos)
          throw std::runtime_error("The Holly controller map is incomplete.");
        changes.emplace_back(Entry{"", end + 1, end + 1},
                             "bind" + std::to_string(index) + " = " + std::to_string(raw) + ":" + action.key + "\n");
      }
      if (other)
        changes.emplace_back(*other, std::to_string(hollyButton(pad, previous)) + ":" + swap->key);
      std::sort(changes.begin(), changes.end(), [](const auto &a, const auto &b) {
        return a.first.start > b.first.start;
      });
      for (const auto &change : changes)
        hollySource.replace(change.first.start, change.first.end - change.first.start, change.second);
      writeMapping(hollyFile, hollyExists, hollyBase, hollySource);
      editor.notice = "Binding saved. It applies on the next launch.";
    }
  }

  static void writeMapping(const fs::path &file, bool existed, const std::string &base,
                           const std::string &result) {
    std::string disk;
    const bool exists = fs::exists(file);
    if (exists != existed || (exists && (!paths::readFile(file, disk) || disk != base)))
      throw std::runtime_error("The controller profile changed on disk. Reopen the binding editor and try again.");
    if (!paths::writeFileAtomic(file, result))
      throw std::runtime_error("Could not save the controller profile.");
  }

  void writeConfig(const std::string &result) {
    (void)toml::parse(result);
    writeMapping(editor.file, editor.baseExists, editor.base, result);
    editor.load(console);
    editor.notice = "Binding saved. It applies on the next launch.";
  }
};

static void buttonRemapping(const Console &console, Editor &editor) {
  struct Capture {
    std::unique_ptr<SDL_GameController, decltype(&SDL_GameControllerClose)> pad{nullptr, SDL_GameControllerClose};
    int port = 0;
    int action = 0;
    int pressed = -1;
    int captured = -1;
    bool armed = false;
    std::string error;
  };
  static std::map<std::string, Capture> captures;
  auto &capture = captures[console.id];
  ImGui::BeginDisabled(editor.dirty);
  if (ImGui::Button("Remap buttons")) {
    capture.pad.reset();
    capture.error.clear();
    capture.action = 0;
    capture.pressed = capture.captured = -1;
    capture.armed = false;
    editor.load(console);
    if (!SDL_WasInit(SDL_INIT_GAMECONTROLLER) && SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
      capture.error = SDL_GetError();
    ImGui::OpenPopup("Controller button remapping");
  }
  ImGui::EndDisabled();

  if (!ImGui::BeginPopupModal("Controller button remapping", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    return;
  ImGui::SetNextItemWidth(desk::px(280));
  if (capture.pad && !SDL_GameControllerGetAttached(capture.pad.get())) {
    capture.pad.reset();
    capture.captured = capture.pressed = -1;
  }
  if (!capture.pad) {
    int only = -1;
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
      if (!SDL_IsGameController(i))
        continue;
      if (only >= 0) {
        only = -1;
        break;
      }
      only = i;
    }
    if (only >= 0)
      capture.pad.reset(SDL_GameControllerOpen(only));
  }
  const char *controllerName = capture.pad ? SDL_GameControllerName(capture.pad.get()) : nullptr;
  if (ImGui::BeginCombo("Controller", controllerName ? controllerName : "Select a connected controller")) {
    for (int i = 0; i < SDL_NumJoysticks(); ++i) {
      if (!SDL_IsGameController(i))
        continue;
      ImGui::PushID(i);
      if (ImGui::Selectable(SDL_GameControllerNameForIndex(i))) {
        capture.pad.reset(SDL_GameControllerOpen(i));
        capture.armed = false;
        capture.captured = capture.pressed = -1;
        capture.error = capture.pad ? "" : SDL_GetError();
      }
      ImGui::PopID();
    }
    ImGui::EndCombo();
  }

  if (capture.pad) {
    const int ports = console.settings.bindingPorts;
    if (ports > 1) {
      for (int port = 0; port < ports; ++port) {
        if (port != 0)
          ImGui::SameLine();
        if (ImGui::RadioButton(("Port " + std::to_string(port + 1)).c_str(), capture.port == port)) {
          capture.port = port;
          capture.armed = false;
          capture.captured = capture.pressed = -1;
        }
      }
    }
    const auto &actions = console.settings.actions;
    ImGui::SetNextItemWidth(desk::px(280));
    capture.action = std::min(capture.action, int(actions.size()) - 1);
    if (ImGui::BeginCombo("Game button", actions[capture.action].label.c_str())) {
      for (int i = 0; i < int(actions.size()); ++i)
        if (ImGui::Selectable(actions[i].label.c_str(), capture.action == i)) {
          capture.action = i;
          capture.armed = false;
          capture.captured = capture.pressed = -1;
        }
      ImGui::EndCombo();
    }
    try {
      // Use the native file as the source of truth, including what the
      // emulator wrote during its last session.
      ButtonMapping mapping(console, editor, capture.pad.get(), capture.port);
      const auto &action = actions[capture.action];
      const int current = mapping.current(action);
      ImGui::Text("Current binding: %s", current >= 0 && current < buttonCount + 2
                  ? bindingLabel(current) : "No standard button");
      if (!console.settings.bindingNote.empty())
        ImGui::TextDisabled("%s", console.settings.bindingNote.c_str());
      constexpr int waitingForNeutral = -2;
      if (ImGui::Button("Capture button")) {
        capture.armed = true;
        capture.captured = -1;
        capture.pressed = waitingForNeutral;
        capture.error.clear();
      }
      if (capture.armed) {
        // Ignore the button used to activate Capture until all buttons are up.
        auto pressed = [&](int binding) {
          if (binding == leftTrigger || binding == rightTrigger)
            return SDL_GameControllerGetAxis(capture.pad.get(), binding == leftTrigger
                       ? SDL_CONTROLLER_AXIS_TRIGGERLEFT : SDL_CONTROLLER_AXIS_TRIGGERRIGHT) > 16000;
          return SDL_GameControllerGetButton(capture.pad.get(), SDL_GameControllerButton(binding)) != 0;
        };
        const int bindings = sdlNamedBindings(console) ? buttonCount + 2 : buttonCount;
        int down = -1;
        for (int i = 0; i < bindings; ++i)
          if (pressed(i)) {
            down = i;
            break;
          }
        if (console.settings.bindings == BindingStorage::Wyvern && pressed(SDL_CONTROLLER_BUTTON_GUIDE)) {
          capture.armed = false;
          capture.pressed = capture.captured = -1;
        } else if (capture.pressed == waitingForNeutral) {
          if (down < 0)
            capture.pressed = -1;
        } else if (capture.pressed < 0 && down >= 0) {
          if ((down != SDL_CONTROLLER_BUTTON_BACK || console.settings.backIsGameButton) &&
              down != SDL_CONTROLLER_BUTTON_GUIDE)
            capture.pressed = down;
        } else if (capture.pressed >= 0 && !pressed(capture.pressed)) {
          capture.captured = capture.pressed;
          capture.armed = false;
        }
        ImGui::TextUnformatted(sdlNamedBindings(console) ? "Press and release a controller button or trigger."
                                                            : "Press and release a controller button.");
      }
      if (capture.captured >= 0) {
        ImGui::Text("New binding: %s", bindingLabel(capture.captured));
        if (ImGui::Button("Apply binding")) {
          mapping.save(action, capture.captured);
          capture.captured = -1;
          capture.error.clear();
        }
      }
    } catch (const std::exception &e) {
      capture.error = e.what();
    }
  }
  if (!capture.error.empty())
    ImGui::TextWrapped("%s", capture.error.c_str());
  else if (!editor.notice.empty())
    ImGui::TextWrapped("%s", editor.notice.c_str());
  if (ImGui::Button("Done") || ImGui::IsKeyPressed(ImGuiKey_Escape, false)) {
    capture.armed = false;
    capture.pad.reset();
    ImGui::CloseCurrentPopup();
  }
  ImGui::EndPopup();
}

static void commonSettings(const Console &c, Editor &editor) {
  const auto &profile = c.settings;
  auto value = [&](const Field &field) {
    auto it = editor.pending.find(field.name());
    return it == editor.pending.end() ? editor.current(field) : it->second;
  };
  auto edit = [&](const Field &field, std::string next) {
    if (next == editor.current(field))
      editor.pending.erase(field.name());
    else
      editor.pending[field.name()] = std::move(next);
    editor.dirty = !editor.pending.empty();
    editor.notice.clear();
  };

  ImGui::PushID("Common settings");
  ImGui::BeginDisabled(editor.dirty && editor.pending.empty());
  ImGui::SeparatorText("Video");
  auto checkbox = [&](const SettingField &setting, const char *label) {
    const auto field = fieldOf(setting);
    bool enabled = isOn(value(field));
    if (ImGui::Checkbox(label, &enabled))
      edit(field, editor.boolText(enabled));
  };
  auto combo = [&](const SettingField &choice) {
    const auto field = fieldOf(choice);
    const auto current = value(field);
    const auto selected = std::find(field.choices.begin(), field.choices.end(), current);
    const auto label = selected == field.choices.end() ? "Custom (" + current + ")"
        : choice.labels[selected - field.choices.begin()];
    ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .58f, desk::px(330)));
    if (ImGui::BeginCombo(field.title.c_str(), label.c_str())) {
      for (size_t i = 0; i < field.choices.size(); ++i) {
        const bool active = field.choices[i] == current;
        if (ImGui::Selectable(choice.labels[i].c_str(), active))
          edit(field, field.choices[i]);
        if (active)
          ImGui::SetItemDefaultFocus();
      }
      ImGui::EndCombo();
    }
  };
  // Switches first, then lists, in the order the console description gives.
  auto controls = [&](const std::vector<SettingField> &settings) {
    for (const auto &setting : settings)
      if (setting.choices.empty())
        checkbox(setting, setting.title.c_str());
    for (const auto &setting : settings)
      if (!setting.choices.empty())
        combo(setting);
  };
  checkbox(profile.fullscreen, "Start in fullscreen");
  controls(profile.video);

  ImGui::SeparatorText("Audio");
  const auto volumeText = value(fieldOf(profile.volume));
  double volume = 0;
  std::istringstream volumeInput(volumeText);
  volumeInput.imbue(std::locale::classic());
  if (!(volumeInput >> volume) || !std::isfinite(volume))
    volume = 0;
  int percent = int(std::lround(std::clamp(volume * 100 / profile.volumeScale, 0.0, double(editor.volumeLimit))));
  ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .58f, desk::px(330)));
  if (ImGui::SliderInt(profile.volumeLabel.c_str(), &percent, 0, editor.volumeLimit, "%d%%")) {
    if (profile.volumeScale == 100)
      edit(fieldOf(profile.volume), std::to_string(percent));
    else {
      std::ostringstream out;
      out.imbue(std::locale::classic());
      out << std::fixed << std::setprecision(2) << percent / 100.0;
      edit(fieldOf(profile.volume), out.str());
    }
  }

  controls(profile.audio);

  if (!profile.ports.empty() || profile.bindings != BindingStorage::None)
    ImGui::SeparatorText(profile.portsHeading.c_str());
  for (const auto &port : profile.ports)
    combo(port);
  if (profile.bindings != BindingStorage::None)
    buttonRemapping(c, editor);

  ImGui::BeginDisabled(editor.pending.empty());
  if (ImGui::Button("Save changes"))
    editor.save(c);
  ImGui::SameLine();
  if (ImGui::Button("Discard changes")) {
    editor.pending.clear();
    editor.dirty = false;
    editor.notice.clear();
    editor.load(c);
  }
  ImGui::EndDisabled();
  ImGui::EndDisabled();
  if (!editor.notice.empty())
    ImGui::TextWrapped("%s", editor.notice.c_str());
  ImGui::PopID();
}

// The About page: installed version, the last run's commit and the lines of
// the emulator's log the console description names.
static void aboutPage(const Console& console, const Editor& editor) {
  static std::map<std::string, std::string> versions, systems, sessions;
  static std::map<std::string, int> frames;
  auto &version = versions[console.id], &system = systems[console.id], &session = sessions[console.id];
  auto frame = frames.try_emplace(console.id, -2).first;
  const auto logs = paths::consoleRoot(console.id) / "logs";
  if (frame->second != ImGui::GetFrameCount()-1) {
    auto state = loadState(console);
    version = state.current ? state.current->tag : "Not installed";
    system.clear(); session.clear();
    std::ifstream in(logs / paths::fromUtf8(console.settings.aboutLog));
    std::string line;
    for(int n=0;n<35 && std::getline(in,line);++n)
      for(const auto& prefix:console.settings.aboutLines)
        if(line.rfind(prefix,0)==0) system+=line+"\n";
    std::string contents;
    if(paths::readFile(logs/"last-session.json", contents)){
      auto j=Json::parse(contents,nullptr,false);
      if(j.is_object() && j.contains("commit") && j["commit"].is_string())
        session=j["commit"].get<std::string>();
    }
  }
  frame->second = ImGui::GetFrameCount();
  ImGui::SeparatorText("Build information");
  ImGui::Text("%s %s",console.emulator.c_str(),version.c_str());
  if(!session.empty()) ImGui::TextWrapped("Last run commit: %s",session.c_str());
  ImGui::SeparatorText("System information");
  ImGui::TextWrapped("%s",system.empty()?"System information appears after the first run.":system.c_str());
  ImGui::SeparatorText("Configuration");
  ImGui::TextWrapped("%s",paths::toUtf8(editor.file).c_str());
  if(ImGui::Button("Open logs")) paths::openFolder(logs);
  ImGui::SameLine();
  if(ImGui::Button("Project on GitHub")) SDL_OpenURL(("https://github.com/" + console.repo).c_str());
}

static bool pageRow(const ConsoleSettings& settings, const Editor& editor, const Field& f, std::string& value) {
  const bool folder=f.key=="games_dir" || f.key=="screenshot_dir";
  const bool file=f.section=="sys.files" || f.key=="gamecontrollerdb_path";
  ImGui::PushID(f.name().c_str());
  ImGui::TableNextRow();
  ImGui::TableSetColumnIndex(0);
  ImGui::TextWrapped("%s", f.title.c_str());
  if(!f.hint.empty()) {
    ImGui::PushStyleColor(ImGuiCol_Text,ImGui::GetStyleColorVec4(ImGuiCol_TextDisabled));
    ImGui::TextWrapped("%s",f.hint.c_str());
    ImGui::PopStyleColor();
  }
  ImGui::TableSetColumnIndex(1);
  bool changed=false;
  ImGui::SetNextItemWidth(-1);
  if(f.kind=="bool") {
    bool enabled=isOn(value);
    changed=ImGui::Checkbox("##enabled",&enabled);
    if(changed)value=editor.boolText(enabled);
  } else if(!f.choices.empty()) {
    if(ImGui::BeginCombo("##choice",choiceLabel(settings,f,value).c_str())){
      for(const auto& option:f.choices)
        if(ImGui::Selectable(choiceLabel(settings,f,option).c_str(),option==value)){value=option;changed=true;}
      ImGui::EndCombo();
    }
  } else if (f.name() == settings.volume.section + "." + settings.volume.key) {
    double stored = std::strtod(value.c_str(), nullptr);
    if (!std::isfinite(stored))
      stored = 0;
    int percent = int(std::lround(std::clamp(stored * 100 / settings.volumeScale, 0., double(editor.volumeLimit))));
    if (ImGui::SliderInt("##volume", &percent, 0, editor.volumeLimit, "%d%%")) {
      value = settings.volumeScale == 100 ? std::to_string(percent) : std::to_string(percent / 100.);
      changed = true;
    }
  } else {
    bool secret=f.key.find("token")!=std::string::npos;
    changed=ImGui::InputText("##value",&value,secret?ImGuiInputTextFlags_Password:0);
    if(folder || file) {
      if(ImGui::SmallButton("Browse...")){
        auto chosen=folder?App::pickFolder():pickSettingsFile();
        if(!chosen.empty()){value=chosen;changed=true;}
      }
      ImGui::SameLine();
      if(ImGui::SmallButton("Clear")){value.clear();changed=true;}
    }
    if(f.section=="general.log_upload" && f.key=="token")
      ImGui::TextDisabled("%s",value.empty()?"No GitHub token set":"Token configured");
  }
  ImGui::PopID();
  return changed;
}

// The full list as pages, by each catalogue entry's "page", with an About page
// when the console description names a log.
static void mosaicPreview(const Editor& editor, const std::string& page) {
  auto value = [&](const std::string& key) -> std::string {
    if (auto it = editor.pending.find(key); it != editor.pending.end()) return it->second;
    for (const auto& field : editor.fields)
      if (field.name() == key) return editor.current(field);
    return {};
  };
  if (page == "Display") {
    auto aspect = value("Video.aspect");
    auto crop = value("Video.crop");
    int rows = crop == "8 lines" ? 208 : crop == "4 lines" ? 216 : 224;
    float ratio = aspect == "Square pixels" ? 256.f/rows :
                  aspect == "Fill window" ? 16.f/9 : 4.f/3;
    int h = std::min(1080, int(1920/ratio + .01f));
    if (isOn(value("Video.integer"))) h -= h % rows;
    int w = int(h * ratio + .5f);
    ImGui::SeparatorText("Preview on a 1920 x 1080 screen");
    const ImVec2 p = ImGui::GetCursorScreenPos();
    float scale = std::min(ImGui::GetContentRegionAvail().x,desk::px(220))/1920.f;
    float x = p.x + (1920-w)*scale/2, y = p.y + (1080-h)*scale/2;
    auto* draw = ImGui::GetWindowDrawList();
    draw->AddRectFilled(p, ImVec2(p.x+1920*scale,p.y+1080*scale),IM_COL32(24,30,42,255));
    draw->AddRectFilled(ImVec2(x,y),ImVec2(x+w*scale,y+h*scale),ImGui::GetColorU32(ImGuiCol_ButtonActive));
    ImGui::Dummy(ImVec2(1920*scale,1080*scale));
    ImGui::Text("%d x %d output   /   %d visible lines",w,h,rows);
  }
#ifdef _WIN32
  if (page == "Controllers") {
    static const std::map<std::string,WORD> buttons{
      {"Up",1},{"Down",2},{"Left",4},{"Right",8},{"Start",16},{"Back",32},
      {"LS",64},{"RS",128},{"LB",256},{"RB",512},{"A",4096},{"B",8192},{"X",16384},{"Y",32768}};
    ImGui::SeparatorText("Live input");
    for (int i=1;i<=2;++i) {
      auto section = "Pad"+std::to_string(i);
      auto device = value(section+".device");
      XINPUT_STATE state{};
      std::string label = "Off";
      if (device.size()==5 && device.substr(0,4)=="Pad ") {
        label = "Disconnected";
        if (!XInputGetState(device[4]-'1', &state)) {
          label.clear();
          for (const auto& f : editor.fields) {
            if (f.section != section || f.key == "device") continue;
            auto it = buttons.find(value(f.name()));
            if (it != buttons.end() && (state.Gamepad.wButtons & it->second))
              label += f.title + "  ";
          }
          if (label.empty()) label = "Ready";
        }
      }
      ImGui::Text("P%d   %s", i, label.c_str());
      if (i==1) ImGui::SameLine(desk::px(275));
    }
  }
#endif
}

static void settingsPages(const Console& console, Editor& e, App* app, size_t index) {
  const auto& settings = console.settings;
  std::vector<std::string> pages = settings.pages;
  if(!settings.aboutLog.empty()) pages.push_back("About");
  static std::map<std::string,int> pageByConsole;
  int& page=pageByConsole[console.id];
  page=std::clamp(page,0,int(pages.size())-1);
  const bool about=!settings.aboutLog.empty() && page==int(pages.size())-1;
  ImGui::BeginDisabled(e.pending.empty());
  if(ImGui::Button("Save changes")) e.save(console);
  ImGui::EndDisabled();
  ImGui::SameLine();
  if(ImGui::Button(e.dirty?"Discard edits and reload":"Reload settings")){
    e.pending.clear();e.dirty=false;e.notice.clear();e.load(console);
  }
  ImGui::SameLine();
  ImGui::BeginDisabled(e.dirty);
  if (ImGui::Button("Edit configuration file")) { e.raw=true; e.load(console); }
  ImGui::EndDisabled();
  if (settings.directPages) {
    ImGui::SameLine();
    if (ImGui::Button("Reset page")) {
      for (const auto& f : e.fields) {
        if (f.page != pages[page]) continue;
        if (e.current(f) == f.initial) e.pending.erase(f.name());
        else e.pending[f.name()] = f.initial;
      }
      e.dirty = !e.pending.empty();
      e.notice = "Page defaults restored in the editor. Save changes to apply.";
    }
  }
  if(!e.notice.empty()) ImGui::TextWrapped("%s",e.notice.c_str());
  float height=std::clamp(ImGui::GetContentRegionAvail().y-desk::px(90),desk::px(220),desk::px(620));
  ImGui::BeginChild("Settings pages",ImVec2(desk::px(settings.directPages ? 152 : 116),height),ImGuiChildFlags_Borders);
  for(int i=0;i<int(pages.size());++i)
    if(ImGui::Selectable(pages[i].c_str(),page==i,0,ImVec2(0,desk::px(26)))) {
      page=i;
      if(settings.directPages) e.filter.Clear();
    }
  ImGui::EndChild();ImGui::SameLine();
  const auto& name=pages[page];
  ImGui::PushID(name.c_str());
  ImGui::BeginChild("Settings page",ImVec2(0,height),ImGuiChildFlags_Borders);
  if(about)aboutPage(console,e);
  else {
    if (console.id == "snes" && name == "Controllers") mosaicPreview(e,name);
    e.filter.Draw("Filter this page");
    auto visible = [&](const Field& f) {
      return f.page == name && e.filter.PassFilter((f.title + " " + f.name() + " " + f.group).c_str());
    };
    std::vector<std::string> groups;
    if(auto order=settings.groupOrder.find(name);order!=settings.groupOrder.end())groups=order->second;
    for(const auto& f:e.fields)
      if(f.page==name && std::find(groups.begin(),groups.end(),f.group)==groups.end())groups.push_back(f.group);
    for(const auto& group:groups) {
      if (std::none_of(e.fields.begin(),e.fields.end(),[&](const Field& f){return visible(f) && f.group==group;})) continue;
      if (!group.empty())
        ImGui::SeparatorText(group.c_str());
      if(ImGui::BeginTable(group.empty() ? "##fields" : group.c_str(),2,ImGuiTableFlags_SizingStretchProp)){
        ImGui::TableSetupColumn("Setting",ImGuiTableColumnFlags_WidthStretch,.56f);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch,.44f);
        for(const auto& f:e.fields) {
          if(!visible(f) || f.group!=group)continue;
          auto it=e.pending.find(f.name());
          auto current=e.current(f);
          auto value=it==e.pending.end()?current:it->second;
          if(pageRow(settings,e,f,value)){
            if(value==current)e.pending.erase(f.name());else e.pending[f.name()]=value;
            e.dirty=!e.pending.empty();e.notice.clear();
          }
        }
        ImGui::EndTable();
      }
    }
    if (console.id == "snes" && name == "Display") mosaicPreview(e,name);
    const auto action=settings.pageActions.find(name);
    if(app && action!=settings.pageActions.end()) {
      std::string label=action->second;
      if(const auto at=label.find("{emulator}");at!=std::string::npos)label.replace(at,10,console.emulator);
      ImGui::BeginDisabled(e.dirty || !desk::canPlay(*app,app->consoles()[index]));
      if(ImGui::Button(label.c_str()))app->play(index,nullptr,true);
      ImGui::EndDisabled();
    }
  }
  ImGui::EndChild();ImGui::PopID();
}

} // namespace

bool emulatorStartsFullscreen(const Console &c) {
  // New profiles start games in fullscreen (README, "Using it").
  if (!c.settings.present)
    return true;
  // Read the saved setting, without loading the UI catalog or applying draft edits.
  Editor profile;
  profile.configure(c);
  try {
    profile.readProfile(c);
    if (profile.tomlFormat)
      profile.table = toml::parse(profile.draft);
    else
      profile.ini = profile.entriesOf(profile.draft);
    return isOn(profile.current(fieldOf(c.settings.fullscreen)));
  } catch (const std::exception &) {
    return false;
  }
}

void emulatorSettings(const Console &c, App* app, size_t index) {
  if (!c.settings.present)
    return;
  if (!ImGui::CollapsingHeader("Emulator configuration",
                               ImGuiTreeNodeFlags_DefaultOpen))
    return;
  static std::map<std::string, Editor> editors;
  auto &e = editors[c.id];
  int frame = ImGui::GetFrameCount();
  if (e.frame != frame - 1 && !e.dirty)
    e.load(c);
  e.frame = frame;
  if (!e.error.empty())
    ImGui::TextWrapped("%s", e.error.c_str());
  if (e.loaded && !e.raw) {
    if (c.settings.directPages) {
      ImGui::TextDisabled("Changes apply on the next launch. Use a build that supports this profile.");
      settingsPages(c, e, app, index);
      return;
    }
    commonSettings(c, e);
    if (!ImGui::CollapsingHeader("Advanced configuration"))
      return;
  }
  if (e.loaded && e.paged && !e.raw) {
    settingsPages(c,e,app,index);
    return;
  }
  if (e.loaded) {
    if (!e.raw && !e.fields.empty()) {
      e.filter.Draw("Filter settings");
      const auto &f = e.fields[e.selected];
      ImGui::BeginDisabled(e.dirty);
      if (ImGui::BeginCombo("Setting", fieldLabel(c.settings, f).c_str())) {
        for (int i = 0; i < int(e.fields.size()); ++i) {
          auto label = fieldLabel(c.settings, e.fields[i]);
          if (e.filter.PassFilter(label.c_str()) &&
              ImGui::Selectable(label.c_str(), i == e.selected))
            e.select(i);
        }
        ImGui::EndCombo();
      }
      ImGui::EndDisabled();
      if (f.kind == "bool") {
        bool enabled = isOn(e.value);
        if (ImGui::Checkbox("Enabled", &enabled)) {
          e.value = e.boolText(enabled);
          e.dirty = true;
        }
      } else if (!f.choices.empty()) {
        if (ImGui::BeginCombo("Value", choiceLabel(c.settings, f, e.value).c_str())) {
          for (const auto &opt : f.choices)
            if (ImGui::Selectable(choiceLabel(c.settings, f, opt).c_str(), e.value == opt)) {
              e.value = opt;
              e.dirty = true;
            }
          ImGui::EndCombo();
        }
      } else {
        auto key = f.key;
        std::transform(key.begin(), key.end(), key.begin(),
                       [](unsigned char ch) { return char(std::tolower(ch)); });
        bool secret =
            key.find("token") != key.npos || key.find("password") != key.npos;
        if (ImGui::InputText("Value", &e.value,
                             secret ? ImGuiInputTextFlags_Password : 0))
          e.dirty = true;
      }
    } else if (e.raw && ImGui::InputTextMultiline("##file", &e.draft,
                                                  ImVec2(-1, desk::px(180))))
      e.dirty = true;
    ImGui::BeginDisabled(!e.dirty);
    if (ImGui::Button("Save changes"))
      e.save(c);
    ImGui::EndDisabled();
    ImGui::SameLine();
    ImGui::BeginDisabled(e.dirty);
    if (ImGui::Button(e.raw ? "Show settings" : "Edit configuration file")) {
      e.raw = !e.raw;
      e.load(c);
    }
    ImGui::EndDisabled();
    ImGui::SameLine();
  }
  if (ImGui::Button(e.dirty ? "Discard edits and reload" : "Reload settings")) {
    e.dirty = false;
    e.pending.clear();
    e.notice.clear();
    e.load(c);
  }
  if (!e.notice.empty())
    ImGui::TextWrapped("%s", e.notice.c_str());
}
