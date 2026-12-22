// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/console.h"
#include "../src/process.h"
#include "../src/install.h"
#include <fstream>
#include <algorithm>
#include <chrono>
#include <iostream>
#include <nlohmann/json.hpp>
#include <thread>

// Use an isolated console ID, never the real installation or its save data.
static bool exerciseInstall(Console fixture, const fs::path& binary) {
    fixture.id = "test-import-" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
    const auto root = paths::exeDir() / "consoles" / fixture.id;
    if (!fs::create_directory(root)) return false;
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path, ec); }
    } cleanup{root};
    const auto source = root / "test source";
    fs::create_directory(source);
    fs::copy_file(binary, source / fixture.exe);
    std::ofstream(source / "unrelated.txt") << "skip me";
    std::string error;
    fixture.localOnly = false;
    if (installLocal(fixture, source, error)) return false;
    fixture.localOnly = true;
    if (!installLocal(fixture, source, error)) return false;
    const auto first = loadState(fixture).current;
    if (!first || fs::exists(installDir(fixture, *first) / "unrelated.txt")) return false;
    if (!installLocal(fixture, source, error)) return false;
    const auto second = loadState(fixture);
    if (!second.current || !second.previous || second.previous->id != first->id ||
        second.current->id == first->id) return false;
    std::ofstream(source / fixture.exe, std::ios::trunc) << "invalid";
    if (installLocal(fixture, source, error)) return false;
    auto saved = loadState(fixture).current;
    if (!saved || saved->id != second.current->id || !rollBack(fixture, error)) return false;
    auto restored = loadState(fixture).current;
    return restored && restored->id == first->id;
}

int main(int argc, char** argv) try {
    std::vector<std::string> errors;
    auto all = loadConsoles(errors);
    for (auto& e : errors) std::cerr << e << "\n";
    auto item = std::find_if(all.begin(), all.end(), [](const Console& c) { return c.id == "snes"; });
    if (!errors.empty() || item == all.end()) return 1;
    auto& c = *item;
    if (!c.localOnly || !c.requiresGame || c.exe != "mosaic.exe" || c.emulator != "Mosaic" ||
        c.extensions != std::vector<std::string>{".sfc", ".smc"} ||
        c.tvFullscreenArgs != std::vector<std::string>{"--fullscreen"}) return 2;
    if (!c.settings.directPages || c.settings.pages.size() != 8 ||
        c.settings.file != "mosaic.ini" || c.settings.catalog != "snes-settings.json") return 11;
    std::ifstream catalog(paths::exeDir() / "assets" / c.settings.catalog);
    auto fields = nlohmann::json::parse(catalog);
    std::map<std::string,int> counts;
    for (const auto& field : fields) {
        ++counts[field.at("page").get<std::string>()];
        const auto& choices = field.at("choices");
        if (!choices.empty() && std::find(choices.begin(), choices.end(), field.at("default")) == choices.end())
            return 12;
    }
    for (const auto& page : c.settings.pages)
        if (!counts[page]) return 13;
    if (!exerciseInstall(c, fs::absolute(argv[0]))) return 10;
    auto root = paths::exeDir() / "test session";
    auto data = paths::toUtf8(root / "user data"), logs = paths::toUtf8(root / "session logs");
    std::string game = argc == 3 ? argv[2] : "D:/Example folder/test (U).smc";
    std::map<std::string,std::string> vars{{"data",data},{"logs",logs},{"game",game}};
    std::vector<std::string> args;
    for (auto& a : c.args) args.push_back(expandArg(a, vars));
    for (auto& a : c.gameArgs) args.push_back(expandArg(a, vars));
    if (args != std::vector<std::string>{"-config_path",data,"-logs_path",logs,game}) return 3;
    if (argc == 1) return 0;
    if (argc != 3) return 4;
    fs::path dir = paths::fromUtf8(argv[1]);
    args.insert(args.begin(), {"--frames","120"});
    Process child;
    std::string error;
    if (!child.start(dir / c.exe, args, dir, error)) {
        std::cerr << error << "\n";
        return 5;
    }
    const auto pid = child.id();
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(35);
    while (child.running()) {
        if (std::chrono::steady_clock::now() >= deadline) {
            child.terminate();
            return 6;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(25));
    }
    std::string status;
    if (child.exitCode() || !paths::readFile(root / "session logs" / "last-session.json", status))
        return 7;
    std::cout << status << "\n";
    auto record = nlohmann::json::parse(status);
    return pid && record.at("pid") == pid && record.at("state") == "exited" ? 0 : 8;
} catch (const std::exception& e) {
    std::cerr << e.what() << "\n";
    return 9;
}
