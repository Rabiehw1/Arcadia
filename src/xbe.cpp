// SPDX-License-Identifier: GPL-2.0-or-later
// See xbe.h for the public sources each layout comes from.
#include "xbe.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <memory>
#include <set>

#include <libchdr/chd.h>

namespace xbe
{

static uint16_t get16(const uint8_t* p) { return uint16_t(p[0] | p[1] << 8); }
static uint32_t get32(const uint8_t* p)
{
	return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24;
}

std::string titleIdText(uint32_t id)
{
	char text[9];
	std::snprintf(text, sizeof text, "%08X", id);
	return text;
}

static std::string utf16ToUtf8(const uint8_t* p, size_t units)
{
	std::string out;
	for (size_t i = 0; i < units; i++) {
		uint32_t c = get16(p + 2 * i);
		if (!c) break;
		if (c >= 0xD800 && c < 0xDC00 && i + 1 < units) {
			uint32_t lo = get16(p + 2 * (i + 1));
			if (lo >= 0xDC00 && lo < 0xE000) {
				c = 0x10000 + ((c - 0xD800) << 10) + (lo - 0xDC00);
				i++;
			}
		}
		if (c < 0x80) out += char(c);
		else if (c < 0x800) {
			out += char(0xC0 | c >> 6);
			out += char(0x80 | (c & 63));
		} else if (c < 0x10000) {
			out += char(0xE0 | c >> 12);
			out += char(0x80 | (c >> 6 & 63));
			out += char(0x80 | (c & 63));
		} else {
			out += char(0xF0 | c >> 18);
			out += char(0x80 | (c >> 12 & 63));
			out += char(0x80 | (c >> 6 & 63));
			out += char(0x80 | (c & 63));
		}
	}
	while (!out.empty() && (out.back() == ' ' || out.back() == '\t'))
		out.pop_back();
	return out;
}

// ---------------------------------------------------------------- XPR0

static void rgb565(uint16_t c, uint8_t* out)
{
	out[0] = uint8_t(((c >> 11) & 31) * 255 / 31);
	out[1] = uint8_t(((c >> 5) & 63) * 255 / 63);
	out[2] = uint8_t((c & 31) * 255 / 31);
}

// One 4x4 colour block. DXT1 blocks with c0 <= c1 have a transparent colour;
// DXT3/5 colour blocks always use four colours.
static void colorBlock(const uint8_t* b, uint8_t px[16][4], bool dxt1)
{
	uint16_t c0 = get16(b), c1 = get16(b + 2);
	uint8_t c[4][4];
	rgb565(c0, c[0]);
	rgb565(c1, c[1]);
	c[0][3] = c[1][3] = 255;
	if (c0 > c1 || !dxt1) {
		for (int k = 0; k < 3; k++) {
			c[2][k] = uint8_t((2 * c[0][k] + c[1][k]) / 3);
			c[3][k] = uint8_t((c[0][k] + 2 * c[1][k]) / 3);
		}
		c[2][3] = c[3][3] = 255;
	} else {
		for (int k = 0; k < 3; k++) {
			c[2][k] = uint8_t((c[0][k] + c[1][k]) / 2);
			c[3][k] = 0;
		}
		c[2][3] = 255;
		c[3][3] = 0;
	}
	uint32_t idx = get32(b + 4);
	for (int i = 0; i < 16; i++)
		std::memcpy(px[i], c[(idx >> (2 * i)) & 3], 4);
}

// Swizzled textures interleave the bits of x and y (x in the even bits).
static uint32_t swizzle(uint32_t x, uint32_t y, uint32_t w, uint32_t h)
{
	uint32_t s = 0, bit = 0;
	for (uint32_t m = 1; m < w || m < h; m <<= 1) {
		if (m < w) s |= (x & m ? 1u : 0u) << bit++;
		if (m < h) s |= (y & m ? 1u : 0u) << bit++;
	}
	return s;
}

bool decodeXpr(const uint8_t* data, size_t size, int& width, int& height, std::vector<uint8_t>& rgba)
{
	if (size < 32 || std::memcmp(data, "XPR0", 4) != 0)
		return false;
	const uint32_t headerSize = get32(data + 8);
	const uint32_t format = get32(data + 12 + 12);
	const uint32_t fmt = (format >> 8) & 0xff;
	const uint32_t w = 1u << ((format >> 20) & 15), h = 1u << ((format >> 24) & 15);
	if (w > 1024 || h > 1024 || headerSize >= size)
		return false;
	const uint8_t* p = data + headerSize;
	const size_t avail = size - headerSize;
	std::vector<uint8_t> out(size_t(w) * h * 4);

	if (fmt == 0x0C || fmt == 0x0E || fmt == 0x0F) {  // DXT1, DXT3, DXT5
		const size_t bsize = fmt == 0x0C ? 8 : 16;
		if (w < 4 || h < 4 || avail < size_t(w / 4) * (h / 4) * bsize)
			return false;
		for (uint32_t by = 0; by < h / 4; by++)
			for (uint32_t bx = 0; bx < w / 4; bx++) {
				const uint8_t* b = p + (by * (w / 4) + bx) * bsize;
				uint8_t px[16][4];
				colorBlock(b + (bsize == 16 ? 8 : 0), px, fmt == 0x0C);
				if (fmt == 0x0E) {  // explicit 4-bit alpha
					for (int i = 0; i < 16; i++)
						px[i][3] = uint8_t(((b[i / 2] >> (4 * (i & 1))) & 15) * 17);
				} else if (fmt == 0x0F) {  // interpolated alpha
					uint8_t a[8] = { b[0], b[1] };
					for (int k = 2; k < 8; k++)
						a[k] = uint8_t(b[0] > b[1] ? ((8 - k) * b[0] + (k - 1) * b[1]) / 7
									   : k < 6     ? ((6 - k) * b[0] + (k - 1) * b[1]) / 5
									   : k == 6    ? 0
												   : 255);
					uint64_t bits = 0;
					for (int k = 0; k < 6; k++)
						bits |= uint64_t(b[2 + k]) << (8 * k);
					for (int i = 0; i < 16; i++)
						px[i][3] = a[(bits >> (3 * i)) & 7];
				}
				for (int i = 0; i < 16; i++) {
					uint32_t x = bx * 4 + (i & 3), y = by * 4 + i / 4;
					std::memcpy(&out[(size_t(y) * w + x) * 4], px[i], 4);
				}
			}
	} else if ((fmt == 0x06 || fmt == 0x07) && avail >= size_t(w) * h * 4) {
		// Swizzled A8R8G8B8 / X8R8G8B8, stored B G R A
		for (uint32_t y = 0; y < h; y++)
			for (uint32_t x = 0; x < w; x++) {
				const uint8_t* s = p + size_t(swizzle(x, y, w, h)) * 4;
				uint8_t* d = &out[(size_t(y) * w + x) * 4];
				d[0] = s[2];
				d[1] = s[1];
				d[2] = s[0];
				d[3] = fmt == 0x07 ? 255 : s[3];
			}
	} else if (fmt == 0x05 && avail >= size_t(w) * h * 2) {
		// Swizzled R5G6B5
		for (uint32_t y = 0; y < h; y++)
			for (uint32_t x = 0; x < w; x++) {
				uint8_t* d = &out[(size_t(y) * w + x) * 4];
				rgb565(get16(p + size_t(swizzle(x, y, w, h)) * 2), d);
				d[3] = 255;
			}
	} else
		return false;
	width = int(w);
	height = int(h);
	rgba = std::move(out);
	return true;
}

// ---------------------------------------------------------------- XBE

bool parse(const Reader& read, uint64_t fileSize, XboxTitle& out)
{
	uint8_t head[0x124];
	if (fileSize < sizeof head || !read(0, sizeof head, head) || std::memcmp(head, "XBEH", 4) != 0)
		return false;
	const uint32_t base = get32(head + 0x104);
	const uint32_t headersSize = get32(head + 0x108);
	if (headersSize < sizeof head || headersSize > (4u << 20) || headersSize > fileSize)
		return false;
	std::vector<uint8_t> h(headersSize);
	if (!read(0, h.size(), h.data()))
		return false;
	// Header fields hold virtual addresses; the headers load at the base.
	auto at = [&](uint32_t address, size_t need) -> const uint8_t* {
		if (address < base || address - base > h.size() || h.size() - (address - base) < need)
			return nullptr;
		return h.data() + (address - base);
	};

	const uint8_t* cert = at(get32(h.data() + 0x118), 0x0C + 80);
	if (!cert)
		return false;
	out.titleId = get32(cert + 0x08);
	out.name = utf16ToUtf8(cert + 0x0C, 40);

	const uint32_t sections = std::min<uint32_t>(get32(h.data() + 0x11C), 1024);
	const uint32_t sectionsAddress = get32(h.data() + 0x120);
	for (uint32_t i = 0; i < sections; i++) {
		const uint8_t* s = at(sectionsAddress + i * 0x38, 0x38);
		if (!s)
			break;
		const uint8_t* name = at(get32(s + 0x14), 10);
		if (!name || std::memcmp(name, "$$XTIMAGE", 10) != 0)
			continue;
		const uint32_t raw = get32(s + 0x0C), rawSize = get32(s + 0x10);
		if (rawSize < 32 || rawSize > (1u << 20) || raw > fileSize || fileSize - raw < rawSize)
			break;
		std::vector<uint8_t> image(rawSize);
		if (read(raw, image.size(), image.data()))
			decodeXpr(image.data(), image.size(), out.width, out.height, out.rgba);
		break;
	}
	return true;
}

// ---------------------------------------------------------------- XDVDFS

static const char kMedia[] = "MICROSOFT*XBOX*MEDIA";
static const uint64_t kSector = 2048;

// ---------------------------------------------------------------- CHD

// A DVD CHD (chdman createdvd) holds the disc's 2048-byte sectors in
// compressed hunks; libchdr reads the .chd through this stream.
namespace
{
struct ChdStream
{
	std::ifstream file;
	static uint64_t size(void* p)
	{
		auto& f = static_cast<ChdStream*>(p)->file;
		f.clear();
		f.seekg(0, std::ios::end);
		auto at = f.tellg();
		return at < 0 ? uint64_t(-1) : uint64_t(at);
	}
	static size_t read(void* buf, size_t size, size_t count, void* p)
	{
		auto& f = static_cast<ChdStream*>(p)->file;
		if (!size)
			return 0;
		f.read(static_cast<char*>(buf), std::streamsize(size * count));
		return size_t(f.gcount()) / size;
	}
	static int close(void*) { return 0; }
	static int seek(void* p, int64_t offset, int whence)
	{
		auto& f = static_cast<ChdStream*>(p)->file;
		f.clear();
		f.seekg(std::streamoff(offset), whence == SEEK_END ? std::ios::end : whence == SEEK_CUR ? std::ios::cur : std::ios::beg);
		return f ? 0 : -1;
	}
};

struct ChdDisc
{
	ChdStream stream;
	chd_file* chd = nullptr;
	uint32_t hunkBytes = 0;
	uint64_t size = 0;
	std::vector<uint8_t> hunk;
	int64_t hunkIndex = -1;

