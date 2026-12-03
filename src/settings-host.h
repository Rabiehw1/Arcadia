// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
class App;
struct SDL_Window;

class SettingsHost {
public:
	void draw(App& app, SDL_Window* window);
	void close();
	void reset();

private:
	void* child_ = nullptr;
	unsigned long pid_ = 0;
	bool closing_ = false;
	bool detached_ = false;
};
