// SPDX-License-Identifier: GPL-2.0-or-later
#include "download-limits.h"
#include <fstream>

bool DownloadGuard::begin(uint64_t declared, std::string& error)
{
	if (limits_.maximum == 0) {
		error = "no size limit was set for this download";
		return false;
	}
	if (limits_.expected > limits_.maximum) {
		error = "the release lists a file larger than Arcadia accepts (" +
				std::to_string(limits_.expected) + " bytes)";
		return false;
	}
	if (declared > limits_.maximum) {
		error = "the server offers a file larger than Arcadia accepts (" +
				std::to_string(declared) + " bytes)";
		return false;
	}
	if (limits_.expected && declared && declared != limits_.expected) {
		error = "the server's file size (" + std::to_string(declared) +
				" bytes) doesn't match the release (" + std::to_string(limits_.expected) + ")";
		return false;
	}
	return true;
}

bool DownloadGuard::accept(uint64_t n, std::string& error)
{
	const uint64_t limit = limits_.expected ? limits_.expected : limits_.maximum;
	if (n > limit - received_) {
		error = limits_.expected ? "the download is longer than the release lists"
								 : "the download is larger than Arcadia accepts";
		return false;
	}
	received_ += n;
	return true;
}

bool DownloadGuard::finish(std::string& error) const
{
	if (limits_.expected && received_ != limits_.expected) {
		error = "the download ended early (" + std::to_string(received_) + " of " +
				std::to_string(limits_.expected) + " bytes)";
		return false;
	}
	return true;
}

bool saveLimited(const ChunkSource& source, const std::filesystem::path& to,
		const DownloadLimits& limits,
		const std::function<void(uint64_t done, uint64_t total)>& progress,
		const std::atomic<bool>& cancel, std::string& error)
{
	DownloadGuard guard(limits);
	std::ofstream f;
	bool started = false;
	auto start = [&](uint64_t declared) {
		if (!guard.begin(declared, error))
			return false;
		f.open(to, std::ios::binary | std::ios::trunc);
		if (!f) {
			error = "can't write the download";
			return false;
		}
		started = true;
		return true;
	};
	// A body-less or not-yet-started transfer is checked before it starts.
	bool ok = DownloadGuard(limits).begin(0, error);
	if (ok)
		ok = source([&](const char *p, size_t n, uint64_t declared) {
			if (cancel) {
				error = "cancelled";
				return false;
			}
			if (!started && !start(declared))
				return false;
			if (!guard.accept(n, error))
				return false;
			f.write(p, (std::streamsize)n);
			if (!f) {
				error = "writing the download failed (disk full?)";
				return false;
			}
			if (progress)
				progress(guard.received(), limits.expected ? limits.expected : declared);
			return true;
		}, error);
	if (ok && cancel) {
		error = "cancelled";
		ok = false;
	}
	if (ok && !started)
		ok = start(0);          // an empty body
	if (ok)
		ok = guard.finish(error);
	if (started) {
		f.close();
		if (ok && f.fail()) {
			error = "writing the download failed (disk full?)";
			ok = false;
		}
	}
	if (!ok) {
		std::error_code ec;
		std::filesystem::remove(to, ec);
		if (error.empty())
			error = "the download failed";
	}
	return ok;
}
