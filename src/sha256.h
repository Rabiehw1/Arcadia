// SPDX-License-Identifier: GPL-2.0-or-later
// SHA-256 (FIPS 180-4), for checking downloads against release manifests.
#pragma once
#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <string>

class Sha256
{
public:
	Sha256();
	void update(const void *data, size_t size);
	// Lower-case hex digest.
	std::string hex();

	static bool file(const std::filesystem::path& p, std::string& hexOut);

private:
	void block(const uint8_t *p);
	uint32_t h[8];
	uint8_t buf[64];
	size_t used = 0;
	uint64_t total = 0;
};
