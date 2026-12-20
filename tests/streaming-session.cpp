// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/streaming-session.h"
#include <chrono>
#include <fstream>
#include <iostream>
#include <stdexcept>

#define REQUIRE(expr) do { if (!(expr)) throw std::runtime_error(#expr); } while (0)

int main()
{
    namespace fs = std::filesystem;
    auto path = fs::temp_directory_path() /
        ("arcadia-test-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()) + ".json");
    try {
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
