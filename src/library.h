// SPDX-License-Identifier: GPL-2.0-or-later
// Game folders per console (arcadia.json) and the games found in them.
#pragma once
#include "console.h"
#include "paths.h"
#include <cstdint>
#include <map>
#include <string>
#include <vector>

struct Game
{
	std::string title;   // file name without extension
	fs::path path;
	uint64_t size = 0;
};

class Library
{
public:
	void load();
	std::string cover(const std::string& game) const;
	void setCover(const std::string& game, const std::string& image);
	std::string thumbnail(const std::string& game) const;
	void setThumbnail(const std::string& game, const std::string& image);
	bool save() const;

	const std::vector<std::string>& folders(const std::string& consoleId) const;
	void addFolder(const std::string& consoleId, const std::string& folder);
	void removeFolder(const std::string& consoleId, size_t index);

	// Looks through the console's folders (and two levels of subfolders).
	std::vector<Game> scan(const Console& c) const;

	std::string lastGame(const std::string& consoleId) const;
	void setLastGame(const std::string& consoleId, const std::string& path);

private:
	std::map<std::string, std::vector<std::string>> folders_;
	std::map<std::string, std::string> covers_;
	std::map<std::string, std::string> thumbnails_;
	std::map<std::string, std::string> lastGame_;
};
