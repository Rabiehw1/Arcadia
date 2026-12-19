// SPDX-License-Identifier: GPL-2.0-or-later
#include "catalog-refresh.h"
#include <array>
#include <utility>

using namespace std::chrono_literals;

static constexpr auto freshnessInterval = 6h;
static constexpr std::array retryDelays{5min, 15min, 30min, 60min};

void CatalogRefresh::load(GameCatalog& active, fs::path cache, fs::path bundled, Fetch fetch)
{
	cache_ = std::move(cache);
	bundled_ = std::move(bundled);
	fetch_ = std::move(fetch);
	due_ = active.loadLocal(cache_, bundled_);
}

void CatalogRefresh::failed(Clock::time_point now)
{
	due_ = true;
	retryAt_ = now + retryDelays[retryStep_];
	if (retryStep_ + 1 < retryDelays.size())
		++retryStep_;
}

bool CatalogRefresh::poll(GameCatalog& active, bool rescan, Clock::time_point now)
{
	if (pending()) {
		if (worker_.wait_for(0s) != std::future_status::ready)
			return false;
		std::optional<GameCatalog> result;
		try {
			result = worker_.get();
		} catch (const std::exception&) {
			// A failed task follows the same retry policy as a failed GET.
		}
		if (!result) {
			failed(now);
			return false;
		}
		active = std::move(*result);
		due_ = false;
		retryStep_ = 0;
		nextCheck_ = now + freshnessInterval;
		return true;
	}

	// Rescans bypass the periodic stat interval, never the failure cooldown.
	if (!fetch_ || now < retryAt_ || (!due_ && !rescan && now < nextCheck_))
		return false;
	nextCheck_ = now + freshnessInterval;
	if (!due_ && !GameCatalog::needsRefresh(cache_, bundled_))
		return false;
	try {
		worker_ = std::async(std::launch::async, [cache = cache_, fetch = fetch_]() -> std::optional<GameCatalog> {
			std::string body;
			GameCatalog candidate;
			if (!fetch(body) || !candidate.parse(body) || !paths::writeFileAtomic(cache, body))
				return std::nullopt;
			return candidate;
		});
	} catch (const std::system_error&) {
		failed(now);
	}
	return false;
}
