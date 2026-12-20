// SPDX-License-Identifier: GPL-2.0-or-later
#include "streaming.h"
#include "sha256.h"
#include <algorithm>
#include <set>

namespace streaming {
std::string gameId(const std::string& console, const std::string& path)
{
    Sha256 h;
    h.update(console.c_str(), console.size() + 1);
    h.update(path.data(), path.size());
    return h.hex();
}

// Moonlight only receives a compact label, opaque ID and optional PNG. Never export paths.
std::vector<Tile> selectTiles(std::vector<Tile> games, const std::string& policy)
{
    bool recent = policy == "recent";
    if (!recent && policy != "favourites") return {};
    std::stable_sort(games.begin(), games.end(), [recent](const Tile& a, const Tile& b) {
        if (recent && a.played != b.played) return a.played > b.played;
        return a.name != b.name ? a.name < b.name : a.id < b.id;
    });
    std::vector<Tile> result;
    std::set<std::string> seen;
    for (auto& game : games) {
        if (!(recent ? game.played > 0 : game.bookmark) || !seen.insert(game.id).second) continue;
        for (char& c : game.name)
            if ((unsigned char)c < 32 || c == '$') c = ' ';
        if (game.name.find_first_not_of(' ') == std::string::npos) continue;
        if (game.name.size() > 80) {
            size_t n = 80;
            while ((game.name[n] & 0xc0) == 0x80) --n;
            game.name.resize(n);
        }
        result.push_back(std::move(game));
        if (result.size() == 6) break;
    }
    return result;
}
}
