// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "paths.h"
#include <map>
#include <string>
#include <vector>

struct GameInfo {
	std::string title, developer, publisher, genre, players, description, releaseDate;
	int year = 0;
	bool firstRelease = false;
	bool known = false;  // matched a catalog record
};

class GameCatalog
{
  public:
	void load(const fs::path& file);
	// discTitle, when set (the title an Xbox disc gives itself), is tried
	// before the file name.
	GameInfo lookup(const std::string& console, const fs::path& disc, const std::string& discTitle = {}) const;

  private:
	void addRecords(const fs::path& file, bool supplemental);
	GameInfo match(const std::string& console, const std::string& stem) const;
	std::vector<GameInfo> records_;
	std::map<std::pair<std::string, std::string>, int> names_, aliases_;
};
