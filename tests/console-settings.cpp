// SPDX-License-Identifier: GPL-2.0-or-later
// Reads every shipped console description's "settings" block and checks it
// describes the files, fields and bindings each emulator really uses.
#include "../src/console-settings.h"
#include "../src/settings-config.h"
#include <algorithm>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <set>

namespace fs = std::filesystem;
using nlohmann::json;

static int failures = 0;

static void check(bool ok, const std::string &what) {
  if (!ok) {
    std::cerr << "FAIL: " << what << "\n";
    ++failures;
  }
}

static ConsoleSettings load(const fs::path &dir, const std::string &id) {
  std::ifstream in(dir / (id + ".json"));
  std::stringstream text;
  text << in.rdbuf();
  return parseConsoleSettings(json::parse(text.str()).at("settings"));
}

static bool throws(const std::string &block) {
  try {
    parseConsoleSettings(json::parse(block));
  } catch (const std::exception &) {
    return true;
  }
  return false;
}

static void checkWyvern(const fs::path &catalog) {
  using namespace settings_config;
  std::ifstream input(catalog);
  const auto rows = json::parse(input);
  int fixes = 0, rounding = 0;
  for (const auto &row : rows) {
    const auto id = row.at("section").get<std::string>() + "." + row.at("key").get<std::string>();
    if (row.at("section") == "EmuCore/Gamefixes") {
      ++fixes;
      check(row.value("scope", "") == "game", "per-game fix " + id);
    }
    if (id == "EmuCore/CPU.FPU.Roundmode" || id == "EmuCore/CPU.VU0.Roundmode" || id == "EmuCore/CPU.VU1.Roundmode") {
      ++rounding;
      check(row.at("default") == "3", "ChopZero default " + id);
    }
    check(id != "InputSources.SDLIOKitDriver" && id != "InputSources.SDLMFIDriver", "Windows input " + id);
    if (id == "EmuCore/GS.Renderer")
      check(std::find(row.at("choices").begin(), row.at("choices").end(), "17") == row.at("choices").end(),
            "Windows renderer choices");
  }
  check(fixes == 18 && rounding == 3, "Wyvern scope and rounding coverage");

  const std::string bare = "[Pad2]\r\nType = DualShock2\r\n";
  const auto initialized = initializeWyvernPad2(bare);
  const auto pad = wyvernPadEntries(initialized, 1);
  check(pad.size() == 26 && pad.at({"Pad2", "Cross"}).value == "SDL-1/FaceSouth" &&
            pad.at({"Pad2", "RLeft"}).value == "SDL-1/-RightX" &&
            pad.at({"Pad2", "L2"}).value == "SDL-1/+LeftTrigger", "second pad defaults");
  check(initializeWyvernPad2(initialized) == initialized, "idempotent second pad setup");
  for (const auto &custom : {bare + "Cross = \r\n", bare + "Cross = SDL-3/FaceWest\r\n"})
    check(initializeWyvernPad2(custom) == custom, "respect second pad customizations");

  for (bool keyboardFirst : {false, true}) {
    const std::string header = "[Pad1]\r\n; user bindings\r\n";
    const std::string other = "Cross = Keyboard/K\r\nCross = SDL-1/FaceEast\r\nCross = SDL-0/Back & SDL-0/Start\r\n";
    const auto profile = [&](const std::string &button) {
      const auto target = "Cross = SDL-0/" + button + "\r\n";
      return header + (keyboardFirst ? other + target : target + other);
    };
    const auto before = profile("FaceSouth");
    const auto entries = wyvernPadEntries(before, 0);
    check(entries.size() == 1 && entries.at({"Pad1", "Cross"}).value == "SDL-0/FaceSouth", "match exact device");
    check(setIniValue(before, entries, "Pad1", "Cross", "SDL-0/FaceEast", false) == profile("FaceEast"),
          "preserve keyboard, other controller, chord, comments and line endings");
    bool rejected = false;
    try {
      wyvernPadEntries(before + "Cross = SDL-0/FaceWest\r\n", 0);
    } catch (const std::runtime_error &) {
      rejected = true;
    }
    check(rejected, "do not overwrite ambiguous bindings");
  }
}

