#!/usr/bin/env python3
"""Write SHA256SUMS and manifest.json for an Arcadia release.

Usage: arcadia-manifest.py DIR REPO TAG VERSION COMMIT

Same manifest format as the emulators (schema 1), so Arcadia could one day
update itself with the code it uses to install them.
"""
import datetime
import hashlib
import json
import sys
from pathlib import Path

out, repo, tag, version, commit = sys.argv[1:6]
out = Path(out)
base = f"https://github.com/{repo}/releases/download/{tag}"


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


files = sorted(p for p in out.iterdir()
               if p.is_file() and p.name not in ("SHA256SUMS", "manifest.json"))
hashes = {p.name: sha256(p) for p in files}
(out / "SHA256SUMS").write_text(
    "".join(f"{hashes[p.name]}  {p.name}\n" for p in files))

name = f"arcadia-{version}-windows-x86_64.zip"
if not (out / name).exists():
    sys.exit(f"missing release file: {name}")

manifest = {
    "schema": 1,
    "name": "Arcadia",
    "version": version,
    "tag": tag,
    "commit": commit,
    "published": datetime.datetime.now(datetime.timezone.utc)
                         .strftime("%Y-%m-%dT%H:%M:%SZ"),
    "release_url": f"https://github.com/{repo}/releases/tag/{tag}",
    "assets": {
        "windows-x86_64": {
            "platform": "windows-x86_64",
            "name": name,
            "url": f"{base}/{name}",
            "size": (out / name).stat().st_size,
            "sha256": hashes[name],
        }
    },
}
(out / "manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
print(json.dumps(manifest, indent=2))
