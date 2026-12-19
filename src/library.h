// SPDX-License-Identifier: GPL-2.0-or-later
// Game folders per console (arcadia.json) and the games found in them.
#pragma once
#include "console.h"
#include "catalog.h"
#include "paths.h"
#include <cstdint>
#include <map>
#include <set>
#include <string>
#include <vector>

struct Game
{
	std::string title;   // file name without extension
	fs::path path;
	uint64_t size = 0;
	GameInfo info;
	// Xbox discs: the certificate's title ID ("4D530004"), the title image
	// extracted from default.xbe, and other files of the same title that
	// were folded into this entry.
	std::string titleId;
	std::string discTitle;
	std::string titleImage;
	// Box art and title screen downloaded from libretro-thumbnails, if any.
	std::string boxart;
	std::string titleScreen;
	std::vector<fs::path> otherCopies;
};

class Library
{
public:
	void load();
	bool metadataDue() const { return metadataDue_; }
	void setCatalog(GameCatalog catalog) { catalog_ = std::move(catalog); metadataDue_ = false; }
	void refreshInfo(const std::string& id, Game& game) const {
		game.info = catalog_.lookup(id, game.path, game.discTitle);
	}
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
	int64_t lastPlayed(const std::string& path) const;
	bool bookmarked(const std::string& path) const { return bookmarks_.count(path) != 0; }
	bool hasBookmarks() const { return !bookmarks_.empty(); }
	bool setBookmarked(const std::string& path, bool value);
	int sortOrder() const { return sortOrder_; }
	bool gridView() const { return grid_; }
	bool downloadCovers() const { return downloadCovers_; }
	void setDownloadCovers(bool value);
	void setView(int sort, bool grid);

private:
	struct DiscTitle {
		uint64_t size = 0;
		int64_t modified = 0;
		std::string id, name, image;
	};
	const DiscTitle& discTitle(const fs::path& disc, uint64_t size) const;
	void saveDiscTitles() const;

	GameCatalog catalog_;
	bool metadataDue_ = true;
	mutable std::map<std::string, DiscTitle> discTitles_;
	mutable bool discTitlesDirty_ = false;
	std::map<std::string, int64_t> played_;
	std::set<std::string> bookmarks_;
	int sortOrder_ = 0;
	bool grid_ = false;
	bool downloadCovers_ = true;
	std::map<std::string, std::vector<std::string>> folders_;
	std::map<std::string, std::string> covers_;
	std::map<std::string, std::string> thumbnails_;
	std::map<std::string, std::string> lastGame_;
};
