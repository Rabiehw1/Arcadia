# SPDX-License-Identifier: GPL-2.0-or-later
"""Read-only package preflight for an isolated Arcadia TV preview. Python 3.10+."""
import argparse
import hashlib
import json
import mmap
from pathlib import Path
import re

# Some frontends implement the protocol inside a plugin.
RECEIVERS = {"n64": "reality-video.dll"}


def read(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def file_under(root, name):
    path = (root / name).resolve()
    if not path.is_relative_to(root.resolve()) or not path.is_file():
        raise ValueError(f"missing or external package file {name}")
    return path


def digest(path):
    value = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            value.update(chunk)
    return value.hexdigest()


def check_image(file, tokens):
    with file.open("rb") as f, mmap.mmap(f.fileno(), 0, access=mmap.ACCESS_READ) as image:
        if image[:2] != b"MZ":
            raise ValueError(f"{file.name} is not a Windows image")
        for token in tokens:
            if not any(image.find(token.encode(enc)) >= 0 for enc in ("utf-16-le", "ascii")):
                raise ValueError(f"{file.name} lacks {token}")


def check_console(folder, name):
    if not re.fullmatch("[a-z0-9-]+", name):
        raise ValueError("invalid console name")
    desc = read(file_under(folder, name + ".json"))
    state = read(file_under(folder, name + "/state.json"))["current"]
    if desc["id"] != name or not re.fullmatch("[0-9a-f]{32}", state["id"]):
        raise ValueError("invalid profile or installation id")
    if state["package"] not in {desc["package"], desc.get("package_avx2")}:
        raise ValueError("package does not match console")
    location = (folder / name / ("install-" + state["id"])).resolve()
    if not location.is_relative_to(folder.resolve()):
        raise ValueError("installation outside preview")
    exe = file_under(location, desc["exe"])
    check_image(exe, [])
    receiver = file_under(location, RECEIVERS.get(name, desc["exe"]))
    required = ["Arcadia.GameMenu.Pause.v1."]
    if not desc.get("tv_fullscreen_args"):
        required.append("ARCADIA_TV_SESSION")
    check_image(receiver, required)
    owner = "emulator" if (location / "data/arcadia-startup-v1").is_file() else "launcher"
    return f"{desc['emulator']}   opening={owner}   receiver={receiver.name}   sha256={digest(receiver)}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preview", type=Path)
    parser.add_argument("--only", action="append", help="Console id. Repeat to select multiple consoles.")
    args = parser.parse_args()
    try:
        launcher = file_under(args.preview, "arcadia.exe")
        check_image(launcher, ["Arcadia.GameMenu.Pause.v1.", "ARCADIA_TV_SESSION"])
        file_under(args.preview, "assets/branding/power-on.mp4")
    except (ValueError, OSError) as error:
        print("Arcadia FAILED", error)
        return 1
    print("Arcadia   sha256=" + digest(launcher))
    folder = args.preview / "consoles"
    failures = 0
    ids = args.only or sorted(f.stem for f in folder.glob("*.json"))
    if not ids:
        parser.error("No console descriptors")
    for name in ids:
        try:
            print(check_console(folder, name))
        except (KeyError, ValueError, TypeError, OSError) as error:
            print(name, "FAILED", error)
            failures += 1
    print(f"{len(ids) - failures}/{len(ids)} packages passed static checks")
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