static void checkKraken(const fs::path &assets, const ConsoleSettings &settings) {
  using namespace settings_config;
  std::ifstream input(assets / settings.catalog);
  const auto rows = json::parse(input);
  std::set<IniKey> seen;
  std::set<std::string> pages;
  int bounded = 0;
  check(rows.size() == 264, "Kraken profile setting count");
  std::string profile;
  Entries entries;
  for (const auto &row : rows) {
    const auto section = row.at("section").get<std::string>();
    const auto key = row.at("key").get<std::string>();
    const auto kind = row.at("kind").get<std::string>();
    const auto id = section + "." + key;
    const auto &initial = row.at("default");
    const auto value = initial.is_string() ? initial.get<std::string>() : initial.dump();
    check(seen.emplace(section, key).second, "unique PS3 setting " + id);
    pages.insert(row.at("page").get<std::string>());
    check(key != "Pause Emulation During Home Menu", "Kraken menu always pauses");
    std::optional<NumericRange> range;
    if (kind == "integer" || kind == "number") {
      range = NumericRange{row.at("min").get<double>(), row.at("max").get<double>()};
      ++bounded;
    }
    validateValue(kind, row.at("choices").get<std::vector<std::string>>(), value, range);
    if (id == "System.System Name")
      check(value.empty(), "generated profile name");
    if (id == "Savestate.Maximum SaveState Files")
      check(range && range->lower == 1 && range->upper == 64, "Kraken state count");
    if (id == "Audio.Master Volume")
      check(range && range->lower == 0 && range->upper == 200, "Kraken volume range");
    profile = setYamlValue(std::move(profile), entries, section, key, yamlLiteral(kind, value));
    entries = yamlEntries(profile);
    check(yamlValue(entries.at({section, key}).value) == value, "Kraken YAML round trip " + id);
  }
  check(entries.size() == rows.size() && bounded == 54, "Kraken profile and range coverage");
  check(pages == std::set<std::string>(settings.pages.begin(), settings.pages.end()), "all Kraken pages visible");
  for (const auto &setting : settings.video)
    check(seen.count({setting.section, setting.key}) == 1, "Kraken common video field " + setting.key);
  for (const auto &id : {IniKey{"System", "System Name"}, IniKey{"Savestate", "Maximum SaveState Files"},
                         IniKey{settings.volume.section, settings.volume.key}, IniKey{settings.fullscreen.section, settings.fullscreen.key}})
    check(seen.count(id) == 1, "required Kraken field " + id.second);
}

// Espresso's catalogue is written into a fresh settings.xml, one setting at a time, and read back.
static void checkEspresso(const fs::path &assets, const ConsoleSettings &settings, const std::string &initial) {
  using namespace settings_config;
  std::ifstream input(assets / settings.catalog);
  const auto rows = json::parse(input);
  std::set<IniKey> seen;
  std::set<std::string> pages;
  check(rows.size() >= 60, "Espresso setting count");
  std::string profile = initial;
  Entries entries = xmlEntries(profile);
  for (const auto &row : rows) {
    const auto section = row.at("section").get<std::string>();
    const auto key = row.at("key").get<std::string>();
    const auto kind = row.at("kind").get<std::string>();
    const auto id = section + "." + key;
    const auto &def = row.at("default");
    const auto value = def.is_string() ? def.get<std::string>() : def.dump();
    check(seen.emplace(section, key).second, "unique Wii U setting " + id);
    check(section == "content" || section.rfind("content/", 0) == 0, "settings.xml path " + id);
    pages.insert(row.at("page").get<std::string>());
    std::optional<NumericRange> range;
    if (row.contains("min") && row.contains("max"))
      range = NumericRange{row.at("min").get<double>(), row.at("max").get<double>()};
    validateValue(kind, row.at("choices").get<std::vector<std::string>>(), value, range);
    profile = setXmlValue(std::move(profile), entries, section, key, xmlLiteral(kind, value));
    entries = xmlEntries(profile);
    const auto stored = xmlValue(entries.at({section, key}).value);
    check(kind == "bool" ? stored == (value == "true" ? "true" : "false") : stored == value, "Espresso XML round trip " + id);
  }
  check(xmlValue(entries.at({"content", "fullscreen"}).value) == "false", "catalogue default replaces the first-run value");
  check(pages == std::set<std::string>(settings.pages.begin(), settings.pages.end()), "all Espresso pages visible");
  for (const auto &setting : settings.video)
    check(seen.count({setting.section, setting.key}) == 1, "Espresso common video field " + setting.key);
  for (const auto &id : {IniKey{settings.volume.section, settings.volume.key}, IniKey{settings.fullscreen.section, settings.fullscreen.key}})
    check(seen.count(id) == 1, "required Espresso field " + id.second);
}

