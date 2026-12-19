// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "paths.h"
#include <map>
#include <string>
#include <vector>

struct GameInfo {
	std::string title, developer, publisher, genre, players, description;
	int year = 0;
	bool firstRelease = false;
	bool known = false;  // matched a catalog record
};

class GameCatalog
{
  public:
	bool load(const fs::path& file);
	bool parse(const std::string& body);
	static bool needsRefresh(const fs::path& cache, const fs::path& bundled);
	// Load the newest valid snapshot and return whether a download is due.
	bool loadLocal(const fs::path& cache, const fs::path& bundled);
	// discTitle, when set (the title an Xbox disc gives itself), is tried
	// before the file name.
	GameInfo lookup(const std::string& console, const fs::path& disc, const std::string& discTitle = {}) const;

  private:
	GameInfo match(const std::string& console, const std::string& stem) const;
	std::vector<GameInfo> records_;
	std::map<std::pair<std::string, std::string>, int> names_, aliases_;
};
