# SPDX-License-Identifier: GPL-2.0-or-later
"""Check saved TV player-one bindings against a confirmed pad and launch logs. Python 3.11+."""
import argparse
import configparser
from pathlib import Path
import re
import tomllib


def ini(path, section):
    # Holly can save unnamed keys in [config]. Parse only the requested section.
    text = path.read_text(encoding="utf-8-sig")
    parts = re.split(r"(?m)(?=^\[)", text)
    selected = [part for part in parts if part.startswith(f"[{section}]")]
    if len(selected) != 1:
        raise ValueError(f"expected one [{section}] in {path.name}")
    value = configparser.ConfigParser(interpolation=None)
    value.read_string(selected[0])
    return value[section]


def toml(path):
    return tomllib.loads(path.read_text(encoding="utf-8-sig"))


def logged_index(path, pattern):
    matches = re.findall(pattern, path.read_text(encoding="utf-8", errors="replace"), flags=re.I)
    if len(matches) != 1:
        raise ValueError("need a fresh launch log with exactly one matching device")
    return matches[0]


def holly(path, guid, slot):
    # Holly prints the initial port before applying the saved Maple routing.
    js = logged_index(path / "logs/holly.log",
                      rf"GUID: {guid}\b[^\n]*\n[^\n]*unique_id=sdl_joystick_(\d+)\b")
    saved = ini(path / "data/emu.cfg", "input")
    return saved.get(f"maple_sdl_joystick_{js}") == "0", f"SDL joystick {js} on Maple A"


def titan(path, guid, slot):
    player = logged_index(path / "logs/titan.log",
                          rf"Gamepad \d+ added -> player index (\d+):[^\n]*GUID {guid}\b")
    port = toml(path / "data/Titan.toml")["Input"]["Port1"]
    if port["PeripheralType"] != "ControlPad":
        raise ValueError("expected a Saturn Control Pad in port one")
    binds = port["ControlPad"]["Binds"]
    for key in ("Start", "A", "B", "C", "DPad"):
        if not any(re.fullmatch(rf"Gamepad\w+@{player}", code) for code in binds[key]):
            return False, f"port one {key} bound to gamepad index {player}"
    return True, f"port one mapped to gamepad index {player}"


def coppermine(path, guid, slot):
    ports = toml(path / "data/coppermine.toml")["input"]["bindings"]
    return ports["port1"].lower() == guid, "Xbox port one matches the TV GUID"


def gekko(path, guid, slot):
    pad = ini(path / "data/Config/GCPadNew.ini", "GCPad1")
    expected = f"XInput/{slot}/Gamepad"
    keys = ["Buttons/A", "Buttons/B", "Buttons/Start"]
    for group in ("Main Stick", "D-Pad"):
        keys.extend(f"{group}/{direction}" for direction in ("Up", "Down", "Left", "Right"))
    mapped = all(pad.get(key, "").strip() for key in keys)
    return pad.get("Device") == expected and mapped, f"GameCube pad one on {expected} with bindings"


CHECKS = {"dreamcast": holly, "saturn": titan, "xbox": coppermine, "gamecube": gekko}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preview", type=Path)
    parser.add_argument("--xinput", required=True, type=int, choices=range(4))
    parser.add_argument("--guid", required=True, help="confirmed TV controller SDL GUID")
    parser.add_argument("--only", action="append", choices=CHECKS)
    args = parser.parse_args()
    guid = args.guid.lower()
    if not re.fullmatch("[0-9a-f]{32}", guid):
        parser.error("expected a 32-digit hexadecimal SDL GUID")

    failed = False
    for name in args.only or CHECKS:
        try:
            ok, detail = CHECKS[name](args.preview / "consoles" / name, guid, args.xinput)
        except (OSError, ValueError, KeyError, TypeError, configparser.Error) as error:
            print(f"{name} UNVERIFIED ({error})")
            failed = True
            continue
        print(name, "MATCH" if ok else "MISMATCH, expected", detail)
        failed |= not ok
    return int(failed)


if __name__ == "__main__":
    raise SystemExit(main())
