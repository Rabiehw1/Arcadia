// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <string>

// Wii U games in a library folder: an extracted game is a folder with code/, content/ and
// meta/ inside, and Espresso starts it from its code/<name>.rpx. Arcadia lists the folder
// once, by that program, under the title in meta/meta.xml.
namespace wiiu {

// The game folder of an .rpx in an extracted game's code/ folder, or an empty path for a
// loose .rpx (homebrew).
std::filesystem::path gameFolder(const std::filesystem::path& rpx);

// Whether this .rpx is the one the game starts: the program named in code/cos.xml, or any
// .rpx when the game has no cos.xml. Every loose .rpx is listed.
bool isStartProgram(const std::filesystem::path& rpx);

// The English title in meta/meta.xml (longname_en, on one line), or an empty string.
std::string metaTitle(const std::filesystem::path& folder);

} // namespace wiiu