int main(int argc, char **argv) {
  const fs::path root = argc > 1 ? argv[1] : ".";
  const auto consoles = root / "consoles";
  const auto assets = root / "assets";

  for (const auto &id : {"xbox", "dreamcast", "saturn", "n64", "ps1", "gamecube", "wii", "xbox360", "ps2", "ps3", "wiiu"}) {
    try {
      const auto s = load(consoles, id);
      check(s.present && !s.file.empty(), std::string(id) + ": settings file");
      if (!s.catalog.empty())
        check(fs::is_regular_file(assets / s.catalog), std::string(id) + ": catalogue " + s.catalog + " exists");
      for (const auto *group : {&s.video, &s.audio, &s.ports})
        for (const auto &f : *group)
          check(f.choices.size() == f.labels.size(), std::string(id) + ": " + f.key + " labels");
      if (s.bindings == BindingStorage::SdlNames || s.bindings == BindingStorage::Wyvern)
        check(s.bindingSection.find("{n}") != std::string::npos, std::string(id) + ": binding section per port");
    } catch (const std::exception &e) {
      check(false, std::string(id) + ": " + e.what());
    }
  }

  const auto xbox = load(consoles, "xbox");
  check(xbox.format == SettingsFormat::Toml && xbox.file == "coppermine.toml", "xbox file");
  check(xbox.pages.size() == 7 && xbox.aboutLog == "coppermine.log", "xbox pages");
  check(xbox.ports.size() == 4 && xbox.ports[3].key == "port4_driver" && xbox.ports[0].title == "Port 1", "xbox ports");
  check(xbox.bindings == BindingStorage::Coppermine && xbox.actions.size() == 13, "xbox remap");
  check(xbox.actions[7].label == "White" && xbox.actions[7].defaultControl == "leftshoulder", "xbox White");

  const auto dreamcast = load(consoles, "dreamcast");
  check(dreamcast.format == SettingsFormat::Ini && dreamcast.trueText == "yes", "dreamcast switches");
  check(dreamcast.ports.size() == 4 && dreamcast.ports[1].title == "Port B" && dreamcast.ports[1].key == "device2",
        "dreamcast ports");
  check(dreamcast.ports[0].initial == "0" && dreamcast.ports[3].initial == "10", "dreamcast port defaults");
  check(dreamcast.choiceLabels.at("config.pvr.rend").at("4") == "Vulkan", "dreamcast renderer names");
  check(dreamcast.bindings == BindingStorage::Holly && dreamcast.bindingPorts == 1, "dreamcast remap");

  const auto saturn = load(consoles, "saturn");
  check(saturn.catalog.empty() && saturn.volumeScale == 1 && saturn.volume.initial == "0.8", "saturn volume");
  check(saturn.ports[0].section == "Input.Port1" && saturn.ports[0].initial == "ControlPad" &&
            saturn.ports[1].initial == "None", "saturn ports");
  check(saturn.bindings == BindingStorage::Titan && saturn.bindingPorts == 2, "saturn remap");

  const auto n64 = load(consoles, "n64");
  check(n64.format == SettingsFormat::MupenIni && n64.trueText == "true" && n64.inArcadia, "n64 file");
  check(n64.video.back().key == "Upscale" && n64.video.back().labels[0] == "Native (320x240)", "n64 upscale");
  check(n64.checkRawChoices.size() == 1, "n64 file checks");
  check(n64.actions[1].defaultControl == "x" && !n64.backIsGameButton, "n64 B button and Back");

  const auto ps1 = load(consoles, "ps1");
  check(ps1.backIsGameButton && ps1.bindingPorts == 2 && ps1.actions.size() == 16, "ps1 remap");
  check(ps1.actions[10].label == "Select" && ps1.actions[10].defaultControl == "back", "ps1 Select");

  for (const auto &id : {"gamecube", "wii"}) {
    const auto gekko = load(consoles, id);
    check(gekko.file == "Config/Gekko.ini" && gekko.trueText == "True", std::string(id) + " file");
    check(gekko.fullscreen.section == "Display" && gekko.volume.section == "DSP", std::string(id) + " fields");
    check(gekko.bindings == BindingStorage::None && !gekko.inArcadia, std::string(id) + " remap");
    check(gekko.ports.size() == 4 && gekko.ports[0].key == "SIDevice0" && gekko.ports[3].key == "SIDevice3" &&
              gekko.ports[0].initial == "6" && gekko.ports[1].initial == "0" && gekko.ports[2].title == "Port 3",
          std::string(id) + " GameCube ports");
  }

  const auto xbox360 = load(consoles, "xbox360");
  check(xbox360.format == SettingsFormat::Toml && xbox360.file == "waternoose.config.toml" && xbox360.inArcadia,
        "xbox360 file");
  check(xbox360.fullscreen.section == "Display" && xbox360.volume.section == "APU" && xbox360.volumeScale == 100,
        "xbox360 fields");
  check(xbox360.catalog == "xbox360-settings.json" && xbox360.ports.empty() &&
            xbox360.bindings == BindingStorage::None,
        "xbox360 catalogue, no ports or remapping");

  const auto ps2 = load(consoles, "ps2");
  checkWyvern(assets / ps2.catalog);
  check(ps2.format == SettingsFormat::Ini && ps2.file == "inis/Wyvern.ini" && ps2.inArcadia &&
            ps2.trueText == "true" && ps2.falseText == "false",
        "ps2 file");
  check(ps2.fullscreen.section == "UI" && ps2.fullscreen.key == "StartFullscreen" &&
            ps2.volume.section == "SPU2/Output" && ps2.volume.key == "StandardVolume" && ps2.volumeScale == 100,
        "ps2 fields");
  check(ps2.catalog == "ps2-settings.json" && ps2.ports.size() == 2 && ps2.ports[0].section == "Pad1" &&
            ps2.ports[1].section == "Pad2" && ps2.ports[0].key == "Type" && ps2.ports[0].initial == "DualShock2" &&
            ps2.ports[1].initial == "None",
        "ps2 catalogue and ports");
  check(ps2.bindings == BindingStorage::Wyvern && ps2.bindingSection == "Pad{n}" && ps2.bindingPorts == 2 &&
            ps2.backIsGameButton && ps2.actions.size() == 16 && ps2.actions[0].key == "Cross" &&
            ps2.actions[0].defaultControl == "a" && ps2.actions[10].key == "Select",
        "ps2 remap");

  const auto ps3 = load(consoles, "ps3");
  checkKraken(assets, ps3);
  check(ps3.format == SettingsFormat::Yaml && ps3.file == "config/config.yml" && !ps3.inArcadia &&
            ps3.trueText == "true" && ps3.falseText == "false",
        "ps3 file");
  check(ps3.fullscreen.section == "Miscellaneous" && ps3.fullscreen.key == "Start games in fullscreen mode" &&
            ps3.volume.section == "Audio" && ps3.volume.key == "Master Volume" && ps3.volumeScale == 100,
        "ps3 fields");
  check(ps3.catalog == "ps3-settings.json" && ps3.ports.empty() && ps3.bindings == BindingStorage::None &&
            ps3.pages.size() == 9 && ps3.pages[0] == "Video",
        "ps3 catalogue and pages");
  check(ps3.video.size() == 5 && ps3.video[2].key == "Resolution Scale" && ps3.video[2].choices.size() == 4 &&
            ps3.video[2].labels[0] == "Native (720p)",
        "ps3 video settings");

  {
    std::ifstream in(consoles / "wiiu.json");
    const auto descriptor = json::parse(in);
    const auto wiiu = parseConsoleSettings(descriptor.at("settings"));
    checkEspresso(assets, wiiu, descriptor.at("initial_files").at("settings.xml").get<std::string>());
    check(wiiu.format == SettingsFormat::Xml && wiiu.file == "settings.xml" && !wiiu.inArcadia &&
              wiiu.trueText == "true" && wiiu.falseText == "false",
          "wiiu file");
    check(wiiu.fullscreen.section == "content" && wiiu.fullscreen.key == "fullscreen" &&
              wiiu.volume.section == "content/Audio" && wiiu.volume.key == "TVVolume" && wiiu.volumeScale == 100,
          "wiiu fields");
    check(wiiu.catalog == "wiiu-settings.json" && wiiu.ports.empty() && wiiu.bindings == BindingStorage::None &&
              wiiu.pages.size() == 5 && wiiu.pages[0] == "General" && wiiu.pages[4] == "Wii U",
          "wiiu catalogue and pages");
    check(wiiu.video.size() == 4 && wiiu.video[1].key == "GamePadScreen" && wiiu.video[1].labels[1] == "Beside the TV picture",
          "wiiu video settings");
  }

  check(portText("Input-Reality-Port{n}", 3) == "Input-Reality-Port3", "port number");
  check(portText("Port {letter}", 2) == "Port B", "port letter");
  check(portText("SIDevice{index}", 1) == "SIDevice0", "port index");

  const std::string minimal = R"("fullscreen": {"section": "a", "key": "b"}, "volume": {"section": "c", "key": "d"})";
  check(!throws(R"({"file": "x.ini", "format": "ini", )" + minimal + "}"), "minimal block");
  check(throws(R"({"file": "../x.ini", "format": "ini", )" + minimal + "}"), "file outside data folder");
  check(!throws(R"({"file": "x.yml", "format": "yaml", )" + minimal + "}"), "yaml format");
  check(throws(R"({"file": "x.ini", "format": "json", )" + minimal + "}"), "unknown format");
  check(throws(R"({"file": "x.toml", "format": "toml", "booleans": ["on", "off"], )" + minimal + "}"),
        "booleans outside ini");
  check(throws(R"({"file": "x.ini", "format": "ini", "remap": {"storage": "sdl-names", "actions": [{"label": "A", "key": "A"}]}, )" +
               minimal + "}"), "sdl-names without a section");
  check(throws(R"({"file": "x.ini", "format": "ini", "remap": {"storage": "wyvern", "actions": [{"label": "A", "key": "A"}]}, )" +
               minimal + "}"), "wyvern without a section");

  if (failures)
    return 1;
  std::cout << "console settings: all checks passed\n";
  return 0;
}
