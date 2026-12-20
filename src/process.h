// SPDX-License-Identifier: GPL-2.0-or-later
// Starting an emulator and watching it.
#pragma once
#include "paths.h"
#include <string>
#include <vector>

class Process
{
public:
	~Process();
	bool start(const fs::path& exe, const std::vector<std::string>& args, const fs::path& workDir,
			std::string& error, bool tvGame = false);
	// True while the process runs.
	bool running();
	// Ends the process (if running) and waits for it to exit.
	void terminate();
	unsigned long id() const;
	int exitCode() const { return exitCode_; }

private:
#ifdef _WIN32
	void *handle_ = nullptr;
#else
	int pid_ = -1;
#endif
	int exitCode_ = 0;
};
