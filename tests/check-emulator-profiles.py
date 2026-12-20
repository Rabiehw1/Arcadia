# SPDX-License-Identifier: GPL-2.0-or-later
"""Run with Arcadia and the emulator repositories checked out as siblings."""
import json
from pathlib import Path
import re

root = Path(__file__).resolve().parents[1]
common = root.parent / "Gamecube-and-Wii/Source/Core/Common"
reality = root.parent / "Reality/external/mupen64plus-core/src/api/config.c"
scarab = root.parent / "Playstation-1/external/beetle-psx"
wyvern = root.parent / "Wyvern"
kraken = root.parent / "Kraken"


def definition(path, key):
    match = re.search(r'^#define\s+' + key + r'\s+"([^"]+)"', path.read_text(), re.M)
    assert match, (path, key)
    return match.group(1)


def profile(console):
    return json.loads((root / "consoles" / f"{console}.json").read_text())["initial_files"]


main = definition(common / "CommonPaths.h", "DOLPHIN_CONFIG")
assert '{System::Main, "' + Path(main).stem + '"}' in (common / "Config/Config.cpp").read_text()
for system in ("wii", "gamecube"):
    assert "[Display]" in profile(system)["Config/" + main]

editor = (root / "src/emulator-settings.cpp").read_text()
filename = definition(reality, "MUPEN64PLUS_CFG_NAME")
assert "[Video-Reality]" in profile("n64")[filename] and filename in editor

prefix = definition(scarab / "libretro_options.h", "BEETLE_OPT_PREFIX")
options = (scarab / "libretro_core_options.h").read_text()
available = {prefix + name for name in re.findall(r"BEETLE_OPT\((\w+)\)", options)}
rows = json.loads((root / "assets/ps1-settings.json").read_text())
keys = set()
for row in rows:
    if row["section"] != "Core-Scarab":
        continue
    key = row["key"]
    assert key in available and key not in keys, key
    keys.add(key)
    for field in ("title", "hint"):
        assert not re.search("mednafen|libretro|beetle", row.get(field, ""), re.I), key
assert prefix + "internal_resolution" in keys and prefix + "internal_resolution" in editor
# Wyvern keeps inis/Wyvern.ini in its data folder, and the catalogue in Arcadia is its own.
assert '"Wyvern.ini"' in (wyvern / "wyvern-qt/QtHost.cpp").read_text()
assert "StartFullscreen = true" in profile("ps2")["inis/Wyvern.ini"]
assert json.loads((wyvern / "bin/resources/settings-catalogue.json").read_text()) == json.loads(
    (root / "assets/ps2-settings.json").read_text()), "assets/ps2-settings.json is out of date"
# Kraken keeps config/config.yml in its data folder; the catalogue comes from kraken --list-settings.
kraken_config = (kraken / "kraken/Emu/system_config.h").read_text()
ps3_rows = json.loads((root / "assets/ps3-settings.json").read_text())
for row in ps3_rows:
    assert '"' + row["key"] + '"' in kraken_config, "assets/ps3-settings.json: " + row["key"]
assert "Start games in fullscreen mode: true" in profile("ps3")["config/config.yml"]
assert '+ "config.yml"' in (kraken / "kraken/Emu/System.cpp").read_text()
print(f"Matched {main}, {filename}, Wyvern.ini, config.yml ({len(ps3_rows)} Kraken settings), "
      f"and {len(keys)} unique Scarab options.")
