// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/catalog.h"
#include "../src/covers.h"
#include <chrono>
#include <stdexcept>

static void check(bool ok, const char* message)
{
	if (!ok) throw std::runtime_error(message);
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
	check(catalog.lookup("ps2", dir / "Gran Turismo 4 (USA).iso").year == 2004, "PS2 release");
	check(catalog.lookup("ps2", dir / "FFX (Europe).chd").title == "Final Fantasy X", "PS2 alias");
	check(catalog.lookup("ps3", dir / "Gran Turismo 5 (USA)" / "PS3_DISC.SFB").year == 2010, "PS3 folder");
	check(catalog.lookup("ps3", dir / "LBP (Europe).iso").title == "LittleBigPlanet", "PS3 alias");
	check(!catalog.lookup("ps1", dir / "Halo 3 (NA).cue").known, "console isolation");
	check(covers::match({"Test (USA)", "Test (Japan)"}, {"", {"Test"}, "Test [JP].cue"}) ==
	      "Test (Japan)", "regional artwork");
	std::string body;
	check(paths::readFile(bundled, body) && paths::writeFileAtomic(cache, body), "cache write");
	check(!catalog.loadLocal(cache, bundled), "fresh cache");
	for (std::string id : {"ps2", "ps3"}) {
		auto legacy = body;
		const auto pos = legacy.find("\"" + id + "\": [");
		check(pos != std::string::npos, "bundled PlayStation catalog");
		legacy.replace(pos, 5, "\"legacy\"");
		check(paths::writeFileAtomic(cache, legacy) && catalog.loadLocal(cache, bundled) &&
		      catalog.lookup("ps2", dir / "FFX.iso").known && catalog.lookup("ps3", dir / "LBP.iso").known,
		      "upgrade cache missing a PlayStation system");
	}
	check(paths::readFile(bundled, body) && paths::writeFileAtomic(cache, body), "restore fresh cache");
	check(!catalog.parse("{") && !catalog.parse(R"({"ps1":[]})"), "reject incomplete data");
	check(catalog.lookup("ps1", dir / "007 Racing.chd").known, "keep last good catalog");
	fs::last_write_time(cache, fs::file_time_type::clock::now() - std::chrono::hours(25));
	check(catalog.loadLocal(cache, dir / "missing") && catalog.lookup("ps1", dir / "007 Racing.chd").known,
	      "stale offline cache");
	check(paths::writeFileAtomic(cache, "broken") && catalog.loadLocal(cache, bundled), "retry damaged cache");
	check(paths::writeFileAtomic(dir / "007 Racing.arcadia.json", R"({"title":"Local"})"), "override write");
	auto custom = catalog.lookup("ps1", dir / "007 Racing.chd");
	check(custom.title == "Local" && custom.year == 2000, "preserve overrides");
	fs::remove_all(dir);
}
