// SPDX-License-Identifier: GPL-2.0-or-later
// Where Arcadia keeps its files, and UTF-8 path helpers.
#pragma once
#include <filesystem>
#include <string>

namespace fs = std::filesystem;

namespace paths
{
// Folder holding arcadia.exe.
fs::path exeDir();
// Arcadia's own data: %LOCALAPPDATA%\Arcadia on Windows,
// $XDG_DATA_HOME/Arcadia (or ~/.local/share/Arcadia) elsewhere.
fs::path dataRoot();
// Per-console folders under dataRoot()/consoles/<id>.
fs::path consoleRoot(const std::string& id);

// UTF-8 strings to and from paths.
fs::path fromUtf8(const std::string& s);
std::string toUtf8(const fs::path& p);

bool readFile(const fs::path& p, std::string& out);
// Writes through a temporary file and renames it over the target.
bool writeFileAtomic(const fs::path& p, const std::string& data);

// Opens a folder in the system file browser.
void openFolder(const fs::path& p);
}
