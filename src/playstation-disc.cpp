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
#include <iomanip>
#include <sstream>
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

// Scarab can use additional tracks. Wyvern opens only single binary data
// tracks with no offset. Identify the first track even for unsupported layouts
// so they are not accidentally listed under another console.
fs::path cueTrackFile(const fs::path& cue, bool& supported)
{
	std::error_code ec;
	if (fs::file_size(cue, ec) > 1024 * 1024 || ec)
		return {};
	std::ifstream in(cue);
	std::string line, command, file;
	bool track = false, index = false;
	while (std::getline(in, line)) {
		if (line.compare(0, 3, "\xEF\xBB\xBF") == 0)
			line.erase(0, 3);
		std::istringstream fields(line);
		if (!(fields >> command))
			continue;
		command = lower(command);
		std::string type, number;
		if (command == "file") {
			if (!file.empty()) {
				supported = false;
				break;
			}
			if (!(fields >> std::quoted(file, '"', '\0') >> type) || file.empty() ||
			    file.find_first_of("/\\:") != file.npos || file.find('\0') != file.npos)
				return {};
			supported = supported && lower(type) == "binary" &&
				lower(paths::toUtf8(paths::fromUtf8(file).extension())) == ".bin";
		} else if (command == "track") {
			if (file.empty() || track || !(fields >> number >> type) || number != "01")
				supported = false;
			type = lower(type);
			if (type != "mode1/2048" && type != "mode1/2352" && type != "mode2/2352")
				supported = false;
			track = true;
		} else if (command == "index") {
			if (!track || index || !(fields >> number >> type) || number != "01" || type != "00:00:00")
				supported = false;
			index = true;
		} else if (command == "pregap" || command == "postgap") {
			supported = false;
		}
	}
	supported = supported && index;
	return file.empty() ? fs::path{} : cue.parent_path() / paths::fromUtf8(file);
}

PlayStationDisc bootDirective(const uint8_t* data, size_t size)
{
	std::string text(reinterpret_cast<const char*>(data), size);
	std::replace(text.begin(), text.end(), '\r', '\n');
	std::istringstream lines(text);
	std::string line;
	bool ps1 = false;
	while (std::getline(lines, line)) {
		const auto eq = line.find('=');
		if (eq == line.npos || line.find_first_not_of(" \t", eq + 1) == line.npos)
			continue;
		const auto key = line.substr(0, eq);
		const auto first = key.find_first_not_of(" \t");
		if (first == key.npos)
			continue;
		const auto name = lower(key.substr(first, key.find_last_not_of(" \t") - first + 1));
		if (name == "boot2")
			return PlayStationDisc::PS2;
		if (name == "boot")
			ps1 = true;
	}
	return ps1 ? PlayStationDisc::PS1 : PlayStationDisc::Unknown;
}

// Finds SYSTEM.CNF (PS1, PS2) or PS3_DISC.SFB (PS3) in the root directory.
PlayStationDisc fromFileSystem(const SectorReader& read)
{
	uint8_t pvd[kSector];
	if (!read(16, pvd) || pvd[0] != 1 || std::memcmp(pvd + 1, "CD001", 5) != 0)
		return PlayStationDisc::Unknown;
	const uint8_t* root = pvd + 156;
	const uint32_t rootLba = le32(root + 2), rootSize = le32(root + 10);
	if (!rootSize || rootSize > (1u << 20) || rootLba > UINT32_MAX - (rootSize - 1) / kSector)
		return PlayStationDisc::Unknown;
	for (uint32_t done = 0; done < rootSize; done += kSector) {
		uint8_t dir[kSector];
		if (!read(rootLba + done / kSector, dir))
			return PlayStationDisc::Unknown;
		const auto remaining = std::min(kSector, rootSize - done);
		for (uint32_t at = 0; at + 33 <= remaining;) {
			const uint8_t length = dir[at];
			if (!length)
				break;  // records don't cross sectors; the rest of this one is padding
			const uint8_t nameLength = dir[at + 32];
			if (at + length > remaining || length < 33 + nameLength)
				break;
			std::string name(reinterpret_cast<const char*>(dir + at + 33), nameLength);
			name = lower(name.substr(0, name.find(';')));
			if (name == "ps3_disc.sfb" && !(dir[at + 25] & 2)) {
				uint8_t marker[kSector];
				if (le32(dir + at + 10) < 4 || !read(le32(dir + at + 2), marker) || std::memcmp(marker, ".SFB", 4))
					return PlayStationDisc::Unsupported;
				return PlayStationDisc::PS3;
			}
			if (name == "system.cnf" && !(dir[at + 25] & 2)) {
				uint8_t cnf[kSector];
				if (!read(le32(dir + at + 2), cnf))
					return PlayStationDisc::Unknown;
				const uint32_t size = std::min<uint32_t>(le32(dir + at + 10), kSector);
				return bootDirective(cnf, size);
			}
			at += length;
		}
	}
	return PlayStationDisc::Unknown;
}

}  // namespace

PlayStationDisc playstationDiscKind(const fs::path& image)
{
	const std::string ext = lower(paths::toUtf8(image.extension()));
	if (ext == ".sfb") {
		if (lower(paths::toUtf8(image.filename())) != "ps3_disc.sfb")
			return PlayStationDisc::Unknown;
		char header[4];
		std::ifstream file(image, std::ios::binary);
		return file.read(header, sizeof header) && !std::memcmp(header, ".SFB", 4)
			? PlayStationDisc::PS3 : PlayStationDisc::Unsupported;
	}
	if (ext == ".chd") {
		ChdReader chd;
		if (!chd.open(image))
			return PlayStationDisc::Unknown;
		return fromFileSystem([&](uint32_t lba, uint8_t* out) { return chd.sector(lba, out); });
	}

	FileReader file;
	bool supported = true;
	file.file.open(ext == ".cue" ? cueTrackFile(image, supported) : image, std::ios::binary);
	if (!file.file)
		return PlayStationDisc::Unknown;
	// A raw CD image starts every sector with the 12-byte sync pattern.
	uint8_t head[16];
	if (file.raw(0, sizeof head, head)) {
		static const uint8_t sync[12] = { 0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0 };
		if (std::memcmp(head, sync, sizeof sync) == 0)
			file.sectorSize = kRawSector;
	}
	const auto kind = fromFileSystem([&](uint32_t lba, uint8_t* out) { return file.sector(lba, out); });
	return kind == PlayStationDisc::PS2 && !supported ? PlayStationDisc::Unsupported : kind;
}

bool matchesPlayStationDisc(std::string_view console, PlayStationDisc kind)
{
	switch (kind) {
	case PlayStationDisc::PS1: return console == "ps1";
	case PlayStationDisc::PS2: return console == "ps2";
	case PlayStationDisc::PS3: return console == "ps3";
	case PlayStationDisc::Unsupported: return false;
	case PlayStationDisc::Unknown:
		// Only PS2 and PS3 require a positive identification.
		return console != "ps2" && console != "ps3";
	}
	return false;
}
