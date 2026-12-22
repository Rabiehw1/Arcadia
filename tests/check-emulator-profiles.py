# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with Arcadia and the emulator repositories checked out as siblings."""
import argparse
import json
from pathlib import Path
import re

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument("--kraken-catalog", type=Path, help="Compare with the Windows release's ps3-settings.json")
args = parser.parse_args()

root = Path(__file__).resolve().parents[1]
common = root.parent / "Gamecube-and-Wii/Source/Core/Common"
reality = root.parent / "Reality/external/mupen64plus-core/src/api/config.c"
scarab = root.parent / "Playstation-1/external/beetle-psx"
wyvern = root.parent / "Wyvern"
kraken = root.parent / "Kraken"
espresso = root.parent / "Expresso"


def definition(path, key):
    match = re.search(r'^#define\s+' + key + r'\s+"([^"]+)"', path.read_text(encoding="utf-8"), re.M)
    assert match, (path, key)
    return match.group(1)


def descriptor(console):
    return json.loads((root / "consoles" / f"{console}.json").read_bytes())


def profile(console, filename):
    desc = descriptor(console)
    assert desc["settings"]["file"] == filename, console
    return desc["initial_files"][filename]


main = definition(common / "CommonPaths.h", "DOLPHIN_CONFIG")
assert '{System::Main, "' + Path(main).stem + '"}' in (common / "Config/Config.cpp").read_text(encoding="utf-8")
for system in ("wii", "gamecube"):
    assert "[Display]" in profile(system, "Config/" + main)

filename = definition(reality, "MUPEN64PLUS_CFG_NAME")
assert "[Video-Reality]" in profile("n64", filename)

prefix = definition(scarab / "libretro_options.h", "BEETLE_OPT_PREFIX")
options = (scarab / "libretro_core_options.h").read_text(encoding="utf-8")
available = {prefix + name for name in re.findall(r"BEETLE_OPT\((\w+)\)", options)}
rows = json.loads((root / "assets/ps1-settings.json").read_text(encoding="utf-8"))
keys = set()
for row in rows:
    if row["section"] != "Core-Scarab":
        continue
    key = row["key"]
    assert key in available and key not in keys, key
    keys.add(key)
    for field in ("title", "hint"):
        assert not re.search("mednafen|libretro|beetle", row.get(field, ""), re.I), key
assert prefix + "internal_resolution" in keys
assert any(field["key"] == prefix + "internal_resolution" and field["section"] == "Core-Scarab"
           for field in descriptor("ps1")["settings"]["video"])

# Both PlayStation launchers receive the same persistent profile and log directories.
for system in ("ps2", "ps3"):
    assert descriptor(system)["args"] == ["-config_path", "{data}", "-logs_path", "{logs}"], system
assert descriptor("ps2")["game_args"] == ["{game}"]
assert descriptor("ps3")["game_args"] == ["--no-gui", "{game}"]

# Wyvern keeps inis/Wyvern.ini in its data folder, and the catalogue in Arcadia is its own.
assert '"Wyvern.ini"' in (wyvern / "wyvern-qt/QtHost.cpp").read_text(encoding="utf-8")
assert "StartFullscreen = true" in profile("ps2", "inis/Wyvern.ini")
assert json.loads((wyvern / "bin/resources/settings-catalogue.json").read_text(encoding="utf-8")) == json.loads(
    (root / "assets/ps2-settings.json").read_text(encoding="utf-8")), "assets/ps2-settings.json is out of date"
# Kraken keeps config/config.yml in its data folder; the catalogue comes from kraken --list-settings.
kraken_config = (kraken / "kraken/Emu/system_config.h").read_text(encoding="utf-8")
ps3_rows = json.loads((root / "assets/ps3-settings.json").read_text(encoding="utf-8"))
if args.kraken_catalog:
    assert ps3_rows == json.loads(args.kraken_catalog.read_bytes()), "assets/ps3-settings.json is out of date"
for row in ps3_rows:
    assert '"' + row["key"] + '"' in kraken_config, "assets/ps3-settings.json: " + row["key"]
assert "Start games in fullscreen mode: true" in profile("ps3", "config/config.yml")
assert '+ "config.yml"' in (kraken / "kraken/Emu/System.cpp").read_text(encoding="utf-8")
# Espresso keeps settings.xml in its data folder; the catalogue comes from espresso --list-settings.
assert 'GetConfigPath("settings.xml")' in (espresso / "src/gui/wxgui/CemuApp.cpp").read_text()
assert json.loads((espresso / "bin/resources/settings-catalogue.json").read_text()) == json.loads(
    (root / "assets/wiiu-settings.json").read_text()), "assets/wiiu-settings.json is out of date"
assert "<fullscreen>true</fullscreen>" in profile("wiiu")["settings.xml"]
print(f"Matched {main}, {filename}, Wyvern.ini, config.yml ({len(ps3_rows)} Kraken settings), "
      f"and {len(keys)} unique Scarab options.")
