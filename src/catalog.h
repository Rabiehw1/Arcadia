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
};

class GameCatalog
{
  public:
	void load(const fs::path& file);
	GameInfo lookup(const std::string& console, const fs::path& disc) const;

  private:
	std::vector<GameInfo> records_;
	std::map<std::pair<std::string, std::string>, int> names_, aliases_;
};
