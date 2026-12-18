// SPDX-License-Identifier: GPL-2.0-or-later
// Size limits for everything Arcadia downloads and unpacks. A download has a
// maximum for its kind of asset and, when a trusted manifest says so, an
// exact expected size. Bytes are counted before every write, whatever the
// server declares, and a failed download leaves no file behind.
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>

struct DownloadLimits
{
	uint64_t expected = 0;  // exact size from a trusted manifest; 0 = not known
	uint64_t maximum = 0;   // the most this kind of asset may be; required
};

namespace limits
{
// Emulator and launcher packages (the largest is under 100 MB).
constexpr uint64_t kPackageDownload = 512ull << 20;
constexpr uint64_t kPackageExpanded = 2ull << 30;
constexpr uint32_t kPackageEntries = 100000;
// One cover image.
constexpr uint64_t kCoverDownload = 16ull << 20;
}

// Checks one transfer against its limits.
class DownloadGuard
{
public:
	explicit DownloadGuard(const DownloadLimits& limits) : limits_(limits) {}
	// Before anything is written: the limits themselves and the size the
	// server declares (0 when it sends none).
	bool begin(uint64_t declared, std::string& error);
	// Before each write of n bytes.
	bool accept(uint64_t n, std::string& error);
	// After the last byte: an expected size must be met exactly.
	bool finish(std::string& error) const;
	uint64_t received() const { return received_; }

private:
	DownloadLimits limits_;
	uint64_t received_ = 0;
};

// One chunk of a response: data, size, and the size the server declared
// (0 if none). Returns false to stop the transfer.
using ChunkSink = std::function<bool(const char *, size_t, uint64_t)>;
// Runs a transfer, feeding sink; returns false (with error) on failure.
using ChunkSource = std::function<bool(const ChunkSink&, std::string& error)>;

// Saves what source delivers to `to`, enforcing limits; the file is opened
// only once the declared size has been checked. On any failure, including
// cancel, the partial file is removed.
bool saveLimited(const ChunkSource& source, const std::filesystem::path& to,
		const DownloadLimits& limits,
		const std::function<void(uint64_t done, uint64_t total)>& progress,
		const std::atomic<bool>& cancel, std::string& error);
