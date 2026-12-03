// SPDX-License-Identifier: GPL-2.0-or-later
#include "catalog.h"
#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <set>

using nlohmann::json;

static std::string titleKey(std::string title)
{
	for (const std::string article : {", The", ", A", ", An"}) {
		if (title.size() > article.size() &&
			title.compare(title.size() - article.size(), article.size(), article) == 0)
			title = article.substr(2) + " " + title.substr(0, title.size() - article.size());
	}
	for (const std::string mark : {"™", "®", "’", "–", "—"}) {
		for (auto pos = title.find(mark); pos != std::string::npos; pos = title.find(mark, pos))
			title.erase(pos, mark.size());
	}
	std::string key;
	for (unsigned char ch : title) {
		if (ch >= 128)
			key += static_cast<char>(ch);
		else if (std::isalnum(ch))
			key += static_cast<char>(std::tolower(ch));
		else if (ch == '&')
			key += "and";
	}
	return key;
}

// Remove dump region/language tags for matching. Disc numbers, editions and
// user suffixes stay visible so two images of a game are distinguishable.
static bool regionOrLanguage(const std::string& tag)
{
	static const std::set<std::string> tags = {
		"usa",	  "europe", "japan",   "world",		  "asia",	"australia", "korea",
		"brazil", "france", "germany", "italy",		  "spain",	"uk",		 "united kingdom",
		"canada", "taiwan", "china",   "netherlands", "russia", "en",		 "ja",
		"fr",	  "de",		"es",	   "it",		  "ko",		"zh",		 "nl",
		"sv",	  "no",		"da",	   "fi",		  "pt",		"pl",		 "ru"};
	size_t start = 0;
	while (start < tag.size()) {
		auto comma = tag.find(',', start);
		std::string part = tag.substr(start, comma - start);
		part.erase(0, part.find_first_not_of(' '));
		part.erase(part.find_last_not_of(' ') + 1);
		std::transform(part.begin(), part.end(), part.begin(),
					   [](unsigned char c) { return char(std::tolower(c)); });
		if (!tags.count(part))
			return false;
		if (comma == std::string::npos)
			return true;
		start = comma + 1;
	}
	return false;
}

static void readInfo(const json& fields, GameInfo& info)
{
	auto text = [&](const char* key, std::string& dest) {
		auto it = fields.find(key);
		if (it != fields.end() && it->is_string())
			dest = it->get<std::string>();
	};
	text("title", info.title);
	text("developer", info.developer);
	text("publisher", info.publisher);
	text("genre", info.genre);
	text("players", info.players);
	text("description", info.description);
	if (fields.contains("year") && fields["year"].is_number_integer()) {
		const auto year = fields["year"].get<double>();
		if (year >= 1 && year <= 9999) {
			info.year = static_cast<int>(year);
			info.firstRelease = fields.value("first_release", json(false)) == true;
		}
	}
}

void GameCatalog::load(const fs::path& file)
{
	std::string body;
	if (!paths::readFile(file, body))
		return;
	const auto catalog = json::parse(body, nullptr, false);
	if (!catalog.is_object())
		return;
	auto index = [](auto& map, const std::string& console, const std::string& title, int id) {
		auto [it, added] = map.emplace(std::make_pair(console, titleKey(title)), id);
		if (!added && it->second != id)
			it->second = -1; // ambiguous within this console
	};
	records_.clear();
	names_.clear();
	aliases_.clear();
	for (const auto& [console, games] : catalog.items()) {
		if (!games.is_array())
			continue;
		for (const auto& item : games) {
			if (!item.is_object())
				continue;
			GameInfo info;
			readInfo(item, info);
			if (info.title.empty())
				continue;
			int id = static_cast<int>(records_.size());
			index(names_, console, info.title, id);
			auto aliases = item.find("aliases");
			if (aliases != item.end() && aliases->is_array())
				for (const auto& alias : *aliases)
					if (alias.is_string())
						index(aliases_, console, alias.get<std::string>(), id);
			records_.push_back(std::move(info));
		}
	}
}

static void applySidecar(const fs::path& disc, GameInfo& result)
{
	auto sidecar = disc;
	sidecar.replace_extension(".arcadia.json");
	std::string custom;
	if (paths::readFile(sidecar, custom)) {
		const auto fields = json::parse(custom, nullptr, false);
		if (fields.is_object())
			readInfo(fields, result);
	}
}

GameInfo GameCatalog::lookup(const std::string& console, const fs::path& disc, const std::string& discTitle) const
{
	std::string stem = paths::toUtf8(disc.stem());
	if (stem.size() > 5 && stem.compare(stem.size() - 5, 5, ".xiso") == 0)
		stem.resize(stem.size() - 5);
	GameInfo result = match(console, stem);
	if (!discTitle.empty()) {
		// The disc's own title wins; the file name only helps find the
		// catalog record when the disc title doesn't.
		GameInfo byTitle = match(console, discTitle);
		if (byTitle.known || !result.known)
			result = byTitle;
	}
	applySidecar(disc, result);
	if (result.title.empty())
		result.title = stem;
	return result;
}

GameInfo GameCatalog::match(const std::string& console, const std::string& stem) const
{
	std::string base = stem, suffix;
	for (auto pos = stem.find(" ("); pos != std::string::npos; pos = stem.find(" (", pos + 2)) {
		auto end = stem.find(')', pos + 2);
		if (end == std::string::npos)
			break;
		auto tag = stem.substr(pos + 2, end - pos - 2);
		if (!regionOrLanguage(tag) && tag.rfind("Disc ", 0) != 0 && tag.rfind("Rev ", 0) != 0)
			continue;
		base = stem.substr(0, pos);
		suffix = stem.substr(pos);
		for (size_t at = 0; (at = suffix.find(" (", at)) != std::string::npos;) {
			auto close = suffix.find(')', at + 2);
			if (close == std::string::npos)
				break;
			if (regionOrLanguage(suffix.substr(at + 2, close - at - 2)))
				suffix.erase(at, close - at + 1);
			else
				at = close + 1;
		}
		break;
	}
	GameInfo result;
	auto key = std::make_pair(console, titleKey(base));
	auto canonical = names_.find(key);
	auto alias = aliases_.find(key);
	if (canonical != names_.end() && canonical->second >= 0) {
		result = records_[canonical->second];
		result.known = true;
	} else if (canonical == names_.end() && alias != aliases_.end() && alias->second >= 0) {
		result = records_[alias->second];
		result.known = true;
	}
	result.title = (result.title.empty() ? base : result.title) + suffix;
	return result;
}
