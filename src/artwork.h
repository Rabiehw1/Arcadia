// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "paths.h"

struct Artwork {
	unsigned texture = 0;
	int width = 0, height = 0;
	void load(const fs::path& file, int maxDimension = 1024);
	void clear();
};
// Finds near-black or transparent borders (letterboxing, overscan) around an
// RGBA image: the content's left, top, right and bottom edges (exclusive).
// Never trims more than a fifth of a side, nor an image that is all border.
void trimBorders(const unsigned char* rgba, int width, int height, int& x0, int& y0, int& x1, int& y1);
std::string pickCover();
std::string pickSettingsFile();
