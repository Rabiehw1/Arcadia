// SPDX-License-Identifier: GPL-2.0-or-later
#include "library.h"
#include <algorithm>
#include <nlohmann/json.hpp>

using nlohmann::json;

static fs::path libraryPath()
{
	return paths::dataRoot() / "arcadia.json";
}

void Library::load()
{
	std::string text;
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
	} catch (...) {
	}
}

bool Library::save() const
{
	json j{ { "thumbnails", thumbnails_ }, { "covers", covers_ }, { "folders", folders_ }, { "last_game", lastGame_ } };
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
			Game g;
			g.path = it->path();
			g.title = paths::toUtf8(it->path().stem());
			g.size = it->file_size(fec);
			games.push_back(std::move(g));
		}
	}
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
