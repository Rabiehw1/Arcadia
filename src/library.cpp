// SPDX-License-Identifier: GPL-2.0-or-later
#include "library.h"
#include "nintendo-disc.h"
#include "playstation-disc.h"
#include "xbe.h"
#include <algorithm>
#include <cstdio>
#include <ctime>
#include <nlohmann/json.hpp>

using nlohmann::json;

static fs::path libraryPath()
{
	return paths::dataRoot() / "arcadia.json";
}

// What each Xbox disc says about itself, so a rescan doesn't read every
// image again. Keyed by path; an entry is reused while size and time match.
static fs::path discTitlesPath()
{
	return paths::consoleRoot("xbox") / "disc-titles.json";
}

// Named by title ID and a hash of the name, as homebrew shares IDs.
static fs::path titleImagePath(const std::string& id, const std::string& name)
{
	uint32_t h = 2166136261u;  // FNV-1a
	for (unsigned char c : name)
		h = (h ^ c) * 16777619u;
	char suffix[16];
	std::snprintf(suffix, sizeof suffix, "-%08x.bmp", h);
	return paths::consoleRoot("xbox") / "title-images" / (id + suffix);
}

void Library::load()
{
	const auto bundled = paths::exeDir() / "assets" / "game-catalog.json";
	const auto cache = paths::dataRoot() / "metadata" / "games.json";
	metadataDue_ = catalog_.loadLocal(cache, bundled);
	std::string text;
	if (paths::readFile(discTitlesPath(), text)) {
		const json titles = json::parse(text, nullptr, false);
		if (titles.is_object())
			for (const auto& [path, t] : titles.items()) {
				if (!t.is_object())
					continue;
				DiscTitle d;
				d.size = t.value("size", uint64_t(0));
				d.modified = t.value("modified", int64_t(0));
				d.id = t.value("id", std::string());
				d.name = t.value("name", std::string());
				d.image = t.value("image", std::string());
				discTitles_[path] = d;
			}
	}
	if (!paths::readFile(libraryPath(), text))
		return;
	try {
		json j = json::parse(text);
		const json folders = j.value("folders", json::object());
		for (const auto& [id, list] : folders.items())
			for (const auto& f : list)
				folders_[id].push_back(f.get<std::string>());
		thumbnails_ = j.value("thumbnails", decltype(thumbnails_){});
		covers_ = j.value("covers", decltype(covers_){});
		const json last = j.value("last_game", json::object());
		for (const auto& [id, path] : last.items())
			lastGame_[id] = path.get<std::string>();
		played_ = j.value("played_at", decltype(played_){});
		bookmarks_ = j.value("bookmarks", decltype(bookmarks_){});
		sortOrder_ = j.value("sort_order", 0);
		grid_ = j.value("grid_view", false);
		downloadCovers_ = j.value("download_covers", true);
	} catch (...) {
	}
}

bool Library::save() const
{
	json j{ { "thumbnails", thumbnails_ }, { "covers", covers_ }, { "folders", folders_ },
		{ "last_game", lastGame_ }, { "played_at", played_ }, { "bookmarks", bookmarks_ },
		{ "sort_order", sortOrder_ }, { "grid_view", grid_ }, { "download_covers", downloadCovers_ } };
	return paths::writeFileAtomic(libraryPath(), j.dump(2) + "\n");
}

const std::vector<std::string>& Library::folders(const std::string& consoleId) const
{
	static const std::vector<std::string> none;
	auto it = folders_.find(consoleId);
	return it == folders_.end() ? none : it->second;
}

void Library::addFolder(const std::string& consoleId, const std::string& folder)
{
	auto& list = folders_[consoleId];
	if (std::find(list.begin(), list.end(), folder) == list.end())
		list.push_back(folder);
	save();
}

void Library::removeFolder(const std::string& consoleId, size_t index)
{
	auto& list = folders_[consoleId];
	if (index < list.size())
		list.erase(list.begin() + (ptrdiff_t)index);
	save();
}

static std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
	return s;
}

