// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <string>
#include <vector>
struct SDL_Window;
class App;

namespace streaming {
struct Tile {
    std::string id, name, artwork;
    long long played = 0;
    bool bookmark = false;
};

std::string gameId(const std::string& console, const std::string& path);
std::vector<Tile> selectTiles(std::vector<Tile> games, const std::string& policy);
void settings(App& app);
void tick(App& app, SDL_Window* window);
#ifdef _WIN32
bool tvActive();
void gameStarted(const std::string& console, const std::string& path);
#endif
void shutdown(SDL_Window* window);
bool takeLibraryFocus();
bool previewSettings();
void showSettings();
}
