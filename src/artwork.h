// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "paths.h"

struct Artwork {
	unsigned texture = 0;
	int width = 0, height = 0;
	void load(const fs::path& file, int maxDimension = 1024);
	void clear();
};
std::string pickCover();
std::string pickSettingsFile();
