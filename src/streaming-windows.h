// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "streaming.h"
#include "paths.h"
#include <nlohmann/json.hpp>
#include <string_view>
#include <utility>

namespace streaming {
using Json = nlohmann::json;
using Addresses = std::vector<std::pair<std::string,std::string>>;
Addresses adapters();
Json hostRequest(const Json& request);
bool serviceInstalled();
bool driverInstalled();
bool serviceUpdateAvailable(std::string_view releaseVersion);
bool install(bool driver);
std::string cover(const fs::path& input);
fs::path hostProfile();
}
