// SPDX-License-Identifier: GPL-2.0-or-later
#include "playstation-disc.h"
#include "paths.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <functional>
#include <memory>
#include <string>
#include <vector>

#include <libchdr/chd.h>

namespace {

constexpr uint32_t kSector = 2048;
constexpr uint32_t kRawSector = 2352;
constexpr uint32_t kChdCdFrame = 2448;  // a CD CHD frame: 2352 bytes of sector, 96 of subcode

uint32_t le32(const uint8_t* p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return s;
}

// Reads one 2048-byte user-data sector by number.
using SectorReader = std::function<bool(uint32_t lba, uint8_t* out)>;

// A raw CD sector keeps its user data after a 16-byte header (Mode 1) or a
// 24-byte header and subheader (Mode 2 Form 1, which PS1 and PS2 CDs use).
bool userData(const uint8_t* raw, uint8_t* out)
{
	static const uint8_t sync[12] = { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 };
	if (std::memcmp(raw, sync, sizeof sync) != 0)
		return false;
	const uint8_t mode = raw[15];
	std::memcpy(out, raw + (mode == 2 ? 24 : 16), kSector);
	return true;
}

struct FileReader
{
	std::ifstream file;
	uint32_t sectorSize = kSector;
	uint64_t start = 0;

	bool raw(uint64_t offset, size_t size, uint8_t* out)
	{
		file.clear();
		file.seekg(std::streamoff(offset));
		file.read(reinterpret_cast<char*>(out), std::streamsize(size));
		return file.gcount() == std::streamsize(size);
	}
	bool sector(uint32_t lba, uint8_t* out)
	{
		if (sectorSize == kSector)
			return raw(start + uint64_t(lba) * kSector, kSector, out);
		uint8_t buf[kRawSector];
		return raw(start + uint64_t(lba) * kRawSector, kRawSector, buf) && userData(buf, out);
	}
};

// A CHD read through libchdr: whole hunks, then the sector inside.
struct ChdStream
{
	std::ifstream file;
	static uint64_t size(void* p)
	{
		auto& f = static_cast<ChdStream*>(p)->file;
		f.clear();
		f.seekg(0, std::ios::end);
		auto at = f.tellg();
		return at < 0 ? uint64_t(-1) : uint64_t(at);
	}
	static size_t read(void* buf, size_t size, size_t count, void* p)
	{
		auto& f = static_cast<ChdStream*>(p)->file;
		if (!size)
			return 0;
		f.read(static_cast<char*>(buf), std::streamsize(size * count));
		return size_t(f.gcount()) / size;
	}
	static int close(void*) { return 0; }
	static int seek(void* p, int64_t offset, int whence)
	{
		auto& f = static_cast<ChdStream*>(p)->file;
		f.clear();
		f.seekg(std::streamoff(offset), whence == SEEK_END ? std::ios::end : whence == SEEK_CUR ? std::ios::cur : std::ios::beg);
		return f ? 0 : -1;
	}
};

struct ChdReader
{
	ChdStream stream;
	chd_file* chd = nullptr;
	uint32_t hunkBytes = 0, unitBytes = 0;
	std::vector<uint8_t> hunk;
	int64_t hunkIndex = -1;

