// SPDX-License-Identifier: GPL-2.0-or-later
#include "release-signature.h"
#include <monocypher-ed25519.h>
#include <nlohmann/json.hpp>
#include <array>
#include <cstdint>
#include <cstring>
#include <vector>

namespace {

struct TrustedKey
{
	const char *id;     // first 8 bytes of SHA-256(public key), hex
	std::array<uint8_t, 32> key;
};

// Arcadia release-signing keys. The private half is the ARCADIA_SIGNING_KEY
// secret of the repository's "release" environment.
const TrustedKey kTrustedKeys[] = {
	{ "8d61cac763e04fcb", { 0x04, 0x34, 0xce, 0x98, 0x95, 0x21, 0x55, 0x9c, 0x7d, 0xca, 0xaf, 0xbd,
		0x14, 0xa1, 0xc2, 0xbd, 0x4f, 0xce, 0x08, 0x1d, 0x4c, 0xca, 0x34, 0x3b, 0xb9, 0x14, 0x79,
		0x48, 0x8e, 0x52, 0x51, 0x90 } },
};

bool base64Decode(const std::string& in, std::vector<uint8_t>& out)
{
	static const std::string chars = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	out.clear();
	uint32_t acc = 0;
	int bits = 0, pad = 0;
	for (char c : in) {
		if (c == '=') {
			pad++;
			continue;
		}
		if (pad)
			return false;   // data after padding
		const size_t v = chars.find(c);
		if (v == std::string::npos)
			return false;
		acc = (acc << 6) | (uint32_t)v;
		bits += 6;
		if (bits >= 8) {
			bits -= 8;
			out.push_back((uint8_t)(acc >> bits));
		}
	}
	return pad <= 2;
}

}  // namespace

bool verifyManifestSignature(const std::string& manifest, const std::string& sig,
		std::string& keyId, std::string& error)
{
	keyId.clear();
	std::string id, algorithm, encoded;
	try {
		const nlohmann::json j = nlohmann::json::parse(sig);
		algorithm = j.at("algorithm").get<std::string>();
		id = j.at("key_id").get<std::string>();
		encoded = j.at("signature").get<std::string>();
	} catch (...) {
		error = "the release signature is unreadable";
		return false;
	}
	std::vector<uint8_t> signature;
	if (algorithm != "ed25519" || !base64Decode(encoded, signature) || signature.size() != 64) {
		error = "the release signature is malformed";
		return false;
	}
	for (const auto& k : kTrustedKeys) {
		if (id != k.id)
			continue;
		if (crypto_ed25519_check(signature.data(), k.key.data(),
				reinterpret_cast<const uint8_t *>(manifest.data()), manifest.size()) != 0) {
			error = "the release manifest's signature does not match (the release was changed)";
			return false;
		}
		keyId = id;
		return true;
	}
	error = "the release is signed by a key Arcadia does not trust (" + id + ")";
	return false;
}
