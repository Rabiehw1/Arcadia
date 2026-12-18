// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by Arcadia contributors on 2026-12-18 for product settings and credits.
#include "emulator-settings.h"
#include "settings-config.h"
#include "desk.h"
#include "paths.h"
#include "app.h"
#include "artwork.h"
#include <SDL.h>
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
  std::string name() const { return section + "." + key; }
  std::string label() const {
    if (key == "scarab_use_mednafen_memcard0_method")
      return "Memory Card Method";
    const bool scarab = section.size() > 7 && section.compare(section.size() - 7, 7, "-Scarab") == 0;
    if ((section == "Video-Reality" || scarab) && !title.empty())
      return title + "  (" + name() + ")";
    static const std::map<std::string, std::string> labels{
        {"sys.mem_limit", "Xbox memory (MiB)"},
        {"display.renderer", "Graphics renderer"},
        {"config.pvr.rend", "Graphics renderer"},
        {"config.rend.Resolution", "Render resolution"},
        {"display.quality.surface_scale", "Render resolution scale"},
        {"display.window.vsync", "Vertical sync"},
        {"config.rend.vsync", "Vertical sync"},
        {"config.aica.Volume", "Audio volume"},
        {"audio.volume_limit", "Audio volume limit"},
        {"Video-Reality.Upscale", "Internal resolution"},
        {"Video-Reality.VSync", "Vertical sync"},
        {"Audio-Reality.Volume", "Audio volume"},
        {"Core-Scarab.scarab_internal_resolution", "Internal resolution"},
        {"Audio-Scarab.Volume", "Audio volume"}};
    auto it = labels.find(name());
    return it == labels.end() ? name() : it->second + "  (" + name() + ")";
  }
  std::string choiceLabel(const std::string &option) const {
    if (key == "scarab_use_mednafen_memcard0_method") {
      if (option == "libretro") return "Standard (.srm)";
      if (option == "mednafen") return "Scarab (.mcr)";
    }
    if (key == "scarab_cpu_dynarec" && option == "disabled")
      return "Disabled (Scarab Interpreter)";
    if (section == "Video-Reality" && key == "Upscale")
      return option + "x" + (option == "1" ? " (native)" : "");
    if (key == "scarab_internal_resolution" && option == "1x(native)")
      return "1x (native)";
    if (key == "pvr.rend") {
      static const char *renderers[] = {"OpenGL",
                                        "DirectX 9",
                                        "DirectX 11",
                                        "OpenGL (per-pixel sorting)",
                                        "Vulkan",
                                        "Vulkan (per-pixel sorting)",
                                        "DirectX 11 (per-pixel sorting)"};
      if (option.size() == 1 && option[0] >= '0' && option[0] <= '6')
        return renderers[option[0] - '0'];
    }
    return option;
  }
};
struct CommonChoice {
  Field field;
  std::vector<std::string> labels;
};

struct CommonProfile {
  Field fullscreen;
  Field volume;
  int volumeScale = 1;
  std::vector<Field> video;
  std::vector<Field> audio;
  std::vector<CommonChoice> audioChoices;
  std::vector<CommonChoice> ports;
  std::vector<CommonChoice> videoChoices;
};

