// SPDX-License-Identifier: GPL-2.0-or-later
// Installing, updating and rolling back a console's emulator from its GitHub
// releases. Each install goes into its own folder; the previous one is kept
// for rollback (consoles/<id>/state.json).
#pragma once
#include "console.h"
#include "paths.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <optional>
#include <string>

struct Installed
{
	std::string tag;
	std::string id;     // install-<id> folder
};

struct InstallState
{
	std::optional<Installed> current;
	std::optional<Installed> previous;
};

struct Release
{
	std::string tag;
	std::string version;
	std::string assetName;
	std::string assetUrl;
	uint64_t assetSize = 0;
	std::string assetSha256;
};

InstallState loadState(const Console& c);
fs::path installDir(const Console& c, const Installed& i);

// Reads the latest release's manifest.json. Network access.
bool latestRelease(const Console& c, Release& out, std::string& error);

// Downloads, verifies and unpacks a release, then makes it current.
// The old current becomes previous; the old previous is deleted.
using InstallProgress = std::function<void(const std::string& step, float fraction)>;
bool installRelease(const Console& c, const Release& r, const InstallProgress& progress,
		const std::atomic<bool>& cancel, std::string& error);

// Swaps current and previous.
bool rollBack(const Console& c, std::string& error);

bool installLauncher(const Console& launcher, const Release& release, const InstallProgress& progress,
                     const std::atomic<bool>& cancel, std::string& error);
