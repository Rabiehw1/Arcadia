# SPDX-License-Identifier: GPL-2.0-or-later
"""Package preflight for an isolated Arcadia TV preview. Python 3.10+."""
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


def check_console(folder, name, private=False, stage=False):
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
    if private:
        check_image(receiver, ["ARCADIA_PRIVATE_TV", "Virtual Display Driver"])
        if name == "n64":
            check_image(file_under(location, "reality-audio.dll"), ["Arcadia.TV.PCM1."])
            check_image(file_under(location, "reality-input.dll"), ["ViGEmBus"])
        else:
            check_image(exe, ["Arcadia.TV.PCM1.", "ViGEmBus"])
        if name not in {"ps2","ps3"}:
            file_under(location, "data/arcadia-startup-v1")
        if stage:
            # Explicit staging of an isolated prerelease. Never replace bindings.
            target = location / "data"
            if not target.resolve().is_relative_to(location):
                raise ValueError("external capability folder")
            target.mkdir(exist_ok=True)
            profile = {"gamecube": "GCPadNew.ini", "wii": "WiimoteNew.ini"}.get(name)
            if profile:
                config = folder / name / "data" / "Config"
                if not config.resolve().is_relative_to(folder.resolve()):
                    raise ValueError("external configuration")
                config.mkdir(parents=True, exist_ok=True)
                dest = config / profile
                source = Path(__file__).parent / "private-tv" / profile
                if not dest.exists():
                    body = source.read_bytes()
                    with dest.open("xb") as out:
                        out.write(body)
                elif b"SDL/0/Helios" not in dest.read_bytes():
                    raise ValueError("existing pad profile needs manual TV mapping")
            marker = target / "private-tv-v1"
            if not marker.exists():
                with marker.open("xb") as out:
                    out.write(b"1\n")
        file_under(location, "data/private-tv-v1")
    owner = "emulator" if (location / "data/arcadia-startup-v1").is_file() else "launcher"
    return f"{desc['emulator']}   opening={owner}   receiver={receiver.name}   sha256={digest(receiver)}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("preview", type=Path)
    parser.add_argument("--only", action="append", help="Console id. Repeat to select multiple consoles.")
    parser.add_argument("--private", action="store_true", help="Check private display, virtual pad and PCM support")
    parser.add_argument("--stage-private", action="store_true",
                        help="Initialize private markers and missing TV pad profiles in a trusted isolated preview")
    args = parser.parse_args()
    if args.stage_private:
        args.private = True
    try:
        launcher = file_under(args.preview, "arcadia.exe")
        check_image(launcher, ["Arcadia.GameMenu.Pause.v1.", "ARCADIA_TV_SESSION"])
        if args.private:
            check_image(launcher, ["ARCADIA_PRIVATE_TV", "private-tv-v1", "Arcadia.TV.Intro.v1"])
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
            print(check_console(folder, name, args.private, args.stage_private))
        except (KeyError, ValueError, TypeError, OSError) as error:
            print(name, "FAILED", error)
            failures += 1
    print(f"{len(ids) - failures}/{len(ids)} packages passed static checks")
    return int(bool(failures))


if __name__ == "__main__":
    raise SystemExit(main())
