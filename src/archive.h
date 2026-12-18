// SPDX-License-Identifier: GPL-2.0-or-later
// Unpacking downloaded packages.
#pragma once
#include <cstdint>
#include <filesystem>
#include <string>

struct ArchiveLimits
{
	uint64_t maxExpanded = 0;   // all files together, as unpacked
	uint32_t maxEntries = 0;
};

// Unpacks zip into dir. Before anything is written, every entry's path is
// checked (none may land outside dir) and the entry count and total
// unpacked size are checked against limits. Returns false with error on any
// problem; dir may then hold a partial unpack and is the caller's to remove.
bool unzipChecked(const std::filesystem::path& zip, const std::filesystem::path& dir,
		const ArchiveLimits& limits, std::string& error);
