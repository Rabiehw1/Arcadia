// SPDX-License-Identifier: GPL-2.0-or-later
// Arcadia's state: the consoles, their installs, the library, background
// jobs (checking for updates, installing) and the running emulator.
#pragma once
#include "console.h"
#include "install.h"
#include "library.h"
#include "covers.h"
#include "process.h"
#include <atomic>
#include <cstdint>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <vector>

// What an emulator's logs/last-session.json said about its last run.
struct SessionResult
{
	bool known = false;
	std::string state;     // running, exited, failed, crashed
	std::string detail;
	std::string version;
	std::string started;
	std::string ended;
	std::string summary;   // one line for the UI
};

struct ConsoleView
{
	Console console;
	InstallState installed;
	std::optional<Release> latest;
	std::string checkError;
	bool checking = false;
	std::vector<Game> games;
	SessionResult lastSession;
};

class App
{
public:
	App();
	~App();
	void init();

	// Call once per frame on the UI thread.
	void poll();

	std::vector<ConsoleView>& consoles() { return consoles_; }
	const std::vector<std::string>& loadErrors() const { return loadErrors_; }
	Library& library() { return library_; }
	unsigned libraryRevision = 0;

	void checkForUpdates(size_t index);
	void checkLauncherUpdate();
	std::string launcherUpdateStatus;
	bool restartStarted = false;
	void install(size_t index);
	void rollBack(size_t index);
	void rescan(size_t index);
	// Fills each game's box art from the cover cache and queues missing downloads.
	void refreshCovers(size_t index, bool download);
	void play(size_t index, const Game *game, bool settings = false);
	bool introPending() const { return pending_.has_value(); }
	const Console& introConsole() const { return consoles_.at(pending_.value().index).console; }
	enum class Opening { Launcher, Emulator };
	Opening opening() const { return pending_.value().opening; }
	void finishIntro(uintptr_t cover);
	void cancelIntro() { pending_.reset(); }
	bool editingEmulator() const { return settingsSession_; }
	unsigned long emulatorPid() const { return process_.id(); }
	void openLogs(size_t index);
	void addFolder(size_t index, const std::string& folder);

	// Background job (one at a time).
	bool busy() const { return busy_; }
	void cancelJob() { cancel_ = true; }
	std::string jobStep();
	float jobFraction() const { return jobFraction_; }

	// Status line under the window.
	std::string message();

	bool emulatorRunning() const { return running_ >= 0; }
	std::string runningName() const;

	// Native folder chooser; empty if cancelled or unavailable.
	static std::string pickFolder(const wchar_t *title = L"Choose a game folder");
	void importBuild(size_t index);

private:
	struct PendingGame { size_t index; Game game; Opening opening; };
	std::optional<PendingGame> pending_;
	void startEmulator(size_t index, const Game *game, bool settings, std::optional<uintptr_t> cover = {});
	bool updateLauncher();
	void runJob(std::function<void()> job);
	void post(std::function<void()> fn);
	void setMessage(const std::string& m);
	void refreshInstall(size_t index);
	SessionResult readSession(size_t index, unsigned long expectedPid = 0);

	std::vector<ConsoleView> consoles_;
	std::vector<std::string> loadErrors_;
	Library library_;
	Covers covers_;

	std::thread worker_;
	std::thread metadataWorker_;
	std::atomic<bool> busy_{ false };
	std::atomic<bool> cancel_{ false };
	std::atomic<float> jobFraction_{ 0.f };
	std::mutex lock_;
	std::string jobStep_;
	std::string message_;
	std::vector<std::function<void()>> posted_;

	Process process_;
	std::string previousSessionRecord_;
	int running_ = -1;
	bool settingsSession_ = false;
};
