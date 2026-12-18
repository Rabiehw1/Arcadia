// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
class App;
struct SDL_Window;

#ifdef _WIN32
#include <memory>
#include <cstdint>
#include <string>

class PowerOn {
public:
	bool active() const { return state_ != State::Idle; }
	bool starting() const { return state_ == State::Starting; }
	void draw(App& app, SDL_Window* window);
	void stop();

private:
	std::string consoleId_;
	std::wstring starting_;
	void trace(const char* message, unsigned long pid = 0) const;
	struct Stream;
	enum class State { Idle, Loading, Playing, Release, Starting };
	State state_ = State::Idle;
	std::shared_ptr<Stream> stream_;
	struct Cover;
	std::shared_ptr<Cover> cover_;
	uint64_t visible_ = 0;
	unsigned audio_ = 0;
	bool armed_ = false;
	uint64_t since_ = 0, neutral_ = 0;
	void closeMedia();
	bool updateVideo(uint64_t now);
};
#else
struct PowerOn {
	bool active() const { return false; }
	bool starting() const { return false; }
	void draw(App&, SDL_Window*) {}
	void stop() {}
};
#endif
