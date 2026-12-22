# SPDX-License-Identifier: GPL-2.0-or-later
"""Install or check the Arcadia v1 TV receiver in independent emulator checkouts."""
import argparse
from pathlib import Path

TARGETS = {
    "Gekko": "Source/Core/DolphinQt",
    "Kraken": "kraken",
    "Wyvern": "wyvern",
    "Titan": "apps/ymir-sdl3/src/app",
    "Holly": "core",
    "Scarab": "src",
    "Coppermine": "ui/xui",
    "Waternoose": "src/xenia/app",
    "Expresso": "src/gui/wxgui/GameMenu"
}
NOTICES = {
    "Gekko": "// Modified by Gekko and Broadway contributors on 2026-12-20 for Arcadia TV.\n",
    "Kraken": "// Modified by Kraken contributors on 2026-12-20 for Arcadia TV.\n",
    "Wyvern": "// SPDX-FileCopyrightText: 2026 Wyvern contributors\n",
    "Titan": "// Titan contributors modified this file on 2026-12-20 for Arcadia TV.\n",
    "Expresso": "// SPDX-FileCopyrightText: 2026 Espresso contributors\n",
}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("root", type=Path, help="Parent of local emulator checkouts")
    parser.add_argument("--only", choices=TARGETS, action="append")
    parser.add_argument("--write", action="store_true", help="Default is a read-only check")
    args = parser.parse_args()
    source = Path(__file__).with_name("arcadia_tv.h").read_text(encoding="utf8")
    problems = 0
    for name in args.only or TARGETS:
        dest = args.root / name / TARGETS[name] / "arcadia_tv.h"
        text = NOTICES.get(name, "") + source
        old = dest.read_text(encoding="utf8") if dest.exists() else ""
        if old == text:
            print(name, "OK")
            continue
        if args.write and dest.parent.is_dir() and (not old or "Vendored by tools/sync-tv-adapters.py" in old):
            dest.write_text(text, encoding="utf8", newline="\n")
            print(name, "updated")
        else:
            print(name, "missing, different or unmanaged", dest)
            problems += 1
    return int(bool(problems))


if __name__ == "__main__":
    raise SystemExit(main())
