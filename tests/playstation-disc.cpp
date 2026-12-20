// SPDX-License-Identifier: GPL-2.0-or-later
// Builds small ISO 9660 disc images, as 2048-byte sectors and as raw CD sectors
// behind a .cue, and checks each is read as the PlayStation it claims to be.
#include "../src/playstation-disc.h"
#include <cstdint>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;

static void check(bool ok, const std::string& what)
{
	if (!ok) {
		std::cerr << "FAIL: " << what << "\n";
		++failures;
	}
}

static void put32both(uint8_t* p, uint32_t v)
{
	for (int i = 0; i < 4; ++i) {
		p[i] = uint8_t(v >> (8 * i));       // little-endian
		p[7 - i] = uint8_t(v >> (8 * i));   // then big-endian
	}
}

// A directory record: length, extent, size, flags and name.
static size_t record(uint8_t* p, uint32_t lba, uint32_t size, bool directory, const std::string& name)
{
	const size_t length = 33 + name.size() + (name.size() % 2 == 0 ? 1 : 0);
	std::memset(p, 0, length);
	p[0] = uint8_t(length);
	put32both(p + 2, lba);
	put32both(p + 10, size);
	p[25] = directory ? 2 : 0;
	p[32] = uint8_t(name.size());
	std::memcpy(p + 33, name.data(), name.size());
	return length;
}

// 20 user sectors: the volume descriptor at 16, the root directory at 18, SYSTEM.CNF at 19
// (or, for a PS3 disc, PS3_DISC.SFB).
static std::vector<uint8_t> isoSectors(const std::string& systemCnf, bool withCnf = true, bool ps3 = false)
{
	std::vector<uint8_t> disc(20 * 2048, 0);
	uint8_t* pvd = &disc[16 * 2048];
	pvd[0] = 1;
	std::memcpy(pvd + 1, "CD001", 5);
	pvd[6] = 1;
	record(pvd + 156, 18, 2048, true, std::string(1, '\0'));
	uint8_t* dir = &disc[18 * 2048];
	size_t at = record(dir, 18, 2048, true, std::string(1, '\0'));
	at += record(dir + at, 18, 2048, true, std::string(1, '\1'));
	at += record(dir + at, 30, 100, false, "README.TXT;1");
	if (withCnf)
		record(dir + at, 19, uint32_t(systemCnf.size()), false, ps3 ? "PS3_DISC.SFB;1" : "SYSTEM.CNF;1");
	std::memcpy(&disc[19 * 2048], systemCnf.data(), systemCnf.size());
	return disc;
}

// The same sectors as raw Mode 2 Form 1 CD sectors: sync, header, subheader, data.
static std::vector<uint8_t> rawSectors(const std::vector<uint8_t>& iso)
{
	std::vector<uint8_t> raw;
	for (size_t s = 0; s < iso.size() / 2048; ++s) {
		uint8_t sector[2352] = {};
		sector[0] = 0;
		std::memset(sector + 1, 0xFF, 10);
		sector[15] = 2;
		std::memcpy(sector + 24, &iso[s * 2048], 2048);
		raw.insert(raw.end(), sector, sector + sizeof sector);
	}
	return raw;
}

// A minimal uncompressed v5 CHD with one 2048-byte sector per hunk.
static std::vector<uint8_t> dvdChd(const std::vector<uint8_t>& sectors)
{
	std::vector<uint8_t> data(2048 + sectors.size());
	auto put = [&](size_t at, uint32_t n) {
		for (int i = 0; i < 4; ++i)
			data[at + 3 - i] = uint8_t(n >> (8 * i));
	};
	std::memcpy(data.data(), "MComprHD", 8);
	put(8, 124);
	put(12, 5);
	put(36, uint32_t(sectors.size()));
	put(44, 124);
	put(56, 2048);
	put(60, 2048);
	for (size_t i = 0; i < sectors.size() / 2048; ++i)
		put(124 + 4 * i, uint32_t(i + 1));
	std::memcpy(data.data() + 2048, sectors.data(), sectors.size());
	return data;
}

static void write(const fs::path& file, const std::vector<uint8_t>& data)
{
	std::ofstream out(file, std::ios::binary);
	out.write(reinterpret_cast<const char*>(data.data()), std::streamsize(data.size()));
}

