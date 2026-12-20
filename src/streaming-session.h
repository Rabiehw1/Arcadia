// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include <filesystem>
#include <optional>
#include <string>
#include <SDL.h>

namespace streaming {
// Hundredths of a frame per second. Zero keeps Moonlight's negotiated cadence.
unsigned gameRate(const std::string& console, const std::filesystem::path& game);
void publishGame(SDL_Window* window, unsigned long pid, unsigned rate);

struct TvRequest {
    std::string game;
    int width = 0, height = 0;
};

// Keep the test library and the installed library from consuming one another’s requests.
constexpr const char* requestName(bool preview)
{
    return preview ? "tv-preview-request.json" : "tv-request.json";
}

// A launch can complete after the current frame sampled its tick count.
constexpr Uint64 sessionAge(Uint64 now, Uint64 started)
{
    return now > started ? now - started : 0;
}

std::optional<TvRequest> takeRequest(const std::filesystem::path& file);

// One open-only request per confirmed loss. Never synthesize a global key or
// transfer a pending pause to a different game or a local session.
class DisconnectPause {
    bool connected = false;
    bool duringIntro = false;
    unsigned long target = 0;
public:
    void observe(bool streaming, unsigned long gamePid, bool launching);
    bool deliver(unsigned long gamePid, bool launching);
};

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
