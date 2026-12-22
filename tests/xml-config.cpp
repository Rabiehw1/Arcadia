// SPDX-License-Identifier: GPL-2.0-or-later
// XML settings as Espresso (Cemu) writes settings.xml: reading values by element path and
// attribute, changing them in place and adding missing ones without disturbing the rest.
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
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
    "<!-- written by Espresso -->\n"
    "<content>\n"
    "    <logflag>0</logflag>\n"
    "    <fullscreen>false</fullscreen>\n"
    "    <proxy_server>a&amp;b</proxy_server>\n"
    "    <mlc_path></mlc_path>\n"
    "    <GamePaths>\n"
    "        <Entry>C:\\Games</Entry>\n"
    "        <Entry>D:\\Games</Entry>\n"
    "    </GamePaths>\n"
    "    <Graphic>\n"
    "        <api>1</api>\n"
    "        <Overlay>\n"
    "            <FPS>true</FPS>\n"
    "        </Overlay>\n"
    "    </Graphic>\n"
    "    <Audio>\n"
    "        <TVVolume>50</TVVolume>\n"
    "        <TVDevice/>\n"
    "    </Audio>\n"
    "    <Input>\n"
    "        <DSUC host=\"127.0.0.1\" port=\"26760\"/>\n"
    "    </Input>\n"
    "</content>\n";

std::string value(const Entries &e, const std::string &section, const std::string &key) {
  auto it = e.find({section, key});
  return it == e.end() ? "<missing>" : xmlValue(it->second.value);
}

std::string set(const std::string &source, const std::string &section, const std::string &key,
                const std::string &kind, const std::string &v) {
  return setXmlValue(source, xmlEntries(source), section, key, xmlLiteral(kind, v));
}

} // namespace

int main() {
  const auto e = xmlEntries(sample);
  check(value(e, "content", "logflag") == "0", "top-level element");
  check(value(e, "content", "fullscreen") == "false", "bool");
  check(value(e, "content", "proxy_server") == "a&b", "entities are decoded");
  check(value(e, "content", "mlc_path") == "", "empty element");
  check(value(e, "content/Graphic", "api") == "1", "nested element");
  check(value(e, "content/Graphic/Overlay", "FPS") == "true", "deeper element");
  check(value(e, "content/Audio", "TVDevice") == "", "self-closing element");
  check(value(e, "content/Input/DSUC", "@host") == "127.0.0.1", "attribute");
  check(value(e, "content/Input/DSUC", "@port") == "26760", "second attribute");
  check(e.find({"content/GamePaths", "Entry"}) == e.end(), "repeated elements are skipped");
  check(e.find({"content", "Graphic"}) == e.end(), "elements holding others are not values");

  // Changing a value touches only that value.
  auto changed = set(sample, "content/Graphic", "api", "enum", "0");
  check(changed.find("<api>0</api>") != changed.npos, "value changed");
  check(changed.size() == sample.size(), "nothing else changed");
  check(value(xmlEntries(changed), "content/Graphic/Overlay", "FPS") == "true", "rest still reads");

  changed = set(sample, "content", "fullscreen", "bool", "1");
  check(changed.find("<fullscreen>true</fullscreen>") != changed.npos, "bool written as true");

  changed = set(sample, "content", "mlc_path", "string", "E:\\Wii U <mlc> & more");
  check(value(xmlEntries(changed), "content", "mlc_path") == "E:\\Wii U <mlc> & more", "text escaped and read back");

  changed = set(sample, "content/Audio", "TVDevice", "string", "speakers");
  check(changed.find("<TVDevice>speakers</TVDevice>") != changed.npos, "self-closing element filled");

  changed = set(sample, "content/Input/DSUC", "@host", "string", "192.168.1.2");
  check(changed.find("host=\"192.168.1.2\" port=\"26760\"") != changed.npos, "attribute changed");

  // Missing values are added in their element, creating elements as needed.
  changed = set(sample, "content/Graphic", "GamePadScreen", "enum", "1");
  check(value(xmlEntries(changed), "content/Graphic", "GamePadScreen") == "1", "new element");
  check(changed.find("        <GamePadScreen>1</GamePadScreen>\n    </Graphic>") != changed.npos, "new element indented");

  changed = set(sample, "content/Graphic/Notification", "FriendService", "bool", "false");
  check(value(xmlEntries(changed), "content/Graphic/Notification", "FriendService") == "false", "new nested element");
  check(changed.find("        <Notification>\n            <FriendService>false</FriendService>\n        </Notification>\n") != changed.npos,
        "new nested element indented");

  changed = set(sample, "content/EmulatedUsbDevices", "EmulateSkylanderPortal", "bool", "true");
  check(value(xmlEntries(changed), "content/EmulatedUsbDevices", "EmulateSkylanderPortal") == "true", "new section");

  changed = set(sample, "content/Input/DSUC", "@timeout", "integer", "5");
  check(value(xmlEntries(changed), "content/Input/DSUC", "@timeout") == "5", "new attribute");

  changed = set(sample, "content/Account", "@x", "string", "y");
  check(value(xmlEntries(changed), "content/Account", "@x") == "y", "new element with an attribute");

  // An empty file becomes a document.
  changed = set("", "content", "fullscreen", "bool", "true");
  check(value(xmlEntries(changed), "content", "fullscreen") == "true", "new document");
  changed = set(changed, "content/Graphic", "api", "enum", "1");
  check(value(xmlEntries(changed), "content/Graphic", "api") == "1", "new document grows");
  check(value(xmlEntries(changed), "content", "fullscreen") == "true", "new document keeps its value");

  changed = set("<?xml version=\"1.0\"?>\r\n<content>\r\n\t<a>1</a>\r\n</content>\r\n", "content", "b", "integer", "2");
  check(changed == "<?xml version=\"1.0\"?>\r\n<content>\r\n\t<a>1</a>\r\n\t<b>2</b>\r\n</content>\r\n", "CRLF and tabs kept");

  // Broken files are reported, not guessed at.
  bool threw = false;
  try {
    xmlEntries("<content><a>1</b></content>");
  } catch (const std::exception &) {
    threw = true;
  }
  check(threw, "mismatched tags rejected");
  threw = false;
  try {
    xmlLiteral("string", "two\nlines");
  } catch (const std::exception &) {
    threw = true;
  }
  check(threw, "line breaks rejected");
  threw = false;
  try {
    set(sample, "settings", "x", "string", "1");
  } catch (const std::exception &) {
    threw = true;
  }
  check(threw, "another root element rejected");

  if (failures)
    return 1;
  std::cout << "XML settings tests passed\n";
  return 0;
}
