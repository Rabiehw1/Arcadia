// SPDX-License-Identifier: GPL-2.0-or-later
// YAML settings as Kraken (RPCS3) writes config.yml: reading values by section path,
// changing them in place and adding missing ones without disturbing the rest.
#include "../src/settings-config.h"

#include <iostream>
#include <stdexcept>

using namespace settings_config;

namespace {

int failures = 0;

void check(bool condition, const std::string &message) {
  if (!condition) {
    std::cerr << "FAIL: " << message << "\n";
    ++failures;
  }
}

const std::string sample =
    "Core:\n"
    "  PPU Decoder: Recompiler (LLVM)\n"
    "  PPU Threads: 2\n"
    "  Use LLVM CPU: \"\"\n"
    "  Libraries Control: []\n"
    "Video:\n"
    "  Renderer: Vulkan\n"
    "  Resolution Scale: 100\n"
    "  Vulkan:\n"
    "    Adapter: \"NVIDIA GeForce: RTX\"\n"
    "    Force FIFO present mode: false\n"
    "  Performance Overlay:\n"
    "    Enabled: false\n"
    "Input/Output:\n"
    "  Keyboard: \"Null\"\n"
    "  Camera: Null\n"
    "Audio:\n"
    "  Master Volume: 100 # percent\n"
    "Miscellaneous:\n"
    "  Start games in fullscreen mode: true\n"
    "Log:\n"
    "  - one\n"
    "  - two\n";

std::string value(const Entries &e, const std::string &section, const std::string &key) {
  auto it = e.find({section, key});
  return it == e.end() ? "<missing>" : yamlValue(it->second.value);
}

} // namespace

