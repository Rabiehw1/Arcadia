// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/settings-config.h"

#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <stdexcept>

using Json = nlohmann::json;
using namespace settings_config;

namespace {

const std::string section = "Video-Reality";
const std::string downscale = "DownscaleSteps";
const std::vector<std::string> downscaleChoices{"0", "1", "2", "3"};

void expect(bool condition, const std::string &message) {
  if (!condition)
    throw std::runtime_error(message);
}

template <typename Action>
void expectRejected(Action action, const std::string &value) {
  try {
    action();
  } catch (const std::runtime_error &) {
    return;
  }
  throw std::runtime_error("Unexpectedly accepted: " + value);
}

const Json &videoField(const Json &catalog, const std::string &key) {
  const Json *found = nullptr;
  for (const auto &field : catalog) {
    if (field.at("section") != section || field.at("key") != key)
      continue;
    expect(!found, "Duplicate Reality video field: " + key);
    found = &field;
  }
  expect(found != nullptr, "Missing Reality video field: " + key);
  return *found;
}

std::string readVideoValue(const std::string &config, const std::string &key) {
  return iniEntries(config, true).at(iniKey(section, key, true)).value;
}

void checkCatalogAndWrites(const Json &catalog) {
  // Reality 2ae67fbc, src/video/video_plugin.cpp (defaults, types and runtime reads).
  const std::pair<const char *, bool> switches[] = {
      {"VIAntiAliasing", true}, {"VIDitherFilter", true},
      {"VIDivotFilter", true}, {"VIGammaDither", true},
      {"VIScale", true}, {"VISerrate", true},
      {"UpscaleDeinterlacing", true}, {"PersistFrameOnInvalidInput", true},
      {"NativeTextureLOD", false}, {"NativeResolutionTexRect", true},
      {"SuperSampledReadback", false}, {"SuperSampledDither", true},
      {"SynchronousRDP", true},
  };

  std::string initial = "# Reality test profile\r\n[Video-Reality]\r\nUpscale = 8\r\n"
                        "[Audio-Reality]\r\nVolume = 70\r\n";
  std::string config = initial;
  for (const auto &[name, enabled] : switches) {
    const std::string key = name;
    const auto &field = videoField(catalog, key);
    expect(field.at("kind") == "bool", key + " must be a toggle");
    expect(field.at("default") == Json(enabled) && field.at("default").is_boolean(),
           key + " default differs from Reality");
    expect(field.at("choices") == Json::array(), key + " has unexpected choices");

    for (const auto *literal : {"true", "false"}) {
      config = setIniValue(config, iniEntries(config, true), section, key,
                           mupenLiteral(field.at("kind"), literal), true);
      const auto saved = readVideoValue(config, key);
      expect(saved == literal && mupenBool(saved) == (saved == "true"),
             key + " did not round-trip as a boolean");
    }
  }
  expect(config.find("[Audio-Reality]\r\nVolume = 70\r\n") != config.npos,
         "Editing video settings changed the audio section");
  expect(readVideoValue(config, "Upscale") == "8", "Editing the toggles changed Upscale");

  // Reality's menu and renderer both use a range of 0 through 3.
  const auto &field = videoField(catalog, downscale);
  const auto kind = field.at("kind").get<std::string>();
  const auto choices = field.at("choices").get<std::vector<std::string>>();
  expect(kind == "enum" && choices == downscaleChoices && field.at("default") == "0",
         "DownscaleSteps must default to 0 and offer only 0 through 3");
  for (const auto &choice : choices) {
    validateValue(kind, choices, choice);
    config = setIniValue(config, iniEntries(config, true), section, downscale,
                         mupenLiteral(kind, choice), true);
    expect(readVideoValue(config, downscale) == choice, "DownscaleSteps was not stored as an unquoted integer");
  }
  for (const auto *invalid : {"-1", "4", "99", "01", "1.5", " ", "\"2\"", "on"})
    expectRejected([&] { validateValue(kind, choices, invalid); }, invalid);

  expect(mupenLiteral("enum", "8") == "8", "Upscale must be numeric");
  expect(mupenLiteral("enum", "rumble-pak") == "\"rumble-pak\"", "Controller pak selection must stay quoted");
}

void checkIniPrecedence() {
  const std::string config = "# keep this comment\r\n[ video-reality ]\r\ndownscalesteps = 1\r\n"
                             "DownscaleSteps = 3\r\n[VIDEO-REALITY]\r\nDownscaleSteps = 0\r\n"
                             "[Audio-Reality]\r\nVolume = 70\r\n";
  const auto entries = iniEntries(config, true);
  expect(readVideoValue(config, downscale) == "1", "Reality must use the first assignment regardless of case");
  const auto changed = setIniValue(config, entries, section, downscale, "2", true);
  auto expected = config;
  expected.replace(expected.find("downscalesteps = 1"), std::string("downscalesteps = 1").size(),
                   "downscalesteps = 2");
  expect(changed == expected && readVideoValue(changed, downscale) == "2",
         "Editing a Reality setting must replace only its effective assignment");
  const auto inserted = setIniValue(config, entries, section, "VIScale", "false", true);
  expect(inserted.find("[ video-reality ]\r\nVIScale = false\r\n") != inserted.npos,
         "A missing key must be inserted into the existing Reality section");

  const std::string holly = "[config]\nVSync = yes\nvsync = custom\nVSync = no\n";
  const auto hollyEntries = iniEntries(holly);
  expect(hollyEntries.at({"config", "VSync"}).value == "no" &&
             hollyEntries.at({"config", "vsync"}).value == "custom",
         "Holly must keep its case-sensitive, last-assignment behavior");
}

void checkBooleanReads() {
  for (const auto *on : {"true", "True", "TRUE", "\"True\"", "1", "-2", "0.5"})
    expect(mupenBool(on), std::string("Reality should enable ") + on);
  for (const auto *off : {"false", "False", "yes", "on", "\"1\"", "0", "0.0", "1junk"})
    expect(!mupenBool(off), std::string("Reality should disable ") + off);
}

void checkRawEdits() {
  const auto old = iniEntries("[Video-Reality]\nDownscaleSteps = 19\nVSync = true\n", true);
  auto validate = [&](const std::string &text) {
    validateMupenChoiceEdit(old, iniEntries(text, true), section, downscale, downscaleChoices);
  };
  validate("[Video-Reality]\nDownscaleSteps = 19\nVSync = false\n");
  validate("[Video-Reality]\nVSync = false\n");
  for (const auto &choice : downscaleChoices)
    validate("[Video-Reality]\nDownscaleSteps = " + choice + "\n");
  for (const auto *invalid : {"-2", "4", "2.0", "\"3\""})
    expectRejected([&] { validate(std::string("[VIDEO-REALITY]\ndownscalesteps = ") + invalid + "\n"); },
                   invalid);
}

} // namespace

int main(int argc, char **argv) {
  try {
    expect(argc == 2, "Usage: arcadia-config-tests <n64-settings.json>");
    std::ifstream file(argv[1]);
    expect(file.is_open(), "Could not open the N64 settings catalogue");
    const auto catalog = Json::parse(file);
    checkCatalogAndWrites(catalog);
    checkIniPrecedence();
    checkRawEdits();
    checkBooleanReads();
    std::cout << "Reality graphics configuration tests passed (14 options).\n";
    return 0;
  } catch (const std::exception &error) {
    std::cerr << error.what() << '\n';
    return 1;
  }
}
