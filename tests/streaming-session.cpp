// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/streaming-session.h"
#include <windows.h>
#include <charconv>
#include <chrono>
#include <string_view>
#include <fstream>
#include <iostream>
#include <stdexcept>

#define REQUIRE(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (0)

static void testDisconnect()
{
    const auto pid = GetCurrentProcessId();
    const auto name = L"Local\\Arcadia.GameMenu.Pause.v1." + std::to_wstring(pid);
    streaming::DisconnectPause pause;
    pause.observe(false, pid, false);
    REQUIRE(!pause.deliver(pid, false));
    pause.observe(true, 0, false);
    pause.observe(false, pid, false);
    REQUIRE(!pause.deliver(pid, false)); // child still starting
    auto event = CreateEventW(nullptr, FALSE, FALSE, name.c_str());
    REQUIRE(event && GetLastError() != ERROR_ALREADY_EXISTS);
    REQUIRE(pause.deliver(pid, false));
    REQUIRE(WaitForSingleObject(event, 0) == WAIT_OBJECT_0);
    pause.observe(false, pid, false);
    REQUIRE(!pause.deliver(pid, false));
    REQUIRE(WaitForSingleObject(event, 0) == WAIT_TIMEOUT);

    pause.observe(true, pid, false);
    pause.observe(false, pid, false);
    pause.observe(true, pid, false); // reconnect cancels an undelivered request
    REQUIRE(!pause.deliver(pid, false));
    pause.observe(false, pid, false);
    REQUIRE(!pause.deliver(pid + 1, false));
    REQUIRE(!pause.deliver(pid, false)); // no stale request on process reuse
    pause.observe(true, 0, false);
    pause.observe(false, 0, false); // dropped in the library
    REQUIRE(!pause.deliver(pid, false));
    pause.observe(true, 0, true);
    pause.observe(false, 0, true); // dropped while Power On owned the window
    REQUIRE(!pause.deliver(0, true));
    REQUIRE(pause.deliver(pid, false));
    REQUIRE(WaitForSingleObject(event, 0) == WAIT_OBJECT_0);
    REQUIRE(!pause.deliver(pid, false));
    pause.observe(true, 0, true);
    pause.observe(false, 0, true);
    REQUIRE(!pause.deliver(0, false)); // cancelled launch
    REQUIRE(!pause.deliver(pid, false));
    REQUIRE(WaitForSingleObject(event, 0) == WAIT_TIMEOUT);
    CloseHandle(event);
}

int main(int argc, char** argv)
{
    // Optional integration mode for the emulator's isolated Windows test.
    if (argc == 2) {
        std::string_view arg(argv[1]);
        unsigned long pid = 0;
        const auto end = arg.data() + arg.size();
        auto parsed = std::from_chars(arg.data(), end, pid);
        if (parsed.ec != std::errc() || parsed.ptr != end || !pid) return 2;
        streaming::DisconnectPause pause;
        pause.observe(true, pid, false);
        pause.observe(false, pid, false);
        return pause.deliver(pid, false) && !pause.deliver(pid, false) ? 0 : 1;
    }
    if (argc != 1) return 2;
    namespace fs = std::filesystem;
    auto path = fs::temp_directory_path() /
        ("arcadia-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    try {
        testDisconnect();
        REQUIRE(streaming::sessionAge(598, 601) == 0);
        REQUIRE(streaming::sessionAge(601, 601) == 0);
        REQUIRE(streaming::sessionAge(20602, 601) == 20001);
        REQUIRE(std::string(streaming::requestName(true)) == "tv-preview-request.json");
        REQUIRE(std::string(streaming::requestName(false)) == "tv-request.json");
        const std::string id(64, 'a');
        auto write = [&](const std::string& data) {
            std::ofstream file(path, std::ios::binary);
            REQUIRE(file << data);
        };
        auto tile = "{\"game\":\"" + id + "\",\"width\":1920,\"height\":1080}";
        write(tile);
        auto req = streaming::takeRequest(path);
        REQUIRE(req && req->game == id && req->width == 1920 && req->height == 1080);
        REQUIRE(!streaming::takeRequest(path));
        write(tile);
        fs::last_write_time(path, fs::file_time_type::clock::now() - std::chrono::seconds(60));
        REQUIRE(!streaming::takeRequest(path));
        for (const auto& data : {std::string(4100, ' '), std::string("{"),
                std::string(R"({"game":"path.exe","width":640,"height":480})"),
                std::string(R"({"game":"","width":4294968576,"height":1080})"),
                std::string(R"({"game":"","width":-1,"height":720})")}) {
            write(data);
            REQUIRE(!streaming::takeRequest(path));
        }
        write(R"({"game":"","width":0,"height":0})");
        auto library = streaming::takeRequest(path);
        REQUIRE(library && library->game.empty());

        // Only SDL's in-memory video driver can be initialized by this test.
        SDL_SetMainReady();
        REQUIRE(SDL_SetHintWithPriority(SDL_HINT_VIDEODRIVER, "dummy", SDL_HINT_OVERRIDE));
        REQUIRE(SDL_VideoInit("dummy") == 0);
        auto window = SDL_CreateWindow("Test", 40, 52, 480, 320, SDL_WINDOW_RESIZABLE);
        REQUIRE(window);
        streaming::TvWindow tv;
        REQUIRE(tv.enter(window, *req));
        REQUIRE(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
        REQUIRE(tv.enter(window, *library));
        REQUIRE(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN);
        tv.restore(window);
        REQUIRE(!(SDL_GetWindowFlags(window) & SDL_WINDOW_FULLSCREEN));
        int w,h,x,y;
        SDL_GetWindowPosition(window, &x, &y);
        SDL_GetWindowSize(window, &w, &h);
        REQUIRE(x == 40 && y == 52 && w == 480 && h == 320);
        SDL_DestroyWindow(window);
        SDL_VideoQuit();
        return 0;
    } catch (const std::exception& e) {
        std::cerr << e.what() << " " << SDL_GetError() << '\n';
        std::error_code ec;
        fs::remove(path, ec);
        SDL_Quit();
        return 1;
    }
}
