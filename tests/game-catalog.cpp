// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/catalog.h"
#include "../src/covers.h"
#include "../src/catalog-refresh.h"
#include <atomic>
#include <thread>
#include <chrono>
#include <stdexcept>

static void check(bool ok, const char* message)
{
	if (!ok) throw std::runtime_error(message);
}

static void checkRefresh(const fs::path& dir, const fs::path& bundled, const std::string& original)
{
	using namespace std::chrono_literals;
	const auto cache = dir / "refresh.json";
	const auto disc = dir / "007 Racing.chd";
	check(paths::writeFileAtomic(cache, original), "seed valid cache");
	GameCatalog active;
	CatalogRefresh refresh;
	std::atomic<int> calls{0};
	std::promise<void> release;
	auto gate = release.get_future().share();
	auto updated = original;
	const auto title = updated.find("\"title\": \"007 Racing\"");
	const auto year = updated.find("\"year\": 2000", title);
	check(year != std::string::npos, "fixture year");
	updated.replace(year, 12, "\"year\": 2001");
	refresh.load(active, cache, bundled, [&](std::string& body) {
		switch (++calls) {
		case 1: gate.wait(); return false;
		case 2: body = R"({"ps1":[]})"; return true;
		case 5: return false;
		case 3: throw std::runtime_error("transport exception");
		default: body = updated; return true;
		}
	});

	auto now = CatalogRefresh::Clock::now();
	auto finish = [&](CatalogRefresh& job) {
		const auto deadline = CatalogRefresh::Clock::now() + 10s;
		while (job.pending()) {
			if (job.poll(active, false, now)) return true;
			check(CatalogRefresh::Clock::now() < deadline, "refresh timed out");
			std::this_thread::sleep_for(1ms);
		}
		return false;
	};
	check(!refresh.poll(active, true, now) && !refresh.pending(), "fresh scan skips download");
	fs::last_write_time(cache, fs::file_time_type::clock::now() - 25h);
	refresh.poll(active, true, now);
	for (int i = 0; i < 8; ++i)
		refresh.poll(active, true, now);
	release.set_value();
	check(!finish(refresh) && calls == 1, "coalesce rescans and handle failed GET");

	for (auto wait : {5min, 15min, 30min}) {
		std::string saved;
		check(paths::readFile(cache, saved) && saved == original, "failure preserves disk cache");
		check(active.lookup("ps1", disc).year == 2000, "failure preserves memory");
		now += wait;
		refresh.poll(active, true, now - 1s);
		check(!refresh.pending(), "rescans respect cooldown");
		refresh.poll(active, false, now);
		check(refresh.pending(), "retry without rescan");
		if (wait == 30min)
			check(paths::writeFileAtomic(dir / "007 Racing.arcadia.json", R"({"title":"Custom"})"), "edit during retry");
		check(finish(refresh) == (wait == 30min), "only valid retry publishes");
	}
	const auto game = active.lookup("ps1", disc);
	check(game.title == "Custom" && game.year == 2001, "new catalog with local override");
	std::string saved;
	check(paths::readFile(cache, saved) && saved == updated, "successful retry persists");
	refresh.poll(active, true, now);
	check(!refresh.pending() && calls == 4, "fresh success suppresses rescan");
	fs::last_write_time(cache, fs::file_time_type::clock::now() - 25h);
	refresh.poll(active, false, now + 6h - 1s);
	check(!refresh.pending(), "no background check before six hours");
	now += 6h;
	refresh.poll(active, false, now);
	check(!finish(refresh) && calls == 5, "idle expiry");
	now += 5min;
	refresh.poll(active, false, now);
	check(finish(refresh) && calls == 6, "success resets delay to five minutes");

	CatalogRefresh offline;
	offline.load(active, dir / "absent", bundled, [](std::string&) { return false; });
	offline.poll(active, true, now);
	check(!finish(offline), "offline startup");
	for (auto wait : {5min, 15min, 30min, 60min, 60min}) {
		now += wait;
		offline.poll(active, true, now - 1s);
		check(!offline.pending(), "early retry");
		offline.poll(active, true, now);
		check(offline.pending() && !finish(offline), "capped rescan retry");
	}

	// A regular file cannot be used as a cache directory.
	CatalogRefresh blocked;
	blocked.load(active, cache / "games.json", bundled, [&](std::string& body) {
		body = updated;
		return true;
	});
	blocked.poll(active, true, now);
	check(!finish(blocked) && active.lookup("ps1", disc).year == 2000, "failed write keeps fallback");
	blocked.poll(active, false, now + 5min);
	check(blocked.pending() && !finish(blocked), "failed write remains retryable");
}

