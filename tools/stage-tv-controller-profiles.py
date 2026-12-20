# SPDX-License-Identifier: GPL-2.0-or-later
"""Reproduce the two-controller TV pilot routes in a new folder. Python 3.11+.

Input is the original four console profiles, before remapping. Use the current
SDL indices from the same session's Holly and Titan logs and Gekko's shipped
SDL Gamepad.ini preset. Compare outputs locally. They include private settings.
"""
import argparse
from pathlib import Path
import re
import tomllib


def require(valid, reason):
    if not valid:
        raise ValueError(reason)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("consoles", type=Path)
    parser.add_argument("preset", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--holly-joystick", type=int, required=True, choices=[0, 1])
    parser.add_argument("--titan-index", type=int, required=True, choices=[0, 1])
    parser.add_argument("--xinput", type=int, required=True, choices=range(4))
    parser.add_argument("--guid", required=True, help="TV pad SDL GUID")
    args = parser.parse_args()
    guid = args.guid.lower()
    require(re.fullmatch("[0-9a-f]{32}", guid), "Invalid SDL GUID")

    holly = Path("dreamcast/data/emu.cfg")
    titan = Path("saturn/data/Titan.toml")
    xbox = Path("xbox/data/coppermine.toml")
    gekko = Path("gamecube/data/Config/GCPadNew.ini")
    files = {p: (args.consoles / p).read_text(encoding="utf-8-sig")
             for p in (holly, titan, xbox, gekko)}

    require("[input]" not in files[holly], "Expected a fresh Holly input profile")
    files[holly] = files[holly].rstrip() + "\n\n[input]\n" + "".join(
        f"maple_sdl_joystick_{i} = {i ^ args.holly_joystick}\n" for i in (0, 1))

    def remap(match):
        return match[1] + str(int(match[2]) ^ args.titan_index)

    binds = tomllib.loads(files[titan])["Input"]["Port1"]["ControlPad"]["Binds"]
    require("GamepadStart@0" in binds["Start"], "Expected original Titan player order")
    files[titan] = re.sub(r"(Gamepad\w+@)([01])\b", remap, files[titan])
    tomllib.loads(files[titan])

    ports = tomllib.loads(files[xbox])["input"]["bindings"]
    require(guid in (ports["port1"], ports["port2"]) and ports["port1"] != ports["port2"],
            "Expected two distinct Xbox bindings including the TV device")
    if ports["port2"] == guid:
        for port in (1, 2):
            old = ports[f"port{port}"]
            new = ports[f"port{3-port}"]
            files[xbox] = files[xbox].replace(f"port{port} = '{old}'", f"port{port} = '{new}'", 1)
        updated = tomllib.loads(files[xbox])["input"]["bindings"]
        require((updated["port1"], updated["port2"]) == (guid, ports["port1"]),
                "Unsupported Xbox binding format")

    require(files[gekko].startswith("[GCPad1]\nDevice = DInput/0/Keyboard Mouse\n"),
            "Expected the default Gekko keyboard profile")
    _, marker, other = files[gekko].partition("[GCPad2]\n")
    preset = args.preset.read_text(encoding="utf-8-sig").partition("[Profile]\n")[2]
    require(marker and "Buttons/Start = " in preset, "Missing Gekko sections")
    files[gekko] = (f"[GCPad1]\nDevice = XInput/{args.xinput}/Gamepad\n"
                    + preset.rstrip() + "\n" + marker + other)

    args.output.mkdir(exist_ok=False)
    for path, data in files.items():
        dest = args.output / path
        dest.parent.mkdir(parents=True, exist_ok=True)
        dest.write_text(data, encoding="utf-8", newline="\n")


if __name__ == "__main__":
    main()
