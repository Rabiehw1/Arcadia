// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <SDL.h>

namespace streaming {
struct TvRequest {
    std::string game;
    int width = 0, height = 0;
};

std::optional<TvRequest> takeRequest(const std::filesystem::path& file);

// Remember the local library window across the whole TV session, including reconnects.
class TvWindow {
    bool active = false;
    int x = 0, y = 0, w = 0, h = 0;
    Uint32 flags = 0;
public:
    bool enter(SDL_Window* window, const TvRequest& request);
    void restore(SDL_Window* window);
};
}
