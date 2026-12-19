// SPDX-License-Identifier: GPL-2.0-or-later
// HTTPS GET for release metadata and downloads (WinHTTP on Windows,
// libcurl elsewhere). Redirects are followed.
#pragma once
#include <atomic>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include "download-limits.h"

namespace http
{
// Called with bytes received so far and the total (0 if unknown).
using Progress = std::function<void(uint64_t done, uint64_t total)>;

bool get(const std::string& url, std::string& body, std::string& error, int timeoutSeconds = 0);
// Saves url to `to` within limits (see download-limits.h). A failed or
// cancelled download leaves no file at `to`.
bool download(const std::string& url, const std::filesystem::path& to, const DownloadLimits& limits,
		const Progress& progress, const std::atomic<bool>& cancel, std::string& error);
}
