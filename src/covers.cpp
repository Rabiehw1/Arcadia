// SPDX-License-Identifier: GPL-2.0-or-later
#include "covers.h"
#include "http.h"
#include "region.h"
#include <algorithm>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <fstream>
#include <nlohmann/json.hpp>
#include <set>

using nlohmann::json;

namespace
{
constexpr int64_t kWeek = 7 * 24 * 3600;

// Tests point this at a local server, which also skips GitHub.
const char* testUrl()
{
	const char* url = std::getenv("ARCADIA_THUMBNAILS_URL");
	return url && *url ? url : nullptr;
}

// Where covers come from, tried in order: libretro's GitHub mirror (one
// repository per system, e.g. libretro-thumbnails/Microsoft_-_Xbox), then
// libretro's own thumbnail server.
struct Source
{
	std::string name, listing, folder;  // folder + encoded name + ".png"
	bool json = false;
};

std::vector<Source> sources(const std::string& system, const std::string& kind)
{
	std::string encoded = covers::urlEncode(system);
	if (const char* test = testUrl())
		return { { "test", std::string(test) + "/" + encoded + "/" + kind + "/",
			std::string(test) + "/" + encoded + "/" + kind + "/" } };
	std::string repo = system;
	std::replace(repo.begin(), repo.end(), ' ', '_');
	repo = covers::urlEncode(repo);
	return {
		{ "GitHub", "https://api.github.com/repos/libretro-thumbnails/" + repo + "/git/trees/master:" + kind,
			"https://raw.githubusercontent.com/libretro-thumbnails/" + repo + "/master/" + kind + "/", true },
		{ "thumbnails.libretro.com", "https://thumbnails.libretro.com/" + encoded + "/" + kind + "/",
			"https://thumbnails.libretro.com/" + encoded + "/" + kind + "/" },
	};
}

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
	return s;
}

// The name without its "(...)" tags.
std::string mainTitle(const std::string& name)
{
	auto at = std::min(name.find(" ("), name.find(" ["));
	return at == std::string::npos ? name : name.substr(0, at);
}

std::vector<std::string> tags(const std::string& name)
{
	std::vector<std::string> out;
	for (size_t at = name.find_first_of("(["); at != std::string::npos; at = name.find_first_of("([", at + 1)) {
		auto end = name.find(name[at] == '(' ? ')' : ']', at);
		if (end == std::string::npos)
			break;
		out.push_back(canonicalRegion(lower(name.substr(at + 1, end - at - 1))));
	}
	return out;
}

int score(const std::string& entry, const std::vector<std::string>& fileTags)
{
	int s = 0;
	for (const auto& t : tags(entry)) {
		bool mine = std::find(fileTags.begin(), fileTags.end(), t) != fileTags.end();
		if (mine)
			s += 20;
		for (auto word : { "beta", "proto", "demo", "kiosk", "sample", "debug" })
			if (t.find(word) != std::string::npos && !mine)
				s -= 100;
		if (t.find("usa") != std::string::npos) s += 5;
		else if (t.find("world") != std::string::npos) s += 4;
		else if (t.find("europe") != std::string::npos) s += 3;
		else if (t.find("japan") != std::string::npos) s += 1;
	}
	return s;
}

std::string decodeHtml(const std::string& s)
{
	std::string out;
	for (size_t i = 0; i < s.size(); i++) {
		if (s[i] == '%' && i + 2 < s.size() && std::isxdigit((unsigned char)s[i + 1]) &&
			std::isxdigit((unsigned char)s[i + 2])) {
			out += char(std::stoi(s.substr(i + 1, 2), nullptr, 16));
			i += 2;
		} else if (s[i] == '&') {
			static const std::pair<const char*, char> entities[] = { { "&amp;", '&' }, { "&#39;", '\'' },
				{ "&apos;", '\'' }, { "&quot;", '"' }, { "&lt;", '<' }, { "&gt;", '>' } };
			bool done = false;
			for (const auto& [name, ch] : entities)
				if (s.compare(i, std::strlen(name), name) == 0) {
					out += ch;
					i += std::strlen(name) - 1;
					done = true;
					break;
				}
			if (!done)
				out += s[i];
		} else
			out += s[i];
	}
	return out;
}

