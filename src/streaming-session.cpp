// SPDX-License-Identifier: GPL-2.0-or-later
#include "streaming-session.h"
#include <windows.h>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace streaming {
void DisconnectPause::observe(bool streaming, unsigned long gamePid, bool launching)
{
    if (streaming) {
        target = 0;
        duringIntro = false;
    } else if (connected) {
        target = gamePid;
        duringIntro = !gamePid && launching;
    }
    connected = streaming;
}

bool DisconnectPause::deliver(unsigned long gamePid, bool launching)
{
    if (duringIntro) {
        if (!gamePid && launching) return false;
        target = gamePid;
        duringIntro = false;
    }
    if (target != gamePid) target = 0;
    if (!target) return false;
    // The emulator owns an auto-reset event for its game session. Older builds
    // have no event. Never send a toggle that could unpause an existing menu.
    const auto name = L"Local\\Arcadia.GameMenu.Pause.v1." + std::to_wstring(target);
    HANDLE event = OpenEventW(EVENT_MODIFY_STATE, FALSE, name.c_str());
    if (!event) return false;
    const bool sent = SetEvent(event) != FALSE;
    CloseHandle(event);
    if (sent) target = 0;
    return sent;
}

std::optional<TvRequest> takeRequest(const std::filesystem::path& file)
{
    namespace fs = std::filesystem;
    std::error_code ec;
    auto stamp = fs::last_write_time(file, ec);
    if (ec) return {};
    auto age = fs::file_time_type::clock::now() - stamp;
    // Helios atomically replaces this file. Remove stale requests and consume only once.
    if (age > std::chrono::seconds(45) || age < -std::chrono::seconds(5)) {
        fs::remove(file, ec);
        return {};
    }
    char buffer[4097];
    std::ifstream in(file, std::ios::binary);
    if (!in) return {};
    in.read(buffer, sizeof buffer);
    auto size = in.gcount();
    if (!in.eof() && size != sizeof buffer) return {};
    in.close();
    if (!fs::remove(file, ec) || ec || size > 4096) return {};
    auto json = nlohmann::json::parse(buffer, buffer + size, nullptr, false);
    if (!json.is_object() || !json["game"].is_string() ||
        !json["width"].is_number_unsigned() || !json["height"].is_number_unsigned() ||
        json["width"] > 7680u || json["height"] > 4320u) return {};
    auto id = json["game"].get<std::string>();
    if (!id.empty() && (id.size() != 64 || id.find_first_not_of("0123456789abcdef") != std::string::npos))
        return {};
    return TvRequest{id, json["width"].get<int>(), json["height"].get<int>()};
}

bool TvWindow::enter(SDL_Window* window, const TvRequest& request)
{
    if (!active) {
        flags = SDL_GetWindowFlags(window);
        SDL_RestoreWindow(window);
        SDL_GetWindowPosition(window, &x, &y);
        SDL_GetWindowSize(window, &w, &h);
        active = true;
    } else {
        SDL_SetWindowFullscreen(window, 0);
        SDL_SetWindowDisplayMode(window, nullptr);
        SDL_RestoreWindow(window);
    }
    SDL_SetWindowPosition(window, SDL_WINDOWPOS_CENTERED_DISPLAY(0), SDL_WINDOWPOS_CENTERED_DISPLAY(0));
    SDL_DisplayMode target{}, actual{}, desktop{};
    target.w = request.width;
    target.h = request.height;
    bool different = SDL_GetDesktopDisplayMode(0, &desktop) == 0 && (desktop.w != target.w || desktop.h != target.h);
    bool exact = different && target.w >= 640 && target.h >= 360 &&
        SDL_GetClosestDisplayMode(0, &target, &actual) && target.w == actual.w && target.h == actual.h &&
        SDL_SetWindowDisplayMode(window, &actual) == 0;
    if (!exact || SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN) != 0) {
        SDL_SetWindowDisplayMode(window, nullptr);
        if (SDL_SetWindowFullscreen(window, SDL_WINDOW_FULLSCREEN_DESKTOP) != 0) {
            restore(window);
            return false;
        }
    }
    SDL_RaiseWindow(window);
    return true;
}

void TvWindow::restore(SDL_Window* window)
{
    if (!active) return;
    SDL_SetWindowFullscreen(window, 0);
    SDL_SetWindowDisplayMode(window, nullptr);
    SDL_RestoreWindow(window);
    SDL_SetWindowSize(window, w, h);
    SDL_SetWindowPosition(window, x, y);
    if (flags & SDL_WINDOW_MAXIMIZED) SDL_MaximizeWindow(window);
    if (flags & SDL_WINDOW_MINIMIZED) SDL_MinimizeWindow(window);
    active = false;
}
}