std::vector<Game> Library::scan(const Console& c) const
{
	std::vector<Game> games;
	std::set<fs::path> seen;
	for (const auto& folder : folders(c.id))
	{
		std::error_code ec;
		fs::recursive_directory_iterator it(paths::fromUtf8(folder),
				fs::directory_options::skip_permission_denied, ec), end;
		for (; !ec && it != end; it.increment(ec))
		{
			if (it.depth() > 2)
			{
				it.disable_recursion_pending();
				continue;
			}
			std::error_code fec;
			if (!it->is_regular_file(fec))
				continue;
			std::string ext = lower(paths::toUtf8(it->path().extension()));
			if (std::find(c.extensions.begin(), c.extensions.end(), ext) == c.extensions.end())
				continue;
			// GameCube and Wii games share file types: each lists only its own,
			// by what the file's header says.
			if (c.id == "gamecube" || c.id == "wii") {
				const NintendoDisc kind = nintendoDiscKind(it->path());
				if (kind != (c.id == "wii" ? NintendoDisc::Wii : NintendoDisc::GameCube))
					continue;
			}
			// So do the two Xboxes' disc images. An unreadable image stays with
			// the original Xbox, as it always has, unless it is a PS2 or PS3 disc.
			if ((c.id == "xbox" || c.id == "xbox360") && (ext == ".iso" || ext == ".xiso")) {
				const XboxDisc kind = xbe::discKind(it->path());
				if (c.id == "xbox360" ? kind != XboxDisc::Xbox360 : kind == XboxDisc::Xbox360)
					continue;
				if (kind == XboxDisc::Unknown) {
					const PlayStationDisc ps = playstationDiscKind(it->path());
					if (ps == PlayStationDisc::PS2 || ps == PlayStationDisc::PS3)
						continue;
				}
			}
			// A PS3 .iso is listed only when the disc has PS3_DISC.SFB; a disc folder is
			// listed by that file.
			if (c.id == "ps3" && ext == ".iso" && playstationDiscKind(it->path()) != PlayStationDisc::PS3)
				continue;
			if (c.id == "ps3" && ext == ".sfb" && lower(paths::toUtf8(it->path().filename())) != "ps3_disc.sfb")
				continue;
			// PS2 shares .iso with the Xboxes, Nintendo and PS1 homebrew, and .cue and
			// .chd with PS1: a PS2 disc image is listed only when the disc says it is
			// one. A PS1 image stays with PS1 unless it reads as a PS2 disc.
			if (c.id == "ps2" && (ext == ".iso" || ext == ".cue" || ext == ".chd") &&
					playstationDiscKind(it->path()) != PlayStationDisc::PS2)
				continue;
			if (c.id == "ps1" && (ext == ".cue" || ext == ".chd") &&
					playstationDiscKind(it->path()) == PlayStationDisc::PS2)
				continue;
			Game g;
			g.path = it->path();
			if (!seen.insert(g.path.lexically_normal()).second) continue;
			g.title = paths::toUtf8(it->path().stem());
			// An extracted game is its folder: every one has a default.xex, and every
			// PlayStation 3 disc folder a PS3_DISC.SFB.
			if ((lower(g.title) == "default" || (c.id == "ps3" && ext == ".sfb")) && it->path().has_parent_path())
				g.title = paths::toUtf8(it->path().parent_path().filename());
			g.size = it->file_size(fec);
			if (c.id == "xbox") {
				const DiscTitle& t = discTitle(g.path, g.size);
				g.titleId = t.id;
				g.titleImage = t.image;
				g.discTitle = t.name;
			}
			refreshInfo(c.id, g);
			games.push_back(std::move(g));
		}
	}
	if (discTitlesDirty_)
		saveDiscTitles();

	// One entry per Xbox title: an .xiso (what Coppermine plays with disc
	// checks intact) wins over a plain .iso of the same title. Homebrew often
	// keeps its toolchain's default title ID, so the disc's name must match too.
	auto preferred = [](const Game& g) {
		auto name = lower(paths::toUtf8(g.path.filename()));
		bool xiso = name.find(".xiso") != std::string::npos;  // "x.xiso" or "x.xiso.iso"
		return xiso ? 0 : 1;
	};
	std::map<std::string, size_t> byTitle;
	std::vector<std::string> discNames;
	for (const auto& g : games)
		discNames.push_back(g.titleId.empty() ? std::string() : discTitle(g.path, g.size).name);
	std::vector<Game> grouped;
	for (auto& g : games) {
		if (g.titleId.empty() || g.titleId == "00000000") {
			grouped.push_back(std::move(g));
			continue;
		}
		auto [at, added] = byTitle.emplace(g.titleId + "\n" + discNames[&g - games.data()], grouped.size());
		if (added) {
			grouped.push_back(std::move(g));
			continue;
		}
		Game& kept = grouped[at->second];
		if (preferred(g) < preferred(kept)) {
			g.otherCopies = std::move(kept.otherCopies);
			g.otherCopies.push_back(kept.path);
			kept = std::move(g);
		} else
			kept.otherCopies.push_back(g.path);
	}
	games = std::move(grouped);
	std::sort(games.begin(), games.end(), [](const Game& a, const Game& b) {
		return lower(a.title) < lower(b.title);
	});
	return games;
}