// A file name safe on Windows; libretro names already avoid most of these.
std::string safeFile(std::string name)
{
	for (auto& c : name)
		if (std::strchr("<>:\"/\\|?*", c) || (unsigned char)c < 32)
			c = '_';
	return name;
}

bool isPng(const fs::path& file)
{
	std::ifstream f(file, std::ios::binary);
	char magic[8] = {};
	return f.read(magic, 8) && std::memcmp(magic, "\x89PNG\r\n\x1a\n", 8) == 0;
}
}

namespace covers
{

std::string key(const std::string& name)
{
	std::string out;
	for (size_t i = 0; i < name.size(); i++) {
		unsigned char c = name[i];
		if (c == '&')
			out += "and";
		else if (std::isalnum(c))
			out += char(std::tolower(c));
		else if (c >= 0x80)
			out += char(c);  // keep accented letters distinct
	}
	return out;
}

std::string urlEncode(const std::string& s)
{
	std::string out;
	for (unsigned char c : s) {
		if (std::isalnum(c) || std::strchr("-._~", c))
			out += char(c);
		else {
			char hex[4];
			std::snprintf(hex, sizeof hex, "%%%02X", c);
			out += hex;
		}
	}
	return out;
}

std::vector<std::string> parseListing(const std::string& html)
{
	std::vector<std::string> out;
	std::set<std::string> seen;
	for (size_t at = html.find("href=\""); at != std::string::npos; at = html.find("href=\"", at)) {
		at += 6;
		auto end = html.find('"', at);
		if (end == std::string::npos)
			break;
		std::string name = decodeHtml(html.substr(at, end - at));
		at = end;
		auto query = name.find_first_of("?#");
		if (query != std::string::npos)
			name.resize(query);
		auto slash = name.rfind('/');
		if (slash != std::string::npos)
			name = name.substr(slash + 1);
		if (name.size() < 5 || lower(name.substr(name.size() - 4)) != ".png")
			continue;
		name.resize(name.size() - 4);
		if (seen.insert(name).second)
			out.push_back(name);
	}
	return out;
}

std::vector<std::string> parseTree(const std::string& text)
{
	std::vector<std::string> out;
	const json j = json::parse(text, nullptr, false);
	if (!j.is_object())
		return out;
	const json tree = j.value("tree", json::array());
	for (const auto& e : tree) {
		if (!e.is_object() || e.value("type", std::string()) != "blob")
			continue;
		std::string name = e.value("path", std::string());
		if (name.size() > 4 && lower(name.substr(name.size() - 4)) == ".png")
			out.push_back(name.substr(0, name.size() - 4));
	}
	return out;
}

std::string match(const std::vector<std::string>& listing, const Request& game)
{
	const auto fileTags = tags(game.fileName);
	auto best = [&](const std::vector<const std::string*>& found) {
		const std::string* pick = nullptr;
		int pickScore = 0;
		for (const auto* e : found) {
			int s = score(*e, fileTags);
			if (!pick || s > pickScore || (s == pickScore && e->size() < pick->size())) {
				pick = e;
				pickScore = s;
			}
		}
		return pick ? *pick : std::string();
	};
	for (const auto& name : game.names) {
		const std::string k = key(mainTitle(name));
		if (k.size() < 2)
			continue;
		std::vector<const std::string*> exact, bySeries;
		std::set<std::string> seriesTitles;
		for (const auto& e : listing) {
			const std::string title = mainTitle(e);
			if (key(title) == k)
				exact.push_back(&e);
			else {
				// "Halo" may be listed as "Halo - Combat Evolved"; accept that
				// only when one game fits.
				auto dash = title.find(" - ");
				if (dash != std::string::npos && key(title.substr(0, dash)) == k) {
					bySeries.push_back(&e);
					seriesTitles.insert(title);
				}
			}
		}
		if (!exact.empty())
			return best(exact);
		if (seriesTitles.size() == 1)
			return best(bySeries);
	}
	return {};
}

}