	~ChdReader()
	{
		if (chd)
			chd_close(chd);
	}
	bool open(const fs::path& image)
	{
		static const core_file_callbacks callbacks = { ChdStream::size, ChdStream::read, ChdStream::close, ChdStream::seek };
		stream.file.open(image, std::ios::binary);
		if (!stream.file || chd_open_core_file_callbacks(&callbacks, &stream, CHD_OPEN_READ, nullptr, &chd) != CHDERR_NONE) {
			chd = nullptr;
			return false;
		}
		const chd_header* h = chd_get_header(chd);
		hunkBytes = h->hunkbytes;
		unitBytes = h->unitbytes;
		if (!hunkBytes || (unitBytes != kSector && unitBytes != kChdCdFrame) || hunkBytes % unitBytes)
			return false;
		hunk.resize(hunkBytes);
		return true;
	}
	bool unit(uint32_t index, uint8_t* out)
	{
		const uint64_t offset = uint64_t(index) * unitBytes;
		const uint64_t h = offset / hunkBytes;
		if (int64_t(h) != hunkIndex) {
			if (chd_read(chd, uint32_t(h), hunk.data()) != CHDERR_NONE) {
				hunkIndex = -1;
				return false;
			}
			hunkIndex = int64_t(h);
		}
		std::memcpy(out, hunk.data() + offset % hunkBytes, unitBytes);
		return true;
	}
	// The first track starts at frame 0, which is where the file system is.
	bool sector(uint32_t lba, uint8_t* out)
	{
		if (unitBytes == kSector)
			return unit(lba, out);
		uint8_t frame[kChdCdFrame];
		return unit(lba, frame) && userData(frame, out);
	}
};

// The first FILE named in a .cue sheet, next to it.
fs::path cueTrackFile(const fs::path& cue)
{
	std::ifstream in(cue);
	std::string line;
	while (std::getline(in, line)) {
		const auto at = lower(line).find("file");
		if (at == std::string::npos)
			continue;
		const auto open = line.find('"', at), close = open == std::string::npos ? open : line.find('"', open + 1);
		std::string name;
		if (open != std::string::npos && close != std::string::npos)
			name = line.substr(open + 1, close - open - 1);
		else {
			const auto first = line.find_first_not_of(" \t", at + 4);
			const auto last = first == std::string::npos ? first : line.find_first_of(" \t", first);
			if (first != std::string::npos)
				name = line.substr(first, last == std::string::npos ? std::string::npos : last - first);
		}
		if (!name.empty())
			return cue.parent_path() / paths::fromUtf8(name);
	}
	return {};
}

// Finds SYSTEM.CNF (PS1, PS2) or PS3_DISC.SFB (PS3) in the root directory.
PlayStationDisc fromFileSystem(const SectorReader& read)
{
	uint8_t pvd[kSector];
	if (!read(16, pvd) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0)
		return PlayStationDisc::Unknown;
	const uint8_t* root = pvd + 156;
	const uint32_t rootLba = le32(root + 2), rootSize = le32(root + 10);
	if (!rootSize || rootSize > (1u << 20))
		return PlayStationDisc::Unknown;
	for (uint32_t done = 0; done < rootSize; done += kSector) {
		uint8_t dir[kSector];
		if (!read(rootLba + done / kSector, dir))
			return PlayStationDisc::Unknown;
		for (uint32_t at = 0; at + 33 <= kSector;) {
			const uint8_t length = dir[at];
			if (!length)
				break;  // records don't cross sectors; the rest of this one is padding
			const uint8_t nameLength = dir[at + 32];
			if (at + 33 + nameLength > kSector || length < 33 + nameLength)
				break;
			std::string name(reinterpret_cast<const char*>(dir + at + 33), nameLength);
			name = lower(name.substr(0, name.find(';')));
			if (name == "ps3_disc.sfb" && !(dir[at + 25] & 2))
				return PlayStationDisc::PS3;
			if (name == "system.cnf" && !(dir[at + 25] & 2)) {
				uint8_t cnf[kSector];
				if (!read(le32(dir + at + 2), cnf))
					return PlayStationDisc::Unknown;
				const uint32_t size = std::min<uint32_t>(le32(dir + at + 10), kSector);
				const std::string text = lower(std::string(reinterpret_cast<const char*>(cnf), size));
				if (text.find("boot2") != std::string::npos)
					return PlayStationDisc::PS2;
				if (text.find("boot") != std::string::npos)
					return PlayStationDisc::PS1;
				return PlayStationDisc::Unknown;
			}
			at += length;
		}
	}
	return PlayStationDisc::Unknown;
}

}  // namespace

PlayStationDisc playstationDiscKind(const fs::path& image)
{
	const std::string ext = lower(image.extension().string());
	if (ext == ".chd") {
		ChdReader chd;
		if (!chd.open(image))
			return PlayStationDisc::Unknown;
		return fromFileSystem([&](uint32_t lba, uint8_t* out) { return chd.sector(lba, out); });
	}

	FileReader file;
	file.file.open(ext == ".cue" ? cueTrackFile(image) : image, std::ios::binary);
	if (!file.file)
		return PlayStationDisc::Unknown;
	// A raw CD image starts every sector with the 12-byte sync pattern.
	uint8_t head[16];
	if (file.raw(0, sizeof head, head)) {
		static const uint8_t sync[12] = { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 };
		if (std::memcmp(head, sync, sizeof sync) == 0)
			file.sectorSize = kRawSector;
	}
	return fromFileSystem([&](uint32_t lba, uint8_t* out) { return file.sector(lba, out); });
}
