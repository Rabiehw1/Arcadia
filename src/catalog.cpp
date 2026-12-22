// SPDX-License-Identifier: GPL-2.0-or-later
#include "catalog.h"
#include "region.h"
#include <chrono>
#include <algorithm>
#include <cctype>
#include <nlohmann/json.hpp>
#include <set>
#include <regex>

using nlohmann::json;

static std::string moveArticle(std::string title)
{
	for (const std::string article : {", The", ", A", ", An"}) {
		auto pos = title.rfind(article);
		if (pos == std::string::npos || !pos)
			continue;
		auto end = pos + article.size();
		if (end == title.size() || title.compare(end, 3, " - ") == 0 || title.compare(end, 1, ":") == 0)
			return article.substr(2) + " " + title.erase(pos, article.size());
	}
	return title;
}

static std::string titleKey(std::string title)
{
	title = moveArticle(title);
	for (const std::string accent : {"é", "É"}) {
		for (auto pos = title.find(accent); pos != std::string::npos; pos = title.find(accent, pos))
			title.replace(pos, accent.size(), "e");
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
		if (!tags.count(canonicalRegion(part)))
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
			info.releaseDate.clear();
			info.firstRelease = fields.value("first_release", json(false)) == true;
		}
	}
	std::string date;
	text("release_date", date);
	static const std::regex iso("[1-9][0-9]{3}-(0[1-9]|1[0-2])(-(0[1-9]|[12][0-9]|3[01]))?");
	if (std::regex_match(date, iso) && date.substr(0, 4) == std::to_string(info.year))
		info.releaseDate = date;
}

bool GameCatalog::loadLocal(const fs::path& cache, const fs::path& bundled)
{
	std::error_code ec;
	const auto saved = fs::last_write_time(cache, ec);
	const bool available = !ec;
	const auto shipped = fs::last_write_time(bundled, ec);
	if (!available || (!ec && shipped > saved) || !load(cache)) {
		if (!load(bundled) && available)
			load(cache);
		return true;
	}
	addSupplement(bundled.parent_path() / "game-catalog-ps1.json");
	const auto age = fs::file_time_type::clock::now() - saved;
	return age < std::chrono::seconds(0) || age >= std::chrono::hours(24);
}

bool GameCatalog::load(const fs::path& file)
{
	std::string body;
	if (!paths::readFile(file, body) || !parse(body))
		return false;
	if (file.filename() == "game-catalog.json")
		addSupplement(file.parent_path() / "game-catalog-ps1.json");
	return true;
}

bool GameCatalog::parse(const std::string& body)
{
	const auto catalog = json::parse(body, nullptr, false);
	if (!catalog.is_object()) return false;
	// Reject incomplete snapshots before replacing a working library.
	for (const char* id : {"xbox", "dreamcast", "ps1", "saturn", "n64", "gamecube", "wii", "xbox360", "ps2", "ps3"}) {
		const auto section = catalog.find(id);
		if (section == catalog.end() || !section->is_array() || section->empty()) return false;
		for (const auto& row : *section) {
			const auto title = row.find("title");
			if (title == row.end() || !title->is_string() || title->get_ref<const std::string&>().empty())
				return false;
		}
	}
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
	return true;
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
	if (console == "xbox360" && titleKey(stem) == "default" && disc.has_parent_path())
		stem = paths::toUtf8(disc.parent_path().filename());
	// A PlayStation 3 disc folder is listed by its PS3_DISC.SFB.
	if (console == "ps3" && titleKey(stem) == titleKey("PS3_DISC") && disc.has_parent_path())
		stem = paths::toUtf8(disc.parent_path().filename());
	// An extracted Wii U game is listed by its folder, not by code/<program>.rpx.
	if (console == "wiiu" && disc.has_parent_path() && disc.parent_path().has_parent_path() &&
		titleKey(paths::toUtf8(disc.parent_path().filename())) == titleKey("code"))
		stem = paths::toUtf8(disc.parent_path().parent_path().filename());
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
	// Only strip known dump annotations. Preserve arbitrary qualifiers and editions.
	static const std::regex variant(
		R"(^(disc |disk |cd |rev |english translated |v[0-9]|[0-9]+s$|re$|beta\b|demo\b|proto(type)?\b|unl$))",
		std::regex::icase);
	static const std::regex dump(R"([abfhot][0-9]+|T[+-].+)", std::regex::icase);
	static const std::regex languages("M[0-9]+", std::regex::icase);
	std::string base, suffix;
	size_t start = 0;
	for (auto pos = stem.find_first_of("(["); pos != std::string::npos;
		 pos = stem.find_first_of("([", pos + 1)) {
		auto end = stem.find(stem[pos] == '(' ? ')' : ']', pos + 1);
		if (end == std::string::npos)
			break;
		auto tag = stem.substr(pos + 1, end - pos - 1);
		auto separator = tag.find_first_of(",-");
		if (separator != std::string::npos && regionOrLanguage(tag.substr(0, separator))) {
			auto next = tag.find_first_not_of(" ,-", separator);
			if (next != std::string::npos && std::regex_search(tag.substr(next), variant))
				tag.erase(0, next);
		}
		bool hide = regionOrLanguage(tag) || tag == "!" || std::regex_match(tag, languages);
		if (!hide && !std::regex_search(tag, variant) && !(stem[pos] == '[' && std::regex_match(tag, dump)))
			continue;
		if (!start) {
			base = stem.substr(0, pos);
			base.erase(base.find_last_not_of(" _") + 1);
			if (base.empty())
				break;
		} else {
			suffix += stem.substr(start, pos - start);
			suffix.erase(suffix.find_last_not_of(" ") + 1);
		}
		if (!hide)
			suffix += std::string(" ") + stem[pos] + tag + stem[end];
		start = end + 1;
		pos = end;
	}
	if (start)
		suffix += stem.substr(start);
	else
		base = stem;
	for (size_t i = 0; i < base.size(); ++i)
		if (base[i] == '_')
			base[i] = i && base.compare(i, 2, "_s") == 0 &&
					  (i + 2 == base.size() || base[i + 2] == ' ') ? '\'' : ' ';
	base = moveArticle(base);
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
void GameCatalog::addSupplement(const fs::path& file)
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
			{
				auto key = std::make_pair(console, titleKey(info.title));
				if (names_.count(key) || aliases_.count(key))
					continue; // A refreshed catalog takes precedence, including ambiguous names.
			}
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
