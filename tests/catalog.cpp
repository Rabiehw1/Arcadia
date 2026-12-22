// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/catalog.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <sstream>
#include <stdexcept>

using nlohmann::json;

static void check(bool ok, const std::string& message)
{
	if (!ok)
		throw std::runtime_error(message);
}

static json read(const fs::path& file)
{
	return json::parse(std::ifstream(file));
}

int main(int argc, char** argv)
try {
	check(argc >= 2, "Expected Arcadia root");
	fs::path root = argv[1];
	auto file = root / "assets/game-catalog.json";
	GameCatalog catalog;
	catalog.load(file);
	if (argc == 3) {
		// Optional local audit. Input columns are console, filename and embedded title.
		std::ifstream input(argv[2]);
		check(input.good(), "Missing audit input");
		std::string line;
		while (std::getline(input, line)) {
			std::istringstream row(line);
			std::string id, name, embedded;
			std::getline(row, id, '\t');
			std::getline(row, name, '\t');
			std::getline(row, embedded);
			auto info = catalog.lookup(id, paths::fromUtf8(name), embedded);
			std::cout << id << '\t' << info.known << '\t' << info.title << '\t' << name << '\n';
		}
		return 0;
	}
	auto data = read(file);
	// Every console needs a floor and a representative complete game.
	const std::map<std::string, std::pair<size_t, std::string>> samples = {
		{"dreamcast", {420, "Crazy Taxi"}}, {"gamecube", {620, "Super Mario Sunshine"}},
		{"n64", {380, "AeroFighters Assault"}}, {"ps1", {1850, "Ace Combat 2"}},
		{"saturn", {470, "Die Hard Arcade"}}, {"wii", {1540, "Super Mario Galaxy"}},
		{"xbox360", {1700, "Halo 3"}}, {"ps2", {2700, "Gran Turismo 4"}},
		{"ps3", {1800, "Gran Turismo 5"}}, {"xbox", {920, "Halo: Combat Evolved"}},
		{"wiiu", {800, "Mario Kart 8"}}};
	size_t consoles = 0;
	for (auto& entry : fs::directory_iterator(root / "consoles")) {
		if (entry.path().extension() != ".json")
			continue;
		++consoles;
		auto definition = read(entry.path());
		auto id = definition.at("id").get<std::string>();
		check(!definition.value("wikidata_platform", "").empty() && samples.count(id), id + " needs a sample and platform");
		const auto& [minimum, sample] = samples.at(id);
		const auto& rows = data.at(id);
		check(rows.is_array() && rows.size() >= minimum, id + " catalog too small");
		for (const auto field : {"year", "developer", "publisher", "genre", "players", "description"}) {
			size_t hits = 0;
			for (auto& row : rows) {
				check(!row.value("title", "").empty(), id + " missing title");
				hits += std::string(field) == "year" ? row.value("year", 0) > 0 : !row.value(field, "").empty();
			}
			std::cout << id << ' ' << field << ' ' << hits << '/' << rows.size() << '\n';
			check(hits * 100 >= rows.size() * (std::string(field) == "players" ? 60 : 70), id + " lost " + field);
		}
		// A colon introduces an alternate data stream on Windows.
		// Keep the canonical title assertion and use a valid disc filename.
		auto filename = sample;
		for (char& ch : filename)
			if (ch == ':') ch = '-';
		auto game = catalog.lookup(id, paths::fromUtf8(filename + " (USA).iso"));
		check(game.known && game.title == sample && game.year && !game.developer.empty() && !game.publisher.empty()
			  && !game.genre.empty() && !game.players.empty() && !game.description.empty(), sample + " incomplete");
	}
	check(consoles == samples.size() && data.size() == consoles, "Console list and catalog diverged");
	check(catalog.lookup("ps1", "A2 Racer - Europa Tour (EU).chd").known, "PlayStation supplement");
	check(catalog.lookup("saturn", "Earthworm Jim 2 (USA).chd").known, "Saturn platform correction");
	check(catalog.lookup("ps1", "B.L.U.E. - Legend of Water (English Translated by Hilltop).chd").known, "Translation");
	auto aero = catalog.lookup("n64", "Aerofighter_s Assault (U) [!].z64");
	check(aero.known && aero.title == "AeroFighters Assault" && aero.releaseDate == "1997-10-30", "GoodN64");
	check(!catalog.lookup("saturn", "Aerofighter_s Assault (U) [!].z64").known, "Cross-console match");
	check(catalog.lookup("n64", "Sonic Wings Assault (J) (!).rom").title == aero.title, "Regional alias");
	check(catalog.lookup("ps1", "Ace Combat 2 (EU - Disc 1) (En,Fr) [!].chd").title == "Ace Combat 2 (Disc 1)", "Disc");
	check(catalog.lookup("ps1", "Ace Combat 2 (NA, Rev 1) [b1].chd").title == "Ace Combat 2 (Rev 1) [b1]", "Revision");
	check(catalog.lookup("n64", "New_Game, The (U) (Beta) [!].rom").title == "The New Game (Beta)", "Unknown");
	check(catalog.lookup("n64", "Story (Lost Chapter) (JP).rom").title == "Story (Lost Chapter)", "Title qualifier");
	check(catalog.lookup("xbox", "Other.xiso.iso", "Halo Combat Evolved").known, "Embedded title");
	const auto dir = fs::temp_directory_path() / ("arcadia-catalog-" +
		std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
	check(fs::create_directory(dir), "Test directory");
	check(paths::writeFileAtomic(dir / "fixture.json", R"({"test":[{"title":"A","aliases":["same"]},{"title":"B","aliases":["same"]}]})"), "fixture");
	GameCatalog fixture;
	data["test"] = read(dir / "fixture.json").at("test");
	check(fixture.parse(data.dump()), "Ambiguous fixture");
	fs::remove(dir / "fixture.json");
	check(!fixture.lookup("test", "same.iso").known, "Ambiguous alias");
	check(paths::writeFileAtomic(dir / "custom.arcadia.json", R"({"year":2000,"title":"Local"})"), "sidecar");
	auto custom = catalog.lookup("n64", dir / "custom.rom", aero.title);
	fs::remove(dir / "custom.arcadia.json");
	fs::remove(dir);
	check(custom.title == "Local" && custom.year == 2000 && custom.releaseDate.empty() && custom.genre == aero.genre, "Sidecar");
	return 0;
} catch (const std::exception& e) {
	std::cerr << e.what() << '\n';
	return 1;
}