int main()
{
	const fs::path dir = fs::temp_directory_path() / "arcadia-playstation-disc-test";
	fs::remove_all(dir);
	fs::create_directories(dir);

	const std::string ps2 = "BOOT2 = cdrom0:\\SLUS_203.12;1\r\nVER = 1.00\r\nVMODE = NTSC\r\n";
	const std::string ps1 = "BOOT = cdrom:\\SLUS_007.10;1\r\nTCB = 4\r\nEVENT = 16\r\n";

	write(dir / "ps2.iso", isoSectors(ps2));
	check(playstationDiscKind(dir / "ps2.iso") == PlayStationDisc::PS2, "PS2 .iso");

	write(dir / "ps2.chd", dvdChd(isoSectors(ps2)));
	const auto chd = playstationDiscKind(dir / "ps2.chd");
	check(chd == PlayStationDisc::PS2, "PS2 DVD CHD");

	write(dir / "ps1.iso", isoSectors(ps1));
	check(playstationDiscKind(dir / "ps1.iso") == PlayStationDisc::PS1, "PS1 .iso");

	write(dir / "Game (Track 1).bin", rawSectors(isoSectors(ps2)));
	std::ofstream(dir / "ps2.cue") << "FILE \"Game (Track 1).bin\" BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n";
	check(playstationDiscKind(dir / "ps2.cue") == PlayStationDisc::PS2, "PS2 .cue with a raw .bin");

	write(dir / "ps1.bin", rawSectors(isoSectors(ps1)));
	std::ofstream(dir / "ps1.cue") << "FILE ps1.bin BINARY\n  TRACK 01 MODE2/2352\n    INDEX 01 00:00:00\n";
	check(playstationDiscKind(dir / "ps1.cue") == PlayStationDisc::PS1, "PS1 .cue, unquoted file name");

	write(dir / "ps3.iso", isoSectors(".SFB", true, true));
	const auto ps3 = playstationDiscKind(dir / "ps3.iso");
	check(ps3 == PlayStationDisc::PS3, "PS3 .iso");
	for (const auto *bad : {".SF", "TEST"}) {
		write(dir / "bad.iso", isoSectors(bad, true, true));
		check(playstationDiscKind(dir / "bad.iso") == PlayStationDisc::Unsupported, "invalid PS3 ISO marker");
		std::ofstream(dir / "PS3_DISC.SFB", std::ios::binary) << bad;
		check(playstationDiscKind(dir / "PS3_DISC.SFB") == PlayStationDisc::Unsupported, "invalid PS3 folder marker");
	}
	std::ofstream(dir / "ps3_disc.sfb", std::ios::binary) << ".SFB";
	check(playstationDiscKind(dir / "ps3_disc.sfb") == PlayStationDisc::PS3, "PS3 folder marker");
	std::ofstream(dir / "other.sfb", std::ios::binary) << ".SFB";
	check(playstationDiscKind(dir / "other.sfb") != PlayStationDisc::PS3, "unrelated SFB file");

	write(dir / "tricky.iso", isoSectors(" ; BOOT2 = fake\r\nBOOT = cdrom:\\BOOT2.EXE;1\r\n"));
	check(playstationDiscKind(dir / "tricky.iso") == PlayStationDisc::PS1, "PS1 filename containing BOOT2");
	write(dir / "tricky.iso", isoSectors(" # BOOT = comment\n\tBoOt2 \t = cdrom0:\\TITLE;1\n"));
	check(playstationDiscKind(dir / "tricky.iso") == PlayStationDisc::PS2, "mixed case and whitespace");
	write(dir / "tricky.iso", isoSectors("REBOOT2 = ignored\r\n# BOOT2 = comment\r\n"));
	check(playstationDiscKind(dir / "tricky.iso") == PlayStationDisc::Unknown, "exact boot directive");
	std::ofstream(dir / "ps2.cue", std::ios::app) << "  TRACK 02 AUDIO\n";
	check(playstationDiscKind(dir / "ps2.cue") == PlayStationDisc::Unsupported, "unsupported multi-track PS2");
	std::ofstream(dir / "ps2.cue") << "REM FILE \"missing.bin\"\nfile \"Game (Track 1).bin\" binary\n  track 01 mode2/2352\n    index 01 00:02:00\n";
	check(playstationDiscKind(dir / "ps2.cue") == PlayStationDisc::Unsupported, "CUE comment and nonzero index");
	std::ofstream(dir / "ps1.cue", std::ios::app) << "  TRACK 02 AUDIO\n";
	check(playstationDiscKind(dir / "ps1.cue") == PlayStationDisc::PS1, "retain multi-track PS1");
	for (std::string id : {"xbox", "xbox360", "dreamcast", "saturn", "ps1", "ps2", "ps3", "gamecube", "wii", "n64"}) {
		check(matchesPlayStationDisc(id, ps3) == (id == "ps3"), id + " PS3 isolation");
		check(matchesPlayStationDisc(id, chd) == (id == "ps2"), id + " PS2 isolation");
		check(matchesPlayStationDisc(id, PlayStationDisc::PS1) == (id == "ps1"), id + " PS1 isolation");
		check(!matchesPlayStationDisc(id, PlayStationDisc::Unsupported), id + " unsupported sheet");
		check(matchesPlayStationDisc(id, PlayStationDisc::Unknown) == (id != "ps2" && id != "ps3"), id + " unknown disc");
	}

	write(dir / "nocnf.iso", isoSectors(ps2, false));
	check(playstationDiscKind(dir / "nocnf.iso") == PlayStationDisc::Unknown, "no SYSTEM.CNF");

	write(dir / "xbox.iso", std::vector<uint8_t>(40 * 2048, 0x5A));
	check(playstationDiscKind(dir / "xbox.iso") == PlayStationDisc::Unknown, "not ISO 9660");

	std::ofstream(dir / "missing.cue") << "FILE \"nowhere.bin\" BINARY\n";
	check(playstationDiscKind(dir / "missing.cue") == PlayStationDisc::Unknown, "missing track file");
	check(playstationDiscKind(dir / "absent.iso") == PlayStationDisc::Unknown, "missing image");

	fs::remove_all(dir);
	if (failures)
		return 1;
	std::cout << "playstation disc: all checks passed\n";
	return 0;
}