	~ChdDisc()
	{
		if (chd)
			chd_close(chd);
	}
	bool open(const fs::path& image)
	{
		static const core_file_callbacks callbacks = { ChdStream::size, ChdStream::read, ChdStream::close, ChdStream::seek };
		stream.file.open(image, std::ios::binary);
		if (!stream.file || chd_open_core_file_callbacks(&callbacks, &stream, CHD_OPEN_READ, nullptr, &chd) != CHDERR_NONE) {
			chd = nullptr;
			return false;
		}
		const chd_header* h = chd_get_header(chd);
		if (!h->hunkbytes || h->hunkbytes % kSector || (h->unitbytes && h->unitbytes != kSector))
			return false;  // a CD image, not an Xbox DVD
		hunkBytes = h->hunkbytes;
		size = h->logicalbytes;
		hunk.resize(hunkBytes);
		return true;
	}
	bool read(uint64_t offset, size_t length, uint8_t* dst)
	{
		if (offset > size || size - offset < length)
			return false;
		while (length) {
			const uint64_t index = offset / hunkBytes;
			const uint32_t within = uint32_t(offset % hunkBytes);
			if (int64_t(index) != hunkIndex) {
				if (chd_read(chd, uint32_t(index), hunk.data()) != CHDERR_NONE) {
					hunkIndex = -1;
					return false;
				}
				hunkIndex = int64_t(index);
			}
			const size_t part = std::min<size_t>(length, hunkBytes - within);
			std::memcpy(dst, hunk.data() + within, part);
			dst += part;
			offset += part;
			length -= part;
		}
		return true;
	}
};
}

namespace
{
// An open disc image, plain or CHD, and where its game partition starts.
struct Disc
{
	std::ifstream file;
	std::unique_ptr<ChdDisc> chd;
	uint64_t partition = 0;
	uint8_t volume[28] = {};

