// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "console.h"
#include <cstddef>
class App;
void emulatorSettings(const Console& console, App* app = nullptr, size_t index = 0);
bool emulatorStartsFullscreen(const Console& console);