Covers::Covers() : thread_([this] { loop(); }) {}

Covers::~Covers()
{
	stop();
}

void Covers::stop()
{
	{
		std::lock_guard<std::mutex> _(lock_);
		stop_ = true;
		queue_.clear();
	}
	wake_.notify_all();
	if (thread_.joinable())
		thread_.join();
}

// A store is a console's box art ("xbox") or its title screens ("xbox/titles").
static fs::path coverDir(const std::string& store)
{
	auto slash = store.find('/');
	if (slash != std::string::npos)
		return paths::consoleRoot(store.substr(0, slash)) / "covers" / store.substr(slash + 1);
	const std::string& consoleId = store;
	return paths::consoleRoot(consoleId) / "covers";
}

Covers::State& Covers::state(const std::string& consoleId)
{
	State& s = states_[consoleId];
	if (!s.loaded) {
		s.loaded = true;
		std::string text;
		if (paths::readFile(coverDir(consoleId) / "covers.json", text)) {
			const json j = json::parse(text, nullptr, false);
			if (j.is_object()) {
				// Bind the objects: items() of a temporary would dangle.
				const json files = j.value("files", json::object());
				const json failed = j.value("failed", json::object());
				for (const auto& [path, file] : files.items())
					if (file.is_string())
						s.files[path] = file.get<std::string>();
				for (const auto& [name, when] : failed.items())
					if (when.is_number_integer())
						s.failed[name] = when.get<int64_t>();
			}
		}
	}
	return s;
}

void Covers::save(const std::string& consoleId)
{
	const State& s = states_[consoleId];
	json j{ { "files", s.files }, { "failed", s.failed } };
	std::error_code ec;
	fs::create_directories(coverDir(consoleId), ec);
	paths::writeFileAtomic(coverDir(consoleId) / "covers.json", j.dump(1) + "\n");
}

std::string Covers::cover(const std::string& consoleId, const std::string& gamePath, Kind kind)
{
	std::lock_guard<std::mutex> _(lock_);
	State& s = state(kind == Kind::TitleScreen ? consoleId + "/titles" : consoleId);
	auto it = s.files.find(gamePath);
	return it == s.files.end() ? std::string() : it->second;
}

void Covers::fetch(const Console& console, std::vector<covers::Request> games, std::function<void()> changed)
{
	if (console.thumbnails.empty())
		return;
	{
		std::lock_guard<std::mutex> _(lock_);
		if (stop_)
			return;
		queue_.erase(std::remove_if(queue_.begin(), queue_.end(),
						 [&](const Job& j) { return j.consoleId == console.id; }),
			queue_.end());
		queue_.push_back(Job{ console.id, console.thumbnails, std::move(games), std::move(changed) });
	}
	wake_.notify_all();
}

void Covers::loop()
{
	for (;;) {
		Job job;
		{
			std::unique_lock<std::mutex> l(lock_);
			wake_.wait(l, [this] { return stop_ || !queue_.empty(); });
			if (stop_)
				return;
			job = std::move(queue_.front());
			queue_.pop_front();
		}
		run(job);
	}
}

void Covers::run(Job& job)
{
	runKind(job, job.consoleId, "Named_Boxarts");
	if (!stop_)
		runKind(job, job.consoleId + "/titles", "Named_Titles");
}

