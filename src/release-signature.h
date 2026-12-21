// SPDX-License-Identifier: GPL-2.0-or-later
// Signed release manifests. Arcadia's release workflow signs the exact bytes
// of manifest.json with Ed25519 and publishes the signature beside it as
// manifest.json.sig: {"algorithm": "ed25519", "key_id": "<16 hex>",
// "signature": "<base64 of 64 bytes>"}. Arcadia trusts only the public keys
// built into it (release-signature.cpp), so a changed manifest, package or
// a signature from any other key is refused.
//
// Arcadia's installer no longer calls this: release signatures are optional
// and unchecked. It remains for the release workflow's trusted-key list and
// its tests.
//
// Key rotation: add the new key to kTrustedKeys and release that build
// while still signing with the old key; once users have it, sign with the
// new key; drop the old key a release later.
#pragma once
#include <string>

// Verifies sig (the .sig file's text) over manifest. On success keyId is the
// trusted key that signed it.
bool verifyManifestSignature(const std::string& manifest, const std::string& sig,
		std::string& keyId, std::string& error);