int main(int argc, char** argv)
{
	check(argc == 2, "catalog path");
	const fs::path bundled = argv[1];
	const auto dir = fs::temp_directory_path() /
		("arcadia-catalog-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	const auto cache = dir / "games.json";
	GameCatalog catalog;
	check(catalog.loadLocal(cache, bundled), "first launch should download");
	for (auto file : {"007 - The World is Not Enough (NA).chd", "007 - Tomorrow Never Dies (NA).cue",
	                  "007 Racing (NA).chd", "1 on 1 (JP).bin"}) {
		const auto game = catalog.lookup("ps1", dir / file);
		check(game.known && game.year && !game.developer.empty() && !game.publisher.empty() &&
		      !game.genre.empty() && !game.players.empty() && !game.description.empty(), file);
	}
	check(catalog.lookup("ps1", dir / "007 - The World is Not Enough (NA).chd").year == 2000, "PS1 release");
	check(catalog.lookup("xbox", dir / "Halo - Combat Evolved (USA).xiso.iso").known, "Xbox");
	check(catalog.lookup("dreamcast", dir / "Sonic Adventure [EU].chd").known, "Dreamcast");
	check(catalog.lookup("saturn", dir / "Panzer Dragoon Saga (USA) (Disc 2).chd").title ==
	      "Panzer Dragoon Saga (Disc 2)", "Saturn disc");
	check(catalog.lookup("n64", dir / "Super Mario 64 (U).z64").known, "N64");
	check(catalog.lookup("gamecube", dir / "Super Mario Sunshine (Europe) (En,Fr,De).rvz").known, "GC");
	check(catalog.lookup("wii", dir / "Wii Sports (JPN).wbfs").known, "Wii");
	check(catalog.lookup("xbox360", dir / "Halo 3 [NA]" / "default.xex").known, "Xbox 360");
	check(!catalog.lookup("ps1", dir / "Halo 3 (NA).cue").known, "console isolation");
	check(covers::match({"Test (USA)", "Test (Japan)"}, {"", {"Test"}, "Test [JP].cue"}) ==
	      "Test (Japan)", "regional artwork");
	std::string body;
	check(paths::readFile(bundled, body) && paths::writeFileAtomic(cache, body), "cache write");
	check(!catalog.loadLocal(cache, bundled), "fresh cache");
	check(!catalog.parse("{") && !catalog.parse(R"({"ps1":[]})"), "reject incomplete data");
	check(catalog.lookup("ps1", dir / "007 Racing.chd").known, "keep last good catalog");
	fs::last_write_time(cache, fs::file_time_type::clock::now() - std::chrono::hours(25));
	check(catalog.loadLocal(cache, dir / "missing") && catalog.lookup("ps1", dir / "007 Racing.chd").known,
	      "stale offline cache");
	check(paths::writeFileAtomic(cache, "broken") && catalog.loadLocal(cache, bundled), "retry damaged cache");
	check(paths::writeFileAtomic(dir / "007 Racing.arcadia.json", R"({"title":"Local"})"), "override write");
	auto custom = catalog.lookup("ps1", dir / "007 Racing.chd");
	check(custom.title == "Local" && custom.year == 2000, "preserve overrides");
	checkRefresh(dir, bundled, body);
	fs::remove_all(dir);
}
