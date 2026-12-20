// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/streaming-session.h"
#include "../src/process.h"
#include "../tools/arcadia_tv.h"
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

static int childProbe(bool tv)
{
    wchar_t value[16] = {};
    if (arcadia_tv::active() != tv ||
        !GetEnvironmentVariableW(L"ARCADIA_TEST_SENTINEL", value, 16) ||
        std::wstring_view(value) != L"\u00e9") return 3;
    if (!tv) return arcadia_tv::take_pause() ? 4 : 0;
    if (arcadia_tv::take_pause(false)) return 5;
    const auto name = L"Local\\Arcadia.Test.Consumed." + std::to_wstring(GetCurrentProcessId());
    auto ack = CreateEventW(nullptr, FALSE, FALSE, name.c_str());
    if (!ack) return 6;
    for (int i = 0; i < 2; ++i) {
        auto deadline = GetTickCount64() + 5000;
        while (!arcadia_tv::take_pause()) {
            if (GetTickCount64() >= deadline) return 7;
            Sleep(5);
        }
        if (arcadia_tv::take_pause()) return 8;
        if (!SetEvent(ack)) return 9;
    }
    CloseHandle(ack);
    return 0;
}

static void testChild(SDL_Window* library=nullptr)
{
    REQUIRE(SetEnvironmentVariableW(L"ARCADIA_TEST_SENTINEL", L"\u00e9"));
    for (bool tv : {false, true, false}) {
        // Exercise both setting and clearing a conflicting inherited value.
        REQUIRE(SetEnvironmentVariableW(L"Arcadia_Tv_Session", tv ? L"0" : L"1"));
        Process child;
        std::string error;
        const auto dir = paths::exeDir();
        REQUIRE(child.start(dir / "arcadia-tv-tests.exe", {tv ? "--tv" : "--desktop"}, dir, error, tv));
        const auto deadline = GetTickCount64() + 10000;
        if (tv) {
            const auto id = child.id();
            if (library) {
                streaming::publishGame(library,id,5000);
                Sleep(500);
                streaming::publishGame(library,id,5994);
                Sleep(500);
                streaming::publishGame(library,0,0);
                Sleep(200);
            }
            const auto name = L"Local\\Arcadia.Test.Consumed." + std::to_wstring(id);
            auto ack = CreateEventW(nullptr, FALSE, FALSE, name.c_str());
            REQUIRE(ack);
            streaming::DisconnectPause pause;
            for (int i = 0; i < 2; ++i) {
                pause.observe(true, id, false);
                pause.observe(false, id, false);
                while (!pause.deliver(id, false)) {
                    REQUIRE(child.running() && GetTickCount64() < deadline);
                    Sleep(5);
                }
                REQUIRE(WaitForSingleObject(ack, 5000) == WAIT_OBJECT_0);
            }
            CloseHandle(ack);
        }
        while (child.running()) {
            REQUIRE(GetTickCount64() < deadline);
            Sleep(5);
        }
        REQUIRE(child.exitCode() == 0);
    }
    REQUIRE(SetEnvironmentVariableW(L"ARCADIA_TEST_SENTINEL", nullptr));
    REQUIRE(SetEnvironmentVariableW(L"ARCADIA_TV_SESSION", nullptr));
}

int main(int argc, char** argv)
{
    // Optional integration mode for the emulator's isolated Windows test.
    if (argc == 2) {
        std::string_view arg(argv[1]);
        if (arg == "--publish") {
            // Optional real HWND test, never show or focus this SDL window.
            SDL_SetMainReady();
            if (SDL_VideoInit("windows")) return 10;
            auto window=SDL_CreateWindow("TV test",0,0,64,64,SDL_WINDOW_HIDDEN);
            if (!window) return 11;
            testChild(window);
            SDL_DestroyWindow(window);
            SDL_VideoQuit();
            return 0;
        }
        if (arg == "--desktop" || arg == "--tv") return childProbe(arg == "--tv");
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
        REQUIRE(streaming::gameRate("n64","Cart (E) [!].z64")==5000);
        REQUIRE(streaming::gameRate("ps1","Game (NA).cue")==5994);
        REQUIRE(streaming::gameRate("wii","Game (Europe) [PAL60].rvz")==5994);
        REQUIRE(streaming::gameRate("ps3","Game (Europe).iso")==0);
        REQUIRE(streaming::gameRate("xbox360","Game (USA).zar")==0);
        REQUIRE(streaming::gameRate("ps2","Game (Japan) (Europe).iso")==0);
        REQUIRE(streaming::gameRate("saturn","European PALace (World).chd")==0);
        REQUIRE(streaming::gameRate("dreamcast","Game (Australia).chd")==5000);
        REQUIRE(streaming::gameRate("gamecube","Game [NTSC-J].iso")==5994);
        testDisconnect();
        testChild();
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
        for (unsigned swap : {0u,1u,3u}) {
            std::string h(64,0);
            h[0^swap]=char(0x80); h[1^swap]=0x37;
            h[2^swap]=0x12; h[3^swap]=0x40;
            h[0x3e^swap]='P';
            write(h);
            REQUIRE(streaming::gameRate("n64",path)==5000);
            h[0x3e^swap]='E';
            write(h);
            REQUIRE(streaming::gameRate("n64",path)==5994);
        }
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
