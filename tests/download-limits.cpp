// SPDX-License-Identifier: GPL-2.0-or-later
// Download and unpack limits (review #25): exact-size, short, oversized,
// interrupted and unknown-length transfers, and packages that unpack too
// large. Every failure must leave no file behind.
#include "../src/archive.h"
#include "../src/download-limits.h"
#include <miniz.h>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

struct Transfer
{
	uint64_t declared = 0;          // Content-Length, 0 = none
	std::vector<size_t> chunks;     // sizes delivered
	bool breakAfter = false;        // connection drops after the chunks
	int cancelAt = -1;              // cancel before this chunk
};

static bool run(const Transfer& t, const DownloadLimits& limits, const fs::path& to, std::string& error,
		bool& opened)
{
	std::atomic<bool> cancel{ false };
	opened = false;
	const std::string data(1 << 16, 'x');
	auto source = [&](const ChunkSink& sink, std::string& err) {
		for (size_t i = 0; i < t.chunks.size(); i++) {
			if ((int)i == t.cancelAt)
				cancel = true;
			if (!sink(data.data(), t.chunks[i], t.declared))
				return false;
			opened = opened || fs::exists(to);
		}
		if (t.breakAfter) {
			err = "connection reset";
			return false;
		}
		return true;
	};
	error.clear();
	return saveLimited(source, to, limits, {}, cancel, error);
}

static void expect(const char *what, const Transfer& t, const DownloadLimits& limits, bool success,
		uint64_t size = 0)
{
	const fs::path to = fs::temp_directory_path() / "arcadia-download-test.bin";
	std::error_code ec;
	fs::remove(to, ec);
	std::string error;
	bool opened;
	const bool ok = run(t, limits, to, error, opened);
	if (ok != success) {
		std::fprintf(stderr, "%s: %s (%s)\n", what, ok ? "succeeded" : "failed", error.c_str());
		failures++;
	}
	if (success)
		CHECK(fs::exists(to) && fs::file_size(to) == size);
	else {
		CHECK(!error.empty());
		CHECK(!fs::exists(to));     // no partial file
	}
	fs::remove(to, ec);
}

static void transfers()
{
	const uint64_t max = 1000;
	expect("exact size", { 300, { 100, 200 } }, { 300, max }, true, 300);
	expect("exact size, no length header", { 0, { 100, 200 } }, { 300, max }, true, 300);
	expect("short", { 300, { 100, 150 } }, { 300, max }, false);
	expect("longer than expected", { 0, { 200, 200 } }, { 300, max }, false);
	expect("declared size differs", { 400, { 100 } }, { 300, max }, false);
	expect("oversized declaration", { max + 1, { 10 } }, { 0, max }, false);
	expect("oversized, no length header", { 0, { 600, 600 } }, { 0, max }, false);
	expect("unknown length within the maximum", { 0, { 600, 400 } }, { 0, max }, true, 1000);
	expect("interrupted", { 300, { 100 }, true }, { 300, max }, false);
	expect("interrupted, unknown length", { 0, { 100 }, true }, { 0, max }, false);
	expect("cancelled", { 300, { 100, 100, 100 }, false, 1 }, { 300, max }, false);
	expect("expected over the maximum", { 0, { 10 } }, { max + 1, max }, false);
	expect("no maximum given", { 0, { 10 } }, { 0, 0 }, false);
	expect("empty body, nothing expected", { 0, {} }, { 0, max }, true, 0);
	expect("empty body, bytes expected", { 0, {} }, { 10, max }, false);

	// An oversized declaration is refused before the file is opened.
	const fs::path to = fs::temp_directory_path() / "arcadia-download-test.bin";
	std::error_code ec;
	fs::remove(to, ec);
	std::string error;
	bool opened;
	run({ max * 10, { 10 } }, { 0, max }, to, error, opened);
	CHECK(!opened && !fs::exists(to));
}

// A stored (uncompressed) ZIP written by hand: Arcadia's miniz is built
// without the writing functions. declared overrides an entry's listed
// unpacked size, to stand in for a highly compressed file.
static void put(std::string& b, uint32_t v, int bytes)
{
	for (int i = 0; i < bytes; i++)
		b += (char)(v >> (8 * i));
}

struct ZipEntry { std::string path; size_t size; uint32_t declared = 0; };

