// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <string_view>

// Which PlayStation a disc image is for, read from the disc itself, so a folder
// holding PS1, PS2 and PS3 games lists each under the right console, and a
// PlayStation .iso isn't taken for an Xbox disc.
//
// PS1 and PS2 discs are ISO 9660 (ECMA-119) with a SYSTEM.CNF in the root
// directory. A PS2 disc's SYSTEM.CNF names its program with "BOOT2", a PS1
// disc's with "BOOT". Images may be 2048-byte sectors (.iso), raw 2352-byte CD
// sectors (.bin, through a .cue) or a CHD (CD or DVD, chdman createcd/createdvd).
// A PS3 disc image (.iso of a decrypted Blu-ray) is ISO 9660 with PS3_DISC.SFB in
// the root directory. Both images and folders require Kraken's .SFB signature.
enum class PlayStationDisc { Unknown, PS1, PS2, PS3, Unsupported };

bool matchesPlayStationDisc(std::string_view console, PlayStationDisc kind);

PlayStationDisc playstationDiscKind(const std::filesystem::path& image);
