// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <string_view>

// Which PlayStation a disc image is for, read from the disc itself, so a folder
// holding PS1 and PS2 games lists each under the right console, and a PS2 .iso
// isn't taken for an Xbox disc.
//
// Both consoles' discs are ISO 9660 (ECMA-119) with a SYSTEM.CNF in the root
// directory. A PS2 disc's SYSTEM.CNF names its program with "BOOT2", a PS1
// disc's with "BOOT". Images may be 2048-byte sectors (.iso), raw 2352-byte CD
// sectors (.bin, through a .cue) or a CHD (CD or DVD, chdman createcd/createdvd).
enum class PlayStationDisc { Unknown, PS1, PS2, UnsupportedPS2 };

bool matchesPlayStationDisc(std::string_view console, PlayStationDisc kind);

PlayStationDisc playstationDiscKind(const std::filesystem::path& image);