const CommonProfile &commonProfile(const std::string &id) {
  static const CommonProfile xbox = [] {
    CommonProfile profile{
        {"display.window", "fullscreen_on_startup", "bool", "false", {}},
        {"audio", "volume_limit", "number", "1", {}}, 1,
        {{"display.window", "vsync", "bool", "true", {}, "", "", "Vertical sync"}},
        {{"audio", "use_dsp", "bool", "false", {}, "", "", "Real-time DSP processing"}}};
    for (int port = 1; port <= 4; ++port) {
      const auto number = std::to_string(port);
      profile.ports.push_back({
          {"input.bindings", "port" + number + "_driver", "enum", "",
           {"", "usb-xbox-gamepad", "usb-xbox-gamepad-s"}, "", "", "Port " + number},
          {"Xbox Duke (default)", "Xbox Duke", "Xbox Controller S"}});
    }
    return profile;
  }();
  static const CommonProfile saturn = [] {
    CommonProfile profile{
        {"Video", "FullScreen", "bool", "false", {}},
        {"Audio", "Volume", "number", "0.8", {}}, 1,
        {{"Video", "SyncInWindowedMode", "bool", "false", {}, "", "", "Vertical sync in a window"},
         {"Video", "SyncInFullscreenMode", "bool", "true", {}, "", "", "Vertical sync in fullscreen"}},
        {{"Audio", "Mute", "bool", "false", {}, "", "", "Mute"}},
        {{{"Audio", "InterpolationMode", "enum", "Linear", {"Linear", "Nearest"},
           "", "", "Sample interpolation"}, {"Linear", "Nearest neighbor"}}}};
    for (int port = 1; port <= 2; ++port) {
      const auto number = std::to_string(port);
      profile.ports.push_back({
          {"Input.Port" + number, "PeripheralType", "enum", port == 1 ? "ControlPad" : "None",
           {"None", "ControlPad", "AnalogPad", "ArcadeRacer", "MissionStick", "VirtuaGun", "ShuttleMouse"},
           "", "", "Port " + number},
          {"Disconnected", "Control Pad", "3D Control Pad", "Arcade Racer",
           "Mission Stick", "Virtua Gun", "Shuttle Mouse"}});
    }
    return profile;
  }();
  static const CommonProfile dreamcast = [] {
    CommonProfile profile{
        {"window", "fullscreen", "bool", "no", {}},
        {"config", "aica.Volume", "integer", "100", {}}, 100,
        {{"config", "rend.vsync", "bool", "yes", {}, "", "", "Vertical sync"}},
        {{"config", "aica.DSPEnabled", "bool", "no", {}, "", "", "Real-time DSP processing"},
         {"audio", "VmuSound", "bool", "no", {}, "", "", "VMU sounds"}}};
    for (int port = 1; port <= 4; ++port) {
      const auto number = std::to_string(port);
      profile.ports.push_back({
          {"input", "device" + number, "enum", port == 1 ? "0" : "10",
           {"10", "0", "18", "4", "5", "6", "7", "8", "12", "13", "15"},
           "", "", std::string("Port ") + char('A' + port - 1)},
          {"Disconnected", "Dreamcast Controller", "Dreamcast Controller XL", "Arcade Stick",
           "Keyboard", "Mouse", "Light Gun", "Twin Stick", "Maracas", "Fishing Controller",
           "Racing Controller"}});
    }
    return profile;
  }();
  static const CommonProfile n64 = [] {
    CommonProfile profile{
        {"Video-Reality", "Fullscreen", "bool", "false", {}},
        {"Audio-Reality", "Volume", "integer", "80", {}}, 100,
        {{"Video-Reality", "VSync", "bool", "true", {}, "", "", "Vertical sync"},
         {"Video-Reality", "VIFilters", "bool", "true", {}, "", "", "Console video filters (anti-aliasing)"},
         {"Video-Reality", "CropOverscan", "bool", "false", {}, "", "", "Crop the overscan border"}},
        {{"Audio-Reality", "Mute", "bool", "false", {}, "", "", "Start muted"}}};
    profile.videoChoices.push_back({
        {"Video-Reality", "Upscale", "enum", "1", {"1", "2", "4", "8"}, "", "", "Internal resolution"},
        {"Native (320x240)", "2x", "4x", "8x"}});
    for (int port = 1; port <= 4; ++port) {
      const auto number = std::to_string(port);
      profile.ports.push_back({
          {"Input-Reality", "Port" + number, "enum", "auto",
           {"auto", "controller-pak", "rumble-pak", "no-pak", "disconnected"}, "", "", "Port " + number},
          {"Controller (pak chosen per game)", "Controller with Controller Pak",
           "Controller with Rumble Pak", "Controller without a pak", "Disconnected"}});
    }
    return profile;
  }();
  static const CommonProfile ps1 = [] {
    CommonProfile profile{
        {"Video-Scarab", "Fullscreen", "bool", "false", {}},
        {"Audio-Scarab", "Volume", "integer", "80", {}}, 100,
        {{"Video-Scarab", "VSync", "bool", "true", {}, "", "", "Vertical sync"},
         {"Video-Scarab", "Smooth", "bool", "true", {}, "", "", "Smooth scaling"}},
        {{"Audio-Scarab", "Mute", "bool", "false", {}, "", "", "Start muted"}}};
    profile.videoChoices.push_back({
        {"Core-Scarab", "scarab_internal_resolution", "enum", "1x(native)",
         {"1x(native)", "2x", "4x", "8x"}, "", "", "Internal resolution"},
        {"Native (320x240)", "2x", "4x", "8x"}});
    for (int port = 1; port <= 2; ++port) {
      const auto number = std::to_string(port);
      profile.ports.push_back({
          {"Input-Scarab", "Port" + number, "enum", "dualshock",
           {"dualshock", "pad", "analog", "joystick", "none"}, "", "", "Port " + number},
          {"DualShock", "PlayStation Controller (digital)", "Analog Controller (dual analog)",
           "Analog Joystick", "Disconnected"}});
    }
    return profile;
  }();
  return id == "xbox" ? xbox : id == "saturn" ? saturn : id == "n64" ? n64 : id == "ps1" ? ps1 : dreamcast;
}

