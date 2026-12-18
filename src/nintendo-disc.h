// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>

// Which console a GameCube or Wii game file is for, read from its own header,
// so a folder holding both consoles' games lists each under the right one.
enum class NintendoDisc { Unknown, GameCube, Wii };

NintendoDisc nintendoDiscKind(const std::filesystem::path& file);
