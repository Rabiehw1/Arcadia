// SPDX-License-Identifier: GPL-2.0-or-later
#include "streaming-session.h"
#include <windows.h>
#include <SDL_syswm.h>
#include "private_display.h"
#include "region.h"
#include <algorithm>
#include <array>
#include <chrono>
#include <fstream>
#include <nlohmann/json.hpp>

namespace streaming {
unsigned gameRate(const std::string& console, const std::filesystem::path& game)
{
    auto name = game.filename().u8string();
    std::string text(name.begin(), name.end());
    for (auto& c : text) if (c >= 'A' && c <= 'Z') c += 'a' - 'A';
    bool pal = false, ntsc = false;
    for (size_t i = 0; (i = text.find_first_of("([", i)) != std::string::npos;) {
        const auto end = text.find(text[i] == '(' ? ')' : ']', i + 1);
        if (end == std::string::npos) break;
        auto tag = text.substr(i + 1, end - i - 1);
        i = end + 1;
        if (tag == "pal60" || tag == "pal-60" || tag == "pal 60" || tag == "60hz") return 5994;
        if (tag == "pal50" || tag == "pal-50" || tag == "pal 50" || tag == "50hz") return 5000;
        if (tag == "ntsc" || tag.rfind("ntsc-", 0) == 0) ntsc = true;
        if (tag == "pal") pal = true;
        // Region alone doesn't indicate a 50 Hz mode on HD consoles.
        if (console == "xbox360" || console == "ps3") continue;
        const auto region = canonicalRegion(tag);
        if (region == "usa" || region == "japan" || region == "korea") ntsc = true;
        if (region == "europe" || region == "australia") pal = true;
    }
    if (console == "n64") {
        // Read the country byte from a recognized raw cartridge in any byte order.
        std::array<unsigned char,64> h{};
        std::ifstream in(game, std::ios::binary);
        if (in.read(reinterpret_cast<char*>(h.data()), h.size())) {
            int swap = h[0] == 0x80 ? 0 : h[0] == 0x37 ? 1 : 3;
            if (h[0 ^ swap] == 0x80 && h[1 ^ swap] == 0x37 && h[2 ^ swap] == 0x12 && h[3 ^ swap] == 0x40) {
                auto code = h[0x3e ^ swap];
                if (std::string("DFIPSUXY").find(code) != std::string::npos) return 5000;
                if (std::string("EJ").find(code) != std::string::npos) return 5994;
            }
        }
    }
    return pal == ntsc ? 0 : pal ? 5000 : 5994;
}

// Expose only a running TV child and its rate, never its arguments or media path.
void publishGame(SDL_Window* window, unsigned long pid, unsigned rate)
{
    SDL_SysWMinfo wm{};
    SDL_VERSION(&wm.version);
    if (!window || !SDL_GetWindowWMInfo(window, &wm) || wm.subsystem != SDL_SYSWM_WINDOWS) return;
    auto hwnd = wm.info.win.window;
    constexpr auto child = L"Arcadia.TV.Game.v1";
    constexpr auto cadence = L"Arcadia.TV.Rate.v1";
    RemovePropW(hwnd, child);
    RemovePropW(hwnd, cadence);
    if (pid) {
        if (rate) SetPropW(hwnd, cadence, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(rate)));
        SetPropW(hwnd, child, reinterpret_cast<HANDLE>(static_cast<ULONG_PTR>(pid)));
    }
}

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
    if (GetEnvironmentVariableW(L"ARCADIA_PRIVATE_TV",nullptr,0)) {
        MONITORINFOEXW tv {};
        return private_tv::locate(tv);
    }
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
