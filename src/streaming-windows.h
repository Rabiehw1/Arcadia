// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "streaming.h"
#include "paths.h"
#include <nlohmann/json.hpp>
#include <utility>

namespace streaming {
using Json = nlohmann::json;
using Addresses = std::vector<std::pair<std::string,std::string>>;
Addresses adapters();
Json hostRequest(const Json& request);
bool serviceInstalled();
bool driverInstalled();
void install(bool driver);
std::string cover(const fs::path& input);
fs::path hostProfile();
}
