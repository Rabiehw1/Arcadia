// SPDX-License-Identifier: GPL-2.0-or-later
// Reads an Xbox disc image (XISO, or a full Redump-style ISO, either of them
// possibly compressed as a DVD CHD) far enough to
// find default.xbe and pull out its certificate title and title image.
//
// Formats, from public documentation:
//  - XDVDFS: xboxdevwiki.net/XDVDFS, and the extract-xiso README.
//  - XBE header, certificate and section headers: xboxdevwiki.net/Xbe
//    (after Caustik's "XBE File Format" notes).
//  - XPR0 texture bundle and the NV2A texture format word:
//    xboxdevwiki.net/XPR and xboxdevwiki.net/NV2A/Texture_formats.
//  - DXT1/3/5 blocks: the S3TC specification (EXT_texture_compression_s3tc).
// Only the title image resource is decoded; no executable section is read.
#pragma once
#include "paths.h"
#include <cstdint>
#include <functional>
#include <string>
#include <vector>

struct XboxTitle
{
	uint32_t titleId = 0;
	std::string name;           // UTF-8, from the certificate
	int width = 0, height = 0;  // title image, 0 if none
	std::vector<uint8_t> rgba;
};

// Which Xbox a disc image is for, so a folder holding both consoles' games
// lists each under the right one.
enum class XboxDisc { Unknown, Xbox, Xbox360 };

namespace xbe
{
// Reads default.xbe from a disc image. False if it is not an Xbox disc.
bool readDisc(const fs::path& image, XboxTitle& out);
// Whether a disc image holds an original Xbox or an Xbox 360 game, from its
// XDVDFS partition and root directory.
XboxDisc discKind(const fs::path& image);
// Reads bytes of the XBE file at an offset. False if out of range.
using Reader = std::function<bool(uint64_t offset, size_t size, uint8_t* out)>;
// Parses an XBE through a reader. Exposed for tests.
bool parse(const Reader& read, uint64_t fileSize, XboxTitle& out);
// Decodes an XPR0 bundle holding one texture. False if unsupported.
bool decodeXpr(const uint8_t* data, size_t size, int& width, int& height, std::vector<uint8_t>& rgba);
// Writes 32-bit BMP (top-down) so the image loader can show it.
bool writeBmp(const fs::path& file, int width, int height, const std::vector<uint8_t>& rgba);
std::string titleIdText(uint32_t id);
}