void Covers::runKind(Job& job, const std::string& store, const std::string& kind)
{
	const fs::path dir = coverDir(store);
	const auto from = sources(job.system, kind);
	const int64_t now = int64_t(std::time(nullptr));
	std::error_code ec;
	fs::create_directories(dir, ec);
	// One line per step, so a failure can be read from the covers folder.
	std::string status;
	auto note = [&](const std::string& line) {
		status += line + "\n";
		paths::writeFileAtomic(dir / "status.txt", status);
	};

	// The listing: first line is when it was fetched, then one name per line.
	std::vector<std::string> listing;
	int64_t fetched = 0;
	{
		std::ifstream f(dir / "index.txt");
		std::string line;
		if (std::getline(f, line))
			fetched = std::atoll(line.c_str());
		while (std::getline(f, line))
			if (!line.empty())
				listing.push_back(line);
	}
	if (listing.empty() || now - fetched > kWeek) {
		for (const auto& source : from) {
			std::string body, error;
			if (!http::get(source.listing, body, error)) {
				note("Cover list from " + source.name + " failed: " + error);
				continue;
			}
			auto fresh = source.json ? covers::parseTree(body) : covers::parseListing(body);
			if (fresh.empty()) {
				note("Cover list from " + source.name + " had no covers (" + std::to_string(body.size()) + " bytes)");
				continue;
			}
			note("Cover list from " + source.name + ": " + std::to_string(fresh.size()) + " covers");
			listing = std::move(fresh);
			std::string text = std::to_string(now) + "\n";
			for (const auto& n : listing)
				text += n + "\n";
			paths::writeFileAtomic(dir / "index.txt", text);
			break;
		}
	} else
		note("Cover list cached: " + std::to_string(listing.size()) + " covers");
	if (listing.empty())
		return;
	int matched = 0, downloaded = 0, failed = 0;
	std::string firstError;
	for (const auto& game : job.games) {
		if (stop_)
			return;
		const std::string name = covers::match(listing, game);
		const fs::path file = dir / paths::fromUtf8(safeFile(name) + ".png");
		const std::string fileText = paths::toUtf8(file);
		bool have = false, failedRecently = false;
		{
			std::lock_guard<std::mutex> _(lock_);
			State& s = state(store);
			if (name.empty()) {
				if (s.files.erase(game.path)) {
					save(store);
					if (job.changed) job.changed();
				}
				continue;
			}
			matched++;
			auto it = s.files.find(game.path);
			have = it != s.files.end() && it->second == fileText && fs::is_regular_file(file, ec);
			auto f = s.failed.find(name);
			failedRecently = f != s.failed.end() && now - f->second < kWeek;
		}
		if (have)
			continue;
		bool ok = fs::is_regular_file(file, ec) && isPng(file);
		if (!ok && !failedRecently) {
			fs::path part = file;
			part += ".part";
			for (const auto& source : from) {
				std::string error;
				ok = http::download(source.folder + covers::urlEncode(name) + ".png", part,
						DownloadLimits{ 0, limits::kCoverDownload }, {}, stop_, error);
				if (ok && !isPng(part))
					ok = false, error = "not a PNG";
				if (ok)
					break;
				if (firstError.empty())
					firstError = name + " from " + source.name + ": " + error;
				if (stop_)
					break;
			}
			if (ok)
				fs::rename(part, file, ec), ok = !ec;
			fs::remove(part, ec);
			ok ? downloaded++ : failed++;
		}
		if (stop_)
			return;
		std::lock_guard<std::mutex> _(lock_);
		State& s = state(store);
		if (ok) {
			s.files[game.path] = fileText;
			s.failed.erase(name);
		} else if (!failedRecently)
			s.failed[name] = now;
		save(store);
		if (ok && job.changed)
			job.changed();
	}
	note(std::to_string(job.games.size()) + " games, " + std::to_string(matched) + " matched, " +
		 std::to_string(downloaded) + " downloaded, " + std::to_string(failed) + " failed");
	if (!firstError.empty())
		note("First failure: " + firstError);
}