int main() {
  const auto e = yamlEntries(sample);
  check(value(e, "Core", "PPU Decoder") == "Recompiler (LLVM)", "plain value");
  check(value(e, "Core", "PPU Threads") == "2", "number");
  check(value(e, "Core", "Use LLVM CPU") == "", "empty quoted string");
  check(e.find({"Core", "Libraries Control"}) == e.end(), "flow sequences are skipped");
  check(value(e, "Video / Vulkan", "Adapter") == "NVIDIA GeForce: RTX", "nested map, quoted colon");
  check(value(e, "Video / Vulkan", "Force FIFO present mode") == "false", "nested bool");
  check(value(e, "Video / Performance Overlay", "Enabled") == "false", "second nested map");
  check(value(e, "Video", "Resolution Scale") == "100", "back to the parent map");
  check(value(e, "Input/Output", "Keyboard") == "Null", "slash in a section name");
  check(value(e, "Audio", "Master Volume") == "100", "comment after a value");
  check(value(e, "Miscellaneous", "Start games in fullscreen mode") == "true", "fullscreen");

  // Changing values in place keeps everything else byte for byte.
  auto changed = setYamlValue(sample, e, "Audio", "Master Volume", yamlLiteral("integer", "150"));
  check(changed.find("  Master Volume: 150 # percent\n") != changed.npos, "in-place change keeps the comment");
  check(changed.size() == sample.size(), "in-place change touches only the value");
  auto e2 = yamlEntries(changed);
  changed = setYamlValue(changed, e2, "Video / Vulkan", "Adapter", yamlLiteral("string", "AMD Radeon"));
  check(yamlEntries(changed).at({"Video / Vulkan", "Adapter"}).value == "AMD Radeon", "quoted value replaced by a plain one");

  // Missing keys are added at the end of their map; missing maps are created.
  auto added = setYamlValue(sample, e, "Video / Vulkan", "Asynchronous Texture Streaming 2", yamlLiteral("bool", "true"));
  check(added.find("    Force FIFO present mode: false\n    Asynchronous Texture Streaming 2: true\n  Performance Overlay:") != added.npos,
        "added to an existing nested map");
  auto ea = yamlEntries(added);
  check(value(ea, "Video / Vulkan", "Asynchronous Texture Streaming 2") == "true", "added value reads back");
  check(value(ea, "Video / Performance Overlay", "Enabled") == "false", "following map unchanged");

  added = setYamlValue(sample, e, "Video / Shader Loading Dialog", "Allow custom background", "true");
  ea = yamlEntries(added);
  check(value(ea, "Video / Shader Loading Dialog", "Allow custom background") == "true", "new nested map");
  check(value(ea, "Input/Output", "Keyboard") == "Null", "next top-level map unchanged");

  added = setYamlValue(sample, e, "Savestate", "Start Paused", "true");
  ea = yamlEntries(added);
  check(value(ea, "Savestate", "Start Paused") == "true", "new top-level map");
  check(added.compare(0, sample.size(), sample) == 0, "new map appended after the rest");

  auto fresh = setYamlValue("", {}, "Miscellaneous", "Start games in fullscreen mode", "true");
  check(fresh == "Miscellaneous:\n  Start games in fullscreen mode: true\n", "empty file");

  // Literals
  check(yamlLiteral("string", "") == "\"\"", "empty string is quoted");
  check(yamlLiteral("enum", "Recompiler (LLVM)") == "Recompiler (LLVM)", "plain enum");
  check(yamlLiteral("string", "true") == "\"true\"", "string that reads as a bool");
  check(yamlLiteral("string", "123") == "\"123\"", "string that reads as a number");
  check(yamlLiteral("string", "a: b") == "\"a: b\"", "string with a colon");
  check(yamlLiteral("string", "say \"hi\"") == "say \"hi\"", "quotes inside a plain value");
  check(yamlLiteral("string", "\"hi\" there") == "\"\\\"hi\\\" there\"", "leading quote escaped");
  check(yamlValue(yamlLiteral("string", "\"hi\" there")) == "\"hi\" there", "escaped quotes round-trip");
  check(yamlValue(yamlLiteral("string", "C:\\Games\\x")) == "C:\\Games\\x", "backslashes round-trip");
  check(yamlValue("'it''s'") == "it's", "single-quoted");
  check(yamlLiteral("bool", "true") == "true" && yamlLiteral("bool", "false") == "false", "booleans");

  check(yamlValue(yamlLiteral("string", "a\tb")) == "a\tb", "escaped tab");
  const std::string annotated =
      "\xEF\xBB\xBF# \xE2\x98\x83\r\nVideo: # GPU\r\n  Note: |\r\n    Renderer: Vulkan\r\n"
      "# preserved\r\n  Renderer: \"a # b\" # driver\r\nAudio:\r\n  Master Volume: 100\r\n...\r\n";
  auto indexed = yamlEntries(annotated);
  check(indexed.size() == 2 && value(indexed, "Video", "Renderer") == "a # b", "quoted hash, BOM and block scalar");
  auto replaced = setYamlValue(annotated, indexed, "Video", "Renderer", "OpenGL");
  check(replaced.find("    Renderer: Vulkan\r\n# preserved\r\n  Renderer: OpenGL # driver\r\n") != replaced.npos,
        "block scalar preserved");
  auto expanded = setYamlValue(annotated, indexed, "Video", "Resolution Scale", "150");
  check(value(yamlEntries(expanded), "Video", "Resolution Scale") == "150", "comment on section heading");
  expanded = setYamlValue(annotated, indexed, "Core", "Threads", "2");
  check(value(yamlEntries(expanded), "Core", "Threads") == "2", "append before YAML terminator");
  for (const auto *invalid : {"Audio: [broken\n", "Video:\n  VSync: true\n  VSync: false\n",
                              "Video: {}\nVideo: {}\n", "Audio: {}\n---\nCore: {}\n", "- a\n- b\n"}) {
    bool rejected = false;
    try { (void)yamlEntries(invalid); } catch (const std::exception &) { rejected = true; }
    check(rejected, "refuse malformed, duplicate, multi-document or non-mapping profile");
  }
  for (const std::string complex : {"Video: {Renderer: Vulkan}\n", "Video:\n  Renderer: |\n    Vulkan\n"}) {
    bool rejected = false;
    try { (void)setYamlValue(complex, yamlEntries(complex), "Video", "Renderer", "OpenGL"); }
    catch (const std::exception &) { rejected = true; }
    check(rejected, "do not duplicate complex YAML mappings or values");
  }

  auto valid = [](const std::string &kind, const std::string &text, NumericRange range) {
    try {
      validateValue(kind, {}, text, range);
      return true;
    } catch (const std::runtime_error &) {
      return false;
    }
  };
  check(valid("integer", "1", {1, 64}) && valid("integer", "64", {1, 64}) &&
        !valid("integer", "0", {1, 64}) && !valid("integer", "65", {1, 64}), "save state limits");
  check(valid("integer", "200", {0, 200}) && !valid("integer", "-1", {0, 200}), "volume limits");
  check(valid("number", "-12.5", {-32, 32}) && !valid("number", "-32.1", {-32, 32}), "fractional range");
  check(valid("integer", "18446744073709551615", {0, 18446744073709551615.0}) &&
        !valid("integer", "18446744073709551616", {0, 18446744073709551615.0}), "unsigned 64-bit threshold");

  // CRLF files stay CRLF.
  std::string crlf = "Audio:\r\n  Master Volume: 100\r\n";
  auto ec = yamlEntries(crlf);
  check(value(ec, "Audio", "Master Volume") == "100", "CRLF read");
  crlf = setYamlValue(crlf, ec, "Audio", "Renderer", "Cubeb");
  check(crlf == "Audio:\r\n  Master Volume: 100\r\n  Renderer: Cubeb\r\n", "CRLF insert");

  if (failures)
    return 1;
  std::cout << "yaml-config: all checks passed\n";
  return 0;
}
