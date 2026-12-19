// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "catalog.h"
#include <chrono>
#include <functional>
#include <future>
#include <optional>

// Only the UI thread drives this state. The async task owns all of its inputs
// and its future waits for it on destruction, including during shutdown.
class CatalogRefresh
{
public:
	using Clock = std::chrono::steady_clock;
	using Fetch = std::function<bool(std::string&)>;
	void load(GameCatalog& active, fs::path cache, fs::path bundled, Fetch fetch);
	// True only when a new snapshot has been installed on the UI thread.
	bool poll(GameCatalog& active, bool rescan, Clock::time_point now = Clock::now());
	bool pending() const { return worker_.valid(); }

private:
	void failed(Clock::time_point now);
	fs::path cache_, bundled_;
	Fetch fetch_;
	std::future<std::optional<GameCatalog>> worker_;
	Clock::time_point nextCheck_{}, retryAt_{};
	std::chrono::minutes delay_{1};
	bool due_ = false;
};