std::string Library::lastGame(const std::string& consoleId) const
{
	auto it = lastGame_.find(consoleId);
	return it == lastGame_.end() ? std::string() : it->second;
}

void Library::setLastGame(const std::string& consoleId, const std::string& path)
{
	lastGame_[consoleId] = path;
	played_[path] = static_cast<int64_t>(std::time(nullptr));
	save();
}

int64_t Library::lastPlayed(const std::string& path) const
{
	auto it = played_.find(path);
	return it == played_.end() ? 0 : it->second;
}

bool Library::setBookmarked(const std::string& path, bool value)
{
	bool previous = bookmarked(path);
	if (previous == value) return true;
	if (value) bookmarks_.insert(path);
	else bookmarks_.erase(path);
	if (save()) return true;
	if (previous) bookmarks_.insert(path);
	else bookmarks_.erase(path);
	return false;
}

void Library::setDownloadCovers(bool value)
{
	downloadCovers_ = value;
	save();
}

void Library::setView(int sort, bool grid)
{
	sortOrder_=sort;
	grid_=grid;
	save();
}

std::string Library::cover(const std::string& game) const
{
	auto it = covers_.find(game);
	return it == covers_.end() ? std::string() : it->second;
}

void Library::setCover(const std::string& game, const std::string& image)
{
	if (image.empty()) covers_.erase(game);
	else covers_[game] = image;
	save();
}

std::string Library::thumbnail(const std::string& game) const
{
	auto it = thumbnails_.find(game);
	return it == thumbnails_.end() ? std::string() : it->second;
}

void Library::setThumbnail(const std::string& game, const std::string& image)
{
	if (image.empty()) thumbnails_.erase(game);
	else thumbnails_[game] = image;
	save();
}

const Library::DiscTitle& Library::discTitle(const fs::path& disc, uint64_t size) const
{
	std::error_code ec;
	auto time = fs::last_write_time(disc, ec);
	const int64_t modified = ec ? 0 : int64_t(time.time_since_epoch().count());
	const std::string key = paths::toUtf8(disc.lexically_normal());
	auto it = discTitles_.find(key);
	if (it != discTitles_.end() && it->second.size == size && it->second.modified == modified)
		return it->second;

	DiscTitle d;
	d.size = size;
	d.modified = modified;
	XboxTitle t;
	if (xbe::readDisc(disc, t)) {
		d.id = xbe::titleIdText(t.titleId);
		d.name = t.name;
		if (!t.rgba.empty()) {
			auto file = titleImagePath(d.id, d.name);
			if (fs::exists(file, ec) || xbe::writeBmp(file, t.width, t.height, t.rgba))
				d.image = paths::toUtf8(file);
		}
	}
	discTitlesDirty_ = true;
	return discTitles_[key] = d;
}

void Library::saveDiscTitles() const
{
	json j = json::object();
	for (const auto& [path, d] : discTitles_)
		j[path] = { { "size", d.size }, { "modified", d.modified }, { "id", d.id }, { "name", d.name },
			{ "image", d.image } };
	std::error_code ec;
	fs::create_directories(discTitlesPath().parent_path(), ec);
	if (paths::writeFileAtomic(discTitlesPath(), j.dump(1) + "\n"))
		discTitlesDirty_ = false;
}
