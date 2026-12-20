// SPDX-License-Identifier: GPL-2.0-or-later
// A console Arcadia can run, read from consoles/<id>.json next to arcadia.exe.
// The format is described in README.md, "Console descriptions".
#pragma once
#include "console-settings.h"
#include <map>
#include <string>
#include <vector>

struct Console
{
	std::string id;          // "xbox"
	std::string name;        // "Xbox"
	std::string emulator;    // "Coppermine"
	std::string repo;        // "Rabiehw1/Original-Xbox"
	std::string package;     // manifest asset key, "windows-x86_64"
	// Manifest asset key of a faster build for processors with AVX2
	// ("windows-x86_64-avx2"); empty for none.
	std::string packageAvx2;
	std::string exe;         // "coppermine.exe"
	std::vector<std::string> extensions;  // lower case, with dot
	std::vector<std::string> args;        // always passed
	std::vector<std::string> tvFullscreenArgs; // transient flags for a game on the TV
	std::vector<std::string> gameArgs;    // added when a game is chosen
	// Files written into the console's data folder if they don't exist yet
	// (for example default settings).
	std::map<std::string, std::string> initialFiles;
	std::string description;
	// libretro-thumbnails system folder ("Microsoft - Xbox"); empty for none.
	std::string thumbnails;
	// Releases carry manifest.json.sig, checked against Arcadia's trusted keys
	// (release-signature.h). Set for Arcadia's own updates.
	bool signedReleases = false;
	bool requireSignature = false; // Machine-wide installers never accept legacy unsigned packages.
	// Optional "settings" block; settings.present is false without one, and the
	// console then has no emulator configuration in Arcadia.
	ConsoleSettings settings;
};

// Loads every consoles/*.json; problems go to errors (one line each).
std::vector<Console> loadConsoles(std::vector<std::string>& errors);

// Replaces {data}, {logs}, {game} and {install} in a template argument.
std::string expandArg(const std::string& tmpl, const std::map<std::string, std::string>& vars);