static fs::path makeZip(const char *name, const std::vector<ZipEntry>& files)
{
	const fs::path p = fs::temp_directory_path() / name;
	std::string zip, central;
	for (const auto& f : files) {
		const std::string body(f.size, 'a');
		const uint32_t crc = (uint32_t)mz_crc32(MZ_CRC32_INIT, (const unsigned char *)body.data(), body.size());
		const uint32_t listed = f.declared ? f.declared : (uint32_t)f.size;
		const uint32_t offset = (uint32_t)zip.size();
		put(zip, 0x04034b50, 4); put(zip, 20, 2); put(zip, 0, 2); put(zip, 0, 2); put(zip, 0, 4);
		put(zip, crc, 4); put(zip, (uint32_t)f.size, 4); put(zip, listed, 4);
		put(zip, (uint32_t)f.path.size(), 2); put(zip, 0, 2);
		zip += f.path + body;
		put(central, 0x02014b50, 4); put(central, 20, 2); put(central, 20, 2); put(central, 0, 2);
		put(central, 0, 2); put(central, 0, 4); put(central, crc, 4); put(central, (uint32_t)f.size, 4);
		put(central, listed, 4); put(central, (uint32_t)f.path.size(), 2); put(central, 0, 2);
		put(central, 0, 2); put(central, 0, 2); put(central, 0, 2); put(central, 0, 4);
		put(central, offset, 4);
		central += f.path;
	}
	const uint32_t at = (uint32_t)zip.size();
	zip += central;
	put(zip, 0x06054b50, 4); put(zip, 0, 2); put(zip, 0, 2);
	put(zip, (uint32_t)files.size(), 2); put(zip, (uint32_t)files.size(), 2);
	put(zip, (uint32_t)central.size(), 4); put(zip, at, 4); put(zip, 0, 2);
	std::ofstream(p, std::ios::binary).write(zip.data(), (std::streamsize)zip.size());
	return p;
}

static void unpacking()
{
	const fs::path out = fs::temp_directory_path() / "arcadia-unzip-test";
	std::error_code ec;
	std::string error;
	auto fresh = [&] { fs::remove_all(out, ec); fs::create_directories(out, ec); };

	// Within the limits: unpacked as is.
	fs::path ok = makeZip("arcadia-ok.zip", { { "app.exe", 1000 }, { "data/a.bin", 2000 } });
	fresh();
	CHECK(unzipChecked(ok, out, { 3000, 10 }, error));
	CHECK(fs::file_size(out / "app.exe") == 1000 && fs::file_size(out / "data/a.bin") == 2000);

	// One byte over the total: refused before anything is written.
	fresh();
	CHECK(!unzipChecked(ok, out, { 2999, 10 }, error) && !error.empty());
	CHECK(fs::is_empty(out));

	// Too many entries.
	fresh();
	CHECK(!unzipChecked(ok, out, { 1 << 20, 1 }, error));
	CHECK(fs::is_empty(out));

	// A small file that says it unpacks far bigger than the limit (as a
	// zip bomb does): its declared size is enough to refuse it.
	fs::path bomb = makeZip("arcadia-bomb.zip", { { "big.bin", 16, 8u << 20 } });
	fresh();
	CHECK(!unzipChecked(bomb, out, { 1 << 20, 10 }, error));
	CHECK(fs::is_empty(out));

	// The writer must reject output beyond even a small listed size,
	// without retaining a partial file.
	fs::path shortSize = makeZip("arcadia-understated.zip", { { "small.bin", 512, 1 } });
	fresh();
	CHECK(!unzipChecked(shortSize, out, { 1, 10 }, error));
	CHECK(fs::is_empty(out));

	// A path outside the folder.
	fs::path escape = makeZip("arcadia-escape.zip", { { "ok.txt", 1 }, { "../evil.txt", 1 } });
	fresh();
	CHECK(!unzipChecked(escape, out, { 1 << 20, 10 }, error));
	CHECK(fs::is_empty(out) && !fs::exists(out.parent_path() / "evil.txt"));

	// No limits given.
	fresh();
	CHECK(!unzipChecked(ok, out, { 0, 0 }, error));

	for (const auto& p : { ok, bomb, shortSize, escape })
		fs::remove(p, ec);
	fs::remove_all(out, ec);
}

int main()
{
	transfers();
	unpacking();
	if (failures) {
		std::fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	std::printf("download limits: all tests passed\n");
	return 0;
}