// Reality (Nintendo 64) and Scarab (PlayStation) keep their settings in a
// Mupen64Plus-style INI and each port's buttons, as SDL controller names, in
// [Input-<emulator>-PortN].
bool sdlNamedBindings(const std::string &id) { return id == "n64" || id == "ps1"; }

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
  bool xbox = false, tomlFormat = false, loaded = false, raw = false, dirty = false;
  // Reality's reality.cfg and Scarab's scarab.cfg: INI with true/false and quoted strings.
  bool mupen = false;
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
  // Text for a boolean in this file's format.
  const char *boolText(bool on) const {
    return tomlFormat || mupen ? (on ? "true" : "false") : (on ? "yes" : "no");
  }
  void select(int i) {
    selected = i;
    value = fields.empty() ? "" : current(fields[i]);
    dirty = false;
  }
  void configure(const Console &c) {
    xbox = c.id == "xbox";
    const bool saturn = c.id == "saturn";
    const bool ps1 = c.id == "ps1";
    mupen = c.id == "n64" || ps1;
    tomlFormat = xbox || saturn;
    file = paths::consoleRoot(c.id) / "data" /
           (xbox ? "coppermine.toml" : saturn ? "Titan.toml" : ps1 ? "scarab.cfg"
            : mupen ? "reality.cfg" : "emu.cfg");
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
      auto it = c.initialFiles.find(paths::toUtf8(file.filename()));
      if (it != c.initialFiles.end())
        draft = it->second;
    }
  }
  void load(const Console &c) {
    configure(c);
    const bool ps1 = c.id == "ps1";
    const bool saturn = c.id == "saturn";
    loaded = false;
    error.clear();
    try {
      readProfile(c);
      fields.clear();
      if (!saturn) {
        std::string schema;
        if (!paths::readFile(paths::exeDir() / "assets" / (c.id + "-settings.json"), schema))
          throw std::runtime_error("The settings catalog is missing.");
        for (const auto &j : Json::parse(schema))
          fields.push_back({j.at("section"), j.at("key"), j.at("kind"),
                            jsonText(j.at("default")), j.at("choices"),
                            j.value("page",""), j.value("group",""), j.value("title",""), j.value("hint","")});
      }
      const auto &profile = commonProfile(c.id);
      auto addField = [&](const Field &field) {
        if (std::none_of(fields.begin(), fields.end(), [&](const Field &f) {
              return f.name() == field.name();
            }))
          fields.push_back(field);
      };
      addField(profile.fullscreen);
      addField(profile.volume);
      for (const auto &field : profile.video)
        addField(field);
      for (const auto &field : profile.audio)
        addField(field);
      for (const auto &choice : profile.audioChoices)
        addField(choice.field);
      for (const auto &choice : profile.videoChoices)
        addField(choice.field);
      for (const auto &choice : profile.ports)
        addField(choice.field);
      if (tomlFormat) {
        try {
          table = toml::parse(draft);
        } catch (const toml::parse_error &e) {
          raw = true;
          error = e.what();
          table.clear();
        }
      } else {
        ini = iniEntries(draft, mupen);
        for (const auto &item : ini) {
          const auto &key = item.first;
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
              return f.key == (xbox ? "mem_limit" : ps1 ? "scarab_internal_resolution"
                               : mupen ? "Upscale" : "pvr.rend");
            });
        selected = first == fields.end() ? 0 : int(first - fields.begin());
      }
      select(std::min(selected, int(fields.size()) - 1));
    } catch (const std::exception &e) {
      error = e.what();
    }
  }
  std::string change(const Field &f) {
    settings_config::validateValue(f.kind, f.choices, value);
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
            edits.ini = iniEntries(edits.draft, mupen);
        }
        result = std::move(edits.draft);
      } else {
        result = raw ? draft : change(fields.at(selected));
      }
      if (tomlFormat)
        (void)toml::parse(result);
      else if (raw) {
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
        for (const auto &field : fields)
          if (field.section == "Video-Reality" && field.key == "DownscaleSteps")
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
struct RemapAction {
  const char *label;
  const char *key;
  int defaultButton = -1;
};

const std::vector<RemapAction> &remapActions(const std::string &id) {
  static const std::vector<RemapAction> xbox{
      {"A", "a", 0}, {"B", "b", 1}, {"X", "x", 2}, {"Y", "y", 3},
      {"Start", "start", 6}, {"Left stick click", "lstick_btn", 7},
      {"Right stick click", "rstick_btn", 8}, {"White", "lshoulder", 9},
      {"Black", "rshoulder", 10}, {"Up", "dpad_up", 11},
      {"Down", "dpad_down", 12}, {"Left", "dpad_left", 13}, {"Right", "dpad_right", 14}};
  static const std::vector<RemapAction> saturn{
      {"A", "A"}, {"B", "B"}, {"C", "C"}, {"X", "X"},
      {"Y", "Y"}, {"Z", "Z"}, {"L", "L"}, {"R", "R"}, {"Start", "Start"},
      {"Up", "Up"}, {"Down", "Down"}, {"Left", "Left"}, {"Right", "Right"}};
  static const std::vector<RemapAction> dreamcast{
      {"A", "btn_a"}, {"B", "btn_b"}, {"C", "btn_c"}, {"X", "btn_x"},
      {"Y", "btn_y"}, {"Z", "btn_z"}, {"Start", "btn_start"},
      {"Up", "btn_dpad1_up"}, {"Down", "btn_dpad1_down"},
      {"Left", "btn_dpad1_left"}, {"Right", "btn_dpad1_right"}};
  // Reality: keys in [Input-Reality-PortN]; defaults as Reality registers them.
  static const std::vector<RemapAction> n64{
      {"A", "A", 0}, {"B", "B", 2}, {"Z", "Z", 15}, {"Start", "Start", 6},
      {"L", "L", 9}, {"R", "R", 10}, {"D-pad Up", "DUp", 11}, {"D-pad Down", "DDown", 12},
      {"D-pad Left", "DLeft", 13}, {"D-pad Right", "DRight", 14},
      {"C-Up", "CUp", 3}, {"C-Down", "CDown"}, {"C-Left", "CLeft"}, {"C-Right", "CRight"}};
  // Scarab: keys in [Input-Scarab-PortN]; defaults as Scarab registers them
  // (15 and 16 are the triggers).
  static const std::vector<RemapAction> ps1{
      {"Cross", "Cross", 0}, {"Circle", "Circle", 1}, {"Square", "Square", 2},
      {"Triangle", "Triangle", 3}, {"L1", "L1", 9}, {"R1", "R1", 10}, {"L2", "L2", 15},
      {"R2", "R2", 16}, {"L3", "L3", 7}, {"R3", "R3", 8}, {"Select", "Select", 4},
      {"Start", "Start", 6}, {"D-pad Up", "DUp", 11}, {"D-pad Down", "DDown", 12},
      {"D-pad Left", "DLeft", 13}, {"D-pad Right", "DRight", 14}};
  return id == "xbox" ? xbox : id == "saturn" ? saturn : id == "n64" ? n64 : id == "ps1" ? ps1 : dreamcast;
}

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
  Entries hollyEntries;

  ButtonMapping(const Console &c, Editor &e, SDL_GameController *controller, int player)
      : console(c), editor(e), pad(controller), port(player) {
    auto *joystick = SDL_GameControllerGetJoystick(pad);
    if (console.id == "xbox") {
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
    } else if (console.id == "saturn") {
      const std::string root = "Input.Port" + std::to_string(port + 1);
      const auto peripheral = editor.table.at_path(root + ".PeripheralType").value_or(std::string{});
      if (peripheral != "ControlPad" && peripheral != "AnalogPad")
        throw std::runtime_error("Select a Control Pad or 3D Control Pad and save it first.");
      titanTable = root + "." + peripheral + ".Binds";
      if (!editor.table.at_path(titanTable).is_table())
        throw std::runtime_error("Start Titan once to create its default controller bindings.");
    } else if (sdlNamedBindings(console.id)) {
      // Reality and Scarab keep each port's buttons in their INI, read through the editor.
      (void)joystick;
    } else {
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
    }
  }

  const Entry *hollyEntry(const char *action) const {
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
    return {(console.id == "ps1" ? "Input-Scarab-Port" : "Input-Reality-Port") + std::to_string(port + 1),
            action.key, "string",
            action.defaultButton >= 0 ? realityName(action.defaultButton) : "none", {}};
  }

  int current(const RemapAction &action) const {
    if (sdlNamedBindings(console.id)) {
      const auto field = realityField(action);
      auto it = editor.pending.find(field.name());
      return realityBinding(it == editor.pending.end() ? editor.current(field) : it->second);
    }
    if (xboxMap)
      return (*xboxMap)[action.key].value_or(action.defaultButton);
    if (console.id == "saturn") {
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
    const int previous = current(action);
    if (previous == button)
      return;
    const RemapAction *swap = nullptr;
    for (const auto &other : remapActions(console.id)) {
      if (&other == &action || current(other) != button)
        continue;
      // Back is a game button on the PlayStation (Select); elsewhere it is a hotkey.
      if (swap || previous < 0 || (previous >= buttonCount && !sdlNamedBindings(console.id)) ||
          (previous == SDL_CONTROLLER_BUTTON_BACK && console.id != "ps1") ||
          previous == SDL_CONTROLLER_BUTTON_GUIDE)
        throw std::runtime_error("That button is already in use. Choose an unused button.");
      swap = &other;
    }
    if (sdlNamedBindings(console.id)) {
      Editor updated(editor);
      auto assign = [&](const RemapAction &item, int binding) {
        updated.value = realityName(binding);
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
    } else if (console.id == "saturn") {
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
    if (console.id == "saturn" || console.id == "xbox" || console.id == "n64" || console.id == "ps1") {
      const int ports = console.id == "saturn" || console.id == "ps1" ? 2 : 4;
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
    const auto &actions = remapActions(console.id);
    ImGui::SetNextItemWidth(desk::px(280));
    if (ImGui::BeginCombo("Game button", actions[capture.action].label)) {
      for (int i = 0; i < int(actions.size()); ++i)
        if (ImGui::Selectable(actions[i].label, capture.action == i)) {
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
      if (console.id == "n64")
        ImGui::TextDisabled("The right stick always works as the C buttons. Back is Reality's hotkey button.");
      if (console.id == "ps1")
        ImGui::TextDisabled("The sticks are the DualShock's sticks. The Guide button opens Scarab's game menu.");
      if (console.id == "dreamcast")
        ImGui::TextDisabled("Per-game Holly mappings take precedence.");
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
        const int bindings = sdlNamedBindings(console.id) ? buttonCount + 2 : buttonCount;
        int down = -1;
        for (int i = 0; i < bindings; ++i)
          if (pressed(i)) {
            down = i;
            break;
          }
        if (capture.pressed == waitingForNeutral) {
          if (down < 0)
            capture.pressed = -1;
        } else if (capture.pressed < 0 && down >= 0) {
          if ((down != SDL_CONTROLLER_BUTTON_BACK || console.id == "ps1") &&
              down != SDL_CONTROLLER_BUTTON_GUIDE)
            capture.pressed = down;
        } else if (capture.pressed >= 0 && !pressed(capture.pressed)) {
          capture.captured = capture.pressed;
          capture.armed = false;
        }
        ImGui::TextUnformatted(sdlNamedBindings(console.id) ? "Press and release a controller button or trigger."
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
  const auto &profile = commonProfile(c.id);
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
  auto checkbox = [&](const Field &field, const char *label) {
    const auto current = value(field);
    bool enabled = current == "true" || current == "yes" || current == "on" || current == "1";
    if (ImGui::Checkbox(label, &enabled))
      edit(field, editor.boolText(enabled));
  };
  auto combo = [&](const CommonChoice &choice) {
    const auto &field = choice.field;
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
  checkbox(profile.fullscreen, "Start in fullscreen");
  for (const auto &field : profile.video)
    checkbox(field, field.title.c_str());
  for (const auto &choice : profile.videoChoices)
    combo(choice);

  ImGui::SeparatorText("Audio");
  const auto volumeText = value(profile.volume);
  double volume = 0;
  std::istringstream volumeInput(volumeText);
  volumeInput.imbue(std::locale::classic());
  if (!(volumeInput >> volume) || !std::isfinite(volume))
    volume = 0;
  int percent = int(std::lround(std::clamp(volume * 100 / profile.volumeScale, 0.0, 100.0)));
  ImGui::SetNextItemWidth(std::min(ImGui::GetContentRegionAvail().x * .58f, desk::px(330)));
  if (ImGui::SliderInt(c.id == "xbox" ? "Volume limit" : "Volume", &percent, 0, 100, "%d%%")) {
    if (profile.volumeScale == 100)
      edit(profile.volume, std::to_string(percent));
    else {
      std::ostringstream out;
      out.imbue(std::locale::classic());
      out << std::fixed << std::setprecision(2) << percent / 100.0;
      edit(profile.volume, out.str());
    }
  }

  for (const auto &field : profile.audio)
    checkbox(field, field.title.c_str());
  for (const auto &choice : profile.audioChoices)
    combo(choice);

  ImGui::SeparatorText(c.id == "xbox" ? "Controller models" : "Controller ports");
  for (const auto &port : profile.ports)
    combo(port);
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

static void xboxAbout(const Console& console, const Editor& editor) {
  static std::string version, system, session;
  static int frame = -2;
  if (frame != ImGui::GetFrameCount()-1) {
    auto state = loadState(console);
    version = state.current ? state.current->tag : "Not installed";
    system.clear(); session.clear();
    auto logs = paths::consoleRoot(console.id) / "logs";
    std::ifstream in(logs / "coppermine.log");
    std::string line;
    for(int n=0;n<35 && std::getline(in,line);++n)
      for(auto prefix:{"CPU:","OS_Version:","GL_RENDERER:","GL_VERSION:"})
        if(line.rfind(prefix,0)==0) system+=line+"\n";
    std::string contents;
    if(paths::readFile(logs/"last-session.json", contents)){
      auto j=Json::parse(contents,nullptr,false);
      if(j.is_object() && j.contains("commit") && j["commit"].is_string())
        session=j["commit"].get<std::string>();
    }
  }
  frame = ImGui::GetFrameCount();
  ImGui::SeparatorText("Build information");
  ImGui::Text("Coppermine %s",version.c_str());
  if(!session.empty()) ImGui::TextWrapped("Last run commit: %s",session.c_str());
  ImGui::SeparatorText("System information");
  ImGui::TextWrapped("%s",system.empty()?"System information appears after the first run.":system.c_str());
  ImGui::SeparatorText("Configuration");
  ImGui::TextWrapped("%s",paths::toUtf8(editor.file).c_str());
  if(ImGui::Button("Open logs")) paths::openFolder(paths::consoleRoot(console.id)/"logs");
  ImGui::SameLine();
  if(ImGui::Button("Project on GitHub")) SDL_OpenURL("https://github.com/Rabiehw1/Original-Xbox");
}

static bool xboxRow(const Field& f,std::string& value) {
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
    bool enabled=value=="true";
    changed=ImGui::Checkbox("##enabled",&enabled);
    if(changed)value=enabled?"true":"false";
  } else if(!f.choices.empty()) {
    if(ImGui::BeginCombo("##choice",f.choiceLabel(value).c_str())){
      for(const auto& option:f.choices)
        if(ImGui::Selectable(f.choiceLabel(option).c_str(),option==value)){value=option;changed=true;}
      ImGui::EndCombo();
    }
  } else if(f.key=="volume_limit") {
    int percent=int(std::clamp(std::strtod(value.c_str(),nullptr),0.,1.)*100+.5);
    if(ImGui::SliderInt("##volume",&percent,0,100,"%d%%")){
      value=std::to_string(percent/100.);changed=true;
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

static void xboxPages(const Console& console, Editor& e, App* app, size_t index) {
  static const char* pages[]={"General","Input","Display","Audio","Network","Snapshots","System","About"};
  static int page=0;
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
  if(!e.notice.empty()) ImGui::TextWrapped("%s",e.notice.c_str());
  float height=std::clamp(ImGui::GetContentRegionAvail().y-desk::px(90),desk::px(220),desk::px(620));
  ImGui::BeginChild("Xbox categories",ImVec2(desk::px(116),height),ImGuiChildFlags_Borders);
  for(int i=0;i<8;++i)
    if(ImGui::Selectable(pages[i],page==i,0,ImVec2(0,desk::px(26))))page=i;
  ImGui::EndChild();ImGui::SameLine();
  ImGui::PushID(pages[page]);
  ImGui::BeginChild("Xbox controls",ImVec2(0,height),ImGuiChildFlags_Borders);
  if(page==7)xboxAbout(console,e);
  else {
    e.filter.Draw("Filter this page");
    auto visible = [&](const Field& f) {
      return f.page == pages[page] && e.filter.PassFilter((f.title + " " + f.name() + " " + f.group).c_str());
    };
    std::vector<std::string> groups;
    if(page==0)groups={"Updates","Log upload","Performance","Miscellaneous","Startup","Advanced"};
    if(page==3)groups={"Volume","Quality"};
    for(const auto& f:e.fields)
      if(f.page==pages[page] && std::find(groups.begin(),groups.end(),f.group)==groups.end())groups.push_back(f.group);
    for(const auto& group:groups) {
      if (std::none_of(e.fields.begin(),e.fields.end(),[&](const Field& f){return visible(f) && f.group==group;})) continue;
      ImGui::SeparatorText(group.c_str());
      if(ImGui::BeginTable(group.c_str(),2,ImGuiTableFlags_SizingStretchProp)){
        ImGui::TableSetupColumn("Setting",ImGuiTableColumnFlags_WidthStretch,.56f);
        ImGui::TableSetupColumn("Value",ImGuiTableColumnFlags_WidthStretch,.44f);
        for(const auto& f:e.fields) {
          if(!visible(f) || f.group!=group)continue;
          auto it=e.pending.find(f.name());
          auto current=e.current(f);
          auto value=it==e.pending.end()?current:it->second;
          if(xboxRow(f,value)){
            if(value==current)e.pending.erase(f.name());else e.pending[f.name()]=value;
            e.dirty=!e.pending.empty();e.notice.clear();
          }
        }
        ImGui::EndTable();
      }
    }
    if(app && (page==1 || page==5)) {
      ImGui::BeginDisabled(e.dirty || !desk::canPlay(*app,app->consoles()[index]));
      if(ImGui::Button(page==1?"Launch Coppermine for controller mapping":"Launch Coppermine for live snapshots"))app->play(index,nullptr,true);
      ImGui::EndDisabled();
    }
  }
  ImGui::EndChild();ImGui::PopID();
}

} // namespace

bool emulatorStartsFullscreen(const Console &c) {
  if (c.id == "gamecube" || c.id == "wii") {
    std::string contents;
    if (!paths::readFile(paths::consoleRoot(c.id) / "data" / "Config" / "Gekko.ini", contents))
      return true; // Both console definitions initialize Fullscreen = True.
    const auto entries = iniEntries(contents);
    auto it = entries.find(settings_config::iniKey("Display", "Fullscreen", false));
    if (it == entries.end()) return false;
    auto value = it->second.value;
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return char(std::tolower(ch)); });
    return value == "true" || value == "1";
  }
  // Read the saved setting, without loading the UI catalog or applying draft edits.
  Editor profile;
  profile.configure(c);
  try {
    profile.readProfile(c);
    if (profile.tomlFormat)
      profile.table = toml::parse(profile.draft);
    else
      profile.ini = iniEntries(profile.draft, profile.mupen);
    const auto value = profile.current(commonProfile(c.id).fullscreen);
    return value == "true" || value == "yes" || value == "on" || value == "1";
  } catch (const std::exception &) {
    return false;
  }
}

void emulatorSettings(const Console &c, App* app, size_t index) {
  if (c.id != "xbox" && c.id != "dreamcast" && c.id != "saturn" && c.id != "n64" && c.id != "ps1")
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
    commonSettings(c, e);
    if (!ImGui::CollapsingHeader("Advanced configuration"))
      return;
  }
  if (e.loaded && e.xbox && !e.raw) {
    xboxPages(c,e,app,index);
    return;
  }
  if (e.loaded) {
    if (!e.raw && !e.fields.empty()) {
      e.filter.Draw("Filter settings");
      const auto &f = e.fields[e.selected];
      ImGui::BeginDisabled(e.dirty);
      if (ImGui::BeginCombo("Setting", f.label().c_str())) {
        for (int i = 0; i < int(e.fields.size()); ++i) {
          auto label = e.fields[i].label();
          if (e.filter.PassFilter(label.c_str()) &&
              ImGui::Selectable(label.c_str(), i == e.selected))
            e.select(i);
        }
        ImGui::EndCombo();
      }
      ImGui::EndDisabled();
      if (f.kind == "bool") {
        bool enabled = e.value == "true" || e.value == "yes" ||
                       e.value == "1" || e.value == "on";
        if (ImGui::Checkbox("Enabled", &enabled)) {
          e.value = e.boolText(enabled);
          e.dirty = true;
        }
      } else if (!f.choices.empty()) {
        if (ImGui::BeginCombo("Value", f.choiceLabel(e.value).c_str())) {
          for (const auto &opt : f.choices)
            if (ImGui::Selectable(f.choiceLabel(opt).c_str(), e.value == opt)) {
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
