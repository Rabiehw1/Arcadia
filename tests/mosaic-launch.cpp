// SPDX-License-Identifier: GPL-2.0-or-later
#include "../src/console.h"
#include "../src/process.h"
#include <algorithm>
#include <chrono>
#include <iostream>
#include <nlohmann/json.hpp>
#include <thread>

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