	bool read(uint64_t offset, size_t size, uint8_t* dst)
	{
		if (chd)
			return chd->read(offset, size, dst);
		file.clear();
		file.seekg(std::streamoff(offset));
		return file.read(reinterpret_cast<char*>(dst), std::streamsize(size)) && size_t(file.gcount()) == size;
	}
};

bool openDisc(const fs::path& image, Disc& disc)
{
	disc.file.open(image, std::ios::binary);
	if (!disc.file)
		return false;
	char magic[8] = {};
	disc.file.read(magic, sizeof magic);
	if (disc.file.gcount() == sizeof magic && std::memcmp(magic, "MComprHD", sizeof magic) == 0) {
		disc.chd = std::make_unique<ChdDisc>();
		if (!disc.chd->open(image))
			return false;
	}
	// A plain XISO starts with the game partition. Full disc images carry a
	// video partition first; the game partition starts at a fixed offset per
	// disc generation (XGD1, XGD2, XGD3).
	for (uint64_t start : { 0ull, 0x18300000ull, 0xFD90000ull, 0x2080000ull })
		if (disc.read(start + 32 * kSector, sizeof disc.volume, disc.volume) &&
				std::memcmp(disc.volume, kMedia, 20) == 0) {
			disc.partition = start;
			return true;
		}
	return false;
}

// Finds a file in the root directory, by lower-case name. Size 0 if absent.
void findRootFile(Disc& disc, const std::string& wanted, uint32_t& sector, uint32_t& size)
{
	sector = size = 0;
	// Root directory: a binary tree of entries; child links count 4-byte
	// units from the start of the directory.
	const uint32_t rootSector = get32(disc.volume + 20), rootSize = get32(disc.volume + 24);
	if (!rootSize || rootSize > (8u << 20))
		return;
	std::vector<uint8_t> dir(rootSize);
	if (!disc.read(disc.partition + rootSector * kSector, dir.size(), dir.data()))
		return;
	std::vector<uint32_t> pending{ 0 };
	std::set<uint32_t> seen;
	while (!pending.empty() && !size) {
		uint32_t at = pending.back();
		pending.pop_back();
		if (!seen.insert(at).second || at + 14 > dir.size())
			continue;
		const uint8_t* e = &dir[at];
		if (get16(e) == 0xFFFF)
			continue;
		const uint8_t length = e[13];
		if (at + 14 + length > dir.size())
			continue;
		std::string name(reinterpret_cast<const char*>(e + 14), length);
		std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
		if (name == wanted && !(e[12] & 0x10)) {
			sector = get32(e + 4);
			size = get32(e + 8);
		}
		if (get16(e)) pending.push_back(uint32_t(get16(e)) * 4);
		if (get16(e + 2)) pending.push_back(uint32_t(get16(e + 2)) * 4);
	}
}
}

bool readDisc(const fs::path& image, XboxTitle& out)
{
	Disc disc;
	if (!openDisc(image, disc))
		return false;
	uint32_t xbeSector = 0, xbeSize = 0;
	findRootFile(disc, "default.xbe", xbeSector, xbeSize);
	if (!xbeSize)
		return false;
	const uint64_t xbeStart = disc.partition + xbeSector * kSector;
	return parse([&](uint64_t offset, size_t size, uint8_t* dst) {
		return offset <= xbeSize && xbeSize - offset >= size && disc.read(xbeStart + offset, size, dst);
	}, xbeSize, out);
}

XboxDisc discKind(const fs::path& image)
{
	Disc disc;
	if (!openDisc(image, disc))
		return XboxDisc::Unknown;
	uint32_t sector = 0, size = 0;
	// An Xbox 360 game starts from default.xex, an original Xbox game from
	// default.xbe. XGD2 and XGD3 partitions are Xbox 360 only.
	findRootFile(disc, "default.xex", sector, size);
	if (size || disc.partition == 0xFD90000ull || disc.partition == 0x2080000ull)
		return XboxDisc::Xbox360;
	findRootFile(disc, "default.xbe", sector, size);
	return size ? XboxDisc::Xbox : XboxDisc::Unknown;
}

// ---------------------------------------------------------------- BMP

static void put16(std::string& s, uint16_t v)
{
	s += char(v & 255);
	s += char(v >> 8);
}
static void put32(std::string& s, uint32_t v)
{
	put16(s, uint16_t(v));
	put16(s, uint16_t(v >> 16));
}

bool writeBmp(const fs::path& file, int width, int height, const std::vector<uint8_t>& rgba)
{
	if (width <= 0 || height <= 0 || rgba.size() != size_t(width) * height * 4)
		return false;
	const uint32_t pixels = uint32_t(rgba.size()), headers = 14 + 124;
	std::string s;
	s += "BM";
	put32(s, headers + pixels);
	put32(s, 0);
	put32(s, headers);
	// BITMAPV5HEADER: 32-bit with an alpha mask, top-down rows
	put32(s, 124);
	put32(s, uint32_t(width));
	put32(s, uint32_t(-height));
	put16(s, 1);
	put16(s, 32);
	put32(s, 3);  // BI_BITFIELDS
	put32(s, pixels);
	put32(s, 2835);
	put32(s, 2835);
	put32(s, 0);
	put32(s, 0);
	put32(s, 0x00FF0000);
	put32(s, 0x0000FF00);
	put32(s, 0x000000FF);
	put32(s, 0xFF000000);
	put32(s, 0x73524742);  // 'sRGB'
	s.append(36 + 12, '\0'); // endpoints, gamma
	put32(s, 4);             // LCS_GM_IMAGES
	s.append(12, '\0');      // profile data, size, reserved
	for (size_t i = 0; i < rgba.size(); i += 4) {
		s += char(rgba[i + 2]);
		s += char(rgba[i + 1]);
		s += char(rgba[i + 0]);
		s += char(rgba[i + 3]);
	}
	std::error_code ec;
	fs::create_directories(file.parent_path(), ec);
	return paths::writeFileAtomic(file, s);
}

}
