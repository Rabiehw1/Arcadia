// SPDX-License-Identifier: GPL-2.0-or-later
#include "nintendo-disc.h"
#include <algorithm>
#include <array>
#include <cstdint>
#include <fstream>
#include <string>

namespace {

uint32_t be32(const unsigned char* p) { return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | p[3]; }
uint32_t le32(const unsigned char* p) { return uint32_t(p[3]) << 24 | uint32_t(p[2]) << 16 | uint32_t(p[1]) << 8 | p[0]; }

bool readAt(std::ifstream& f, uint64_t offset, unsigned char* out, size_t size)
{
	f.clear();
	f.seekg(std::streamoff(offset));
	f.read(reinterpret_cast<char*>(out), std::streamsize(size));
	return f.gcount() == std::streamsize(size);
}

// A plain disc header: the Wii magic word at 0x18, the GameCube one at 0x1C.
NintendoDisc fromDiscHeader(const unsigned char* h)
{
	if (be32(h + 0x18) == 0x5D1C9EA3u)
		return NintendoDisc::Wii;
	if (be32(h + 0x1C) == 0xC2339F3Du)
		return NintendoDisc::GameCube;
	return NintendoDisc::Unknown;
}

std::string lowerExt(const std::filesystem::path& p)
{
	std::string e = p.extension().string();
	std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return e;
}

}  // namespace

NintendoDisc nintendoDiscKind(const std::filesystem::path& file)
{
	const std::string ext = lowerExt(file);
	if (ext == ".wbfs" || ext == ".wad")
		return NintendoDisc::Wii;
	std::ifstream f(file, std::ios::binary);
	if (!f)
		return NintendoDisc::Unknown;
	std::array<unsigned char, 0x60> h{};
	if (!readAt(f, 0, h.data(), h.size()))
		return NintendoDisc::Unknown;
	// RVZ and WIA: header 2 (after the 0x48-byte header 1) starts with the
	// disc type, 1 = GameCube, 2 = Wii.
	if ((h[0] == 'R' && h[1] == 'V' && h[2] == 'Z' && h[3] == 1) ||
		(h[0] == 'W' && h[1] == 'I' && h[2] == 'A' && h[3] == 1)) {
		const uint32_t type = be32(h.data() + 0x48);
		return type == 1 ? NintendoDisc::GameCube : type == 2 ? NintendoDisc::Wii : NintendoDisc::Unknown;
	}
	// GCZ: magic 0xB10BC001, then the sub-type, 0 = GameCube, 1 = Wii.
	if (le32(h.data()) == 0xB10BC001u) {
		const uint32_t type = le32(h.data() + 4);
		return type == 0 ? NintendoDisc::GameCube : type == 1 ? NintendoDisc::Wii : NintendoDisc::Unknown;
	}
	// CISO: a 0x8000-byte block map, then the blocks; the first holds the
	// disc header when its map entry is set.
	if (h[0] == 'C' && h[1] == 'I' && h[2] == 'S' && h[3] == 'O') {
		if (h[8] == 0)
			return NintendoDisc::Unknown;
		std::array<unsigned char, 0x20> d{};
		return readAt(f, 0x8000, d.data(), d.size()) ? fromDiscHeader(d.data()) : NintendoDisc::Unknown;
	}
	return fromDiscHeader(h.data());
}
