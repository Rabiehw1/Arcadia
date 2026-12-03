// SPDX-License-Identifier: GPL-2.0-or-later
// Box art from libretro-thumbnails (thumbnails.libretro.com), downloaded on
// the user's machine for the games in their library only.
//
// Per console, Arcadia keeps the Named_Boxarts and Named_Titles listings
// (refreshed weekly), matches each game by name, downloads missing images in
// the background and remembers which file belongs to which game. Box art
// lives under <data>/consoles/<id>/covers, title screens in covers/titles.
#pragma once
#include "console.h"
#include "paths.h"
#include <atomic>
#include <condition_variable>
#include <deque>
#include <functional>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace covers
{
// What a game can be called, best guess first: the catalog title, the
// disc's own title, the file name.
struct Request
{
	std::string path;               // the game file, UTF-8
	std::vector<std::string> names;
	std::string fileName;           // for region and version tags
};

// Lower case letters and digits only; "&" counts as "and".
std::string key(const std::string& name);
// The best listing entry for a game, or "" if none fits.
std::string match(const std::vector<std::string>& listing, const Request& game);
// Names of the .png files in an Apache directory listing, decoded.
std::vector<std::string> parseListing(const std::string& html);
// Names of the .png files in a GitHub tree listing (git/trees API).
std::vector<std::string> parseTree(const std::string& json);
std::string urlEncode(const std::string& s);
}

class Covers
{
public:
	Covers();
	~Covers();
	// Stops the download thread; call before what `changed` callbacks use goes away.
	void stop();

	enum class Kind { BoxArt, TitleScreen };
	// The downloaded box art or title screen for a game, or "" (UI thread).
	std::string cover(const std::string& consoleId, const std::string& gamePath, Kind kind = Kind::BoxArt);

	// Queues a background pass for one console; replaces a pass not yet
	// started for the same console. `changed` runs on the download thread
	// whenever a game gains a cover.
	void fetch(const Console& console, std::vector<covers::Request> games, std::function<void()> changed);

private:
	struct Job
	{
		std::string consoleId, system;
		std::vector<covers::Request> games;
		std::function<void()> changed;
	};
	struct State
	{
		bool loaded = false;
		std::map<std::string, std::string> files;  // game path -> cover file
		std::map<std::string, int64_t> failed;     // cover name -> last failed download
	};
	State& state(const std::string& consoleId);  // lock held
	void save(const std::string& consoleId);     // lock held
	void run(Job& job);
	void runKind(Job& job, const std::string& store, const std::string& kind);
	void loop();

	std::mutex lock_;
	std::condition_variable wake_;
	std::deque<Job> queue_;
	std::map<std::string, State> states_;
	std::atomic<bool> stop_{ false };
	std::thread thread_;
};
