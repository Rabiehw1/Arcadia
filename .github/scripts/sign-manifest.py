#!/usr/bin/env python3
"""Sign a release manifest for Arcadia's self-update check.

Usage: sign-manifest.py MANIFEST [--verify-only]

The Ed25519 key comes from the ARCADIA_SIGNING_KEY environment variable
(base64 of the 32-byte private seed). Writes MANIFEST.sig:
  {"algorithm": "ed25519", "key_id": "<16 hex>", "signature": "<base64>"}
The key id is the first 8 bytes of SHA-256 of the public key, matching
kTrustedKeys in src/release-signature.cpp. The signature is checked against
the public key before it is written, and the public key must be one Arcadia
trusts, so a wrong secret stops the release instead of shipping updates no
client accepts.
"""
import base64
import hashlib
import json
import os
import re
import sys
from pathlib import Path

from cryptography.hazmat.primitives import serialization
from cryptography.hazmat.primitives.asymmetric.ed25519 import Ed25519PrivateKey

manifest = Path(sys.argv[1])
seed = base64.b64decode(os.environ["ARCADIA_SIGNING_KEY"].strip(), validate=True)
if len(seed) != 32:
    sys.exit("ARCADIA_SIGNING_KEY must be the base64 of a 32-byte Ed25519 seed")
key = Ed25519PrivateKey.from_private_bytes(seed)
public = key.public_key().public_bytes(serialization.Encoding.Raw, serialization.PublicFormat.Raw)
key_id = hashlib.sha256(public).hexdigest()[:16]

trusted = Path(__file__).resolve().parents[2] / "src" / "release-signature.cpp"
if f'"{key_id}"' not in trusted.read_text():
    sys.exit(f"key {key_id} is not in Arcadia's trusted keys (src/release-signature.cpp)")
listed = re.search(r'"' + key_id + r'",\s*\{([^}]*)\}', trusted.read_text())
if not listed or bytes(int(x, 16) for x in re.findall(r"0x([0-9a-fA-F]{2})", listed.group(1))) != public:
    sys.exit(f"the trusted entry for {key_id} is not this key's public key")

data = manifest.read_bytes()
signature = key.sign(data)
key.public_key().verify(signature, data)
Path(str(manifest) + ".sig").write_text(json.dumps({
    "algorithm": "ed25519",
    "key_id": key_id,
    "signature": base64.b64encode(signature).decode(),
}, indent=2) + "\n")
print(f"signed {manifest.name} with key {key_id}")
