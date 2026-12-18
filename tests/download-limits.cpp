// SPDX-License-Identifier: GPL-2.0-or-later
// Download and unpack limits (review #25): exact-size, short, oversized,
// interrupted and unknown-length transfers, and packages that unpack too
// large. Every failure must leave no file behind.
#include "../src/archive.h"
#include "../src/download-limits.h"
#include <miniz.h>
#include <cstdio>
#include <cstdlib>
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

static fs::path makeZip(const char *name, const std::vector<std::pair<std::string, size_t>>& files)
{
	const fs::path p = fs::temp_directory_path() / name;
	std::error_code ec;
	fs::remove(p, ec);
	mz_zip_archive ar{};
	CHECK(mz_zip_writer_init_file(&ar, p.string().c_str(), 0));
	for (const auto& [path, size] : files) {
		std::string body(size, 'a');
		CHECK(mz_zip_writer_add_mem(&ar, path.c_str(), body.data(), body.size(), MZ_BEST_COMPRESSION));
	}
	CHECK(mz_zip_writer_finalize_archive(&ar));
	mz_zip_writer_end(&ar);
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

	// A highly compressible file far bigger than the limit (a zip bomb in
	// miniature): its declared size is enough to refuse it.
	fs::path bomb = makeZip("arcadia-bomb.zip", { { "big.bin", 8 << 20 } });
	CHECK(fs::file_size(bomb) < (64 << 10));
	fresh();
	CHECK(!unzipChecked(bomb, out, { 1 << 20, 10 }, error));
	CHECK(fs::is_empty(out));

	// A path outside the folder.
	fs::path escape = makeZip("arcadia-escape.zip", { { "ok.txt", 1 }, { "../evil.txt", 1 } });
	fresh();
	CHECK(!unzipChecked(escape, out, { 1 << 20, 10 }, error));
	CHECK(fs::is_empty(out) && !fs::exists(out.parent_path() / "evil.txt"));

	// No limits given.
	fresh();
	CHECK(!unzipChecked(ok, out, { 0, 0 }, error));

	for (const auto& p : { ok, bomb, escape })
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
