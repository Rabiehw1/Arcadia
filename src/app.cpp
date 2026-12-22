// SPDX-License-Identifier: GPL-2.0-or-later
#include "app.h"
#include "http.h"
#include "streaming.h"
#include <memory>
#include <cstdio>
#include <array>
#include <nlohmann/json.hpp>
#ifdef _WIN32
#include <windows.h>
#include <shobjidl.h>
#endif

using nlohmann::json;

App::App() = default;

App::~App()
{
	covers_.stop();
	cancel_ = true;
	if (worker_.joinable())
		worker_.join();
	if (metadataWorker_.joinable()) metadataWorker_.join();
}

void App::init()
{
	library_.load();
	for (auto& c : loadConsoles(loadErrors_))
	{
		ConsoleView v;
		v.console = std::move(c);
		consoles_.push_back(std::move(v));
	}
	for (size_t i = 0; i < consoles_.size(); i++)
	{
		refreshInstall(i);
		rescan(i);
		consoles_[i].lastSession = readSession(i);
	}
	#ifdef _WIN32
	// Keep the broker-pinned preview and the matching emulator together.
	if (GetEnvironmentVariableW(L"ARCADIA_PRIVATE_TV",nullptr,0)) return;
#endif
	// One anonymous request covers every library, independent of artwork preferences.
	if (library_.metadataDue()) {
		metadataWorker_ = std::thread([this] {
			std::string body, error;
			auto catalog = std::make_shared<GameCatalog>();
			if (!http::get("https://raw.githubusercontent.com/Rabiehw1/Arcadia/master/assets/game-catalog.json",
			               body, error) || !catalog->parse(body))
				return;
			paths::writeFileAtomic(paths::dataRoot() / "metadata" / "games.json", body);
			post([this, catalog] {
				library_.setCatalog(std::move(*catalog));
				for (auto& system : consoles_)
					for (auto& game : system.games)
						library_.refreshInfo(system.console.id, game);
				++libraryRevision;
			});
		});
	}
	// Check every console for updates in one background job.
	runJob([this] {
#ifdef _WIN32
		if (std::string(ARCADIA_VERSION).find("-dev") == std::string::npos && updateLauncher())
			return;
#endif
		for (size_t i = 0; i < consoles_.size() && !cancel_; i++)
		{
			if (consoles_[i].console.localOnly)
				continue;
			post([this, i] { consoles_[i].checking = true; });
			Release r;
			std::string error;
			bool ok = latestRelease(consoles_[i].console, r, error);
			post([this, i, ok, r, error] {
				consoles_[i].checking = false;
				if (ok) {
					consoles_[i].latest = r;
					consoles_[i].checkError.clear();
				}
				else
					consoles_[i].checkError = error;
			});
		}
	});
}

void App::post(std::function<void()> fn)
{
	std::lock_guard<std::mutex> _(lock_);
	posted_.push_back(std::move(fn));
}

void App::setMessage(const std::string& m)
{
	std::lock_guard<std::mutex> _(lock_);
	message_ = m;
}

std::string App::message()
{
	std::lock_guard<std::mutex> _(lock_);
	return message_;
}

std::string App::jobStep()
{
	std::lock_guard<std::mutex> _(lock_);
	return jobStep_;
}

void App::runJob(std::function<void()> job)
{
	if (busy_)
		return;
	if (worker_.joinable())
		worker_.join();
	busy_ = true;
	cancel_ = false;
	jobFraction_ = 0.f;
	worker_ = std::thread([this, job] {
		job();
		busy_ = false;
	});
}

static SessionResult finishSession(SessionResult report, int exitCode)
{
	// The emulator may record a startup failure and still exit with code zero.
	if (report.state == "failed" || report.state == "crashed")
		return report;
	if (exitCode == 0 && report.state == "exited")
		return report;

	const bool incomplete = report.state == "running";
	report.known = true;
	if (exitCode == 0)
	{
		report.state = "exited";
		report.summary = incomplete ? "closed without a final session report" : "closed normally";
		return report;
	}

	std::string code = std::to_string(exitCode);
	bool crashed = false;
#ifdef _WIN32
	if (exitCode < 0)
	{
		char hex[11];
		std::snprintf(hex, sizeof(hex), "0x%08X", static_cast<unsigned int>(exitCode));
		code = hex;
		crashed = true;
	}
#endif
	report.state = crashed ? "crashed" : "failed";
	report.summary = crashed ? "crashed (Windows status " + code + ")" : "exited with code " + code;
	return report;
}

void App::poll()
{
	std::vector<std::function<void()>> todo;
	{
		std::lock_guard<std::mutex> _(lock_);
		todo.swap(posted_);
	}
	for (auto& fn : todo)
		fn();

	if (running_ >= 0)
	{
		const unsigned long pid = process_.id();
		if (process_.running())
			return;
		const auto index = static_cast<size_t>(running_);
		ConsoleView& v = consoles_[index];
		running_ = -1;
		settingsSession_ = false;
		v.lastSession = finishSession(readSession(index, pid),
		                             process_.exitCode());
		previousSessionRecord_.clear();
		setMessage(v.console.emulator + ": " + v.lastSession.summary);
	}
}

void App::checkLauncherUpdate()
{
    if (busy() || emulatorRunning()) return;
    launcherUpdateStatus = "Checking for Arcadia updates...";
    runJob([this] { updateLauncher(); });
}

bool App::updateLauncher()
{
    Console launcher;
    launcher.repo = "Rabiehw1/Arcadia";
    launcher.package = "windows-x86_64";
    launcher.exe = "arcadia.exe";
    launcher.emulator = "Arcadia";
    Release release;
    std::string error;
    std::array<unsigned,3> latest{}, current{};
    bool updated = false;
    std::string status;
    if (!latestRelease(launcher, release, error)) {
        status = "Update check failed: " + error;
    } else if (std::sscanf(release.tag.c_str(),"v%u.%u.%u",&latest[0],&latest[1],&latest[2]) != 3 ||
               std::sscanf(ARCADIA_VERSION,"%u.%u.%u",&current[0],&current[1],&current[2]) != 3) {
        status = "Unable to compare Arcadia versions.";
    } else if (latest <= current) {
        status = "Arcadia is up to date.";
    } else if (!cancel_) {
        updated = installLauncher(launcher,release,[this](const std::string& step,float fraction) {
            std::lock_guard<std::mutex> lock(lock_);
            jobStep_ = step;
            jobFraction_ = fraction;
        },cancel_,error);
        status = updated ? "Restarting Arcadia..." : "Update incomplete: " + error;
    }
    post([this,updated,status] {
        launcherUpdateStatus = status;
        restartStarted = updated;
        std::lock_guard<std::mutex> lock(lock_);
        jobStep_.clear();
    });
    return updated;
}

void App::refreshInstall(size_t index)
{
	consoles_[index].installed = loadState(consoles_[index].console);
}

void App::rescan(size_t index)
{
	++libraryRevision;
	consoles_[index].games = library_.scan(consoles_[index].console);
	refreshCovers(index, true);
}

void App::refreshCovers(size_t index, bool download)
{
	ConsoleView& v = consoles_[index];
	for (auto& g : v.games) {
		g.boxart = covers_.cover(v.console.id, paths::toUtf8(g.path));
		g.titleScreen = covers_.cover(v.console.id, paths::toUtf8(g.path), Covers::Kind::TitleScreen);
	}
	if (!download || !library_.downloadCovers() || v.console.thumbnails.empty())
		return;
	std::vector<covers::Request> requests;
	for (const auto& g : v.games) {
		covers::Request r;
		r.path = paths::toUtf8(g.path);
		r.fileName = paths::toUtf8(g.path.filename());
		if (g.info.known)
			r.names.push_back(g.info.title);
		if (!g.discTitle.empty())
			r.names.push_back(g.discTitle);
		std::string stem = paths::toUtf8(g.path.stem());
		if (stem.size() > 5 && stem.compare(stem.size() - 5, 5, ".xiso") == 0)
			stem.resize(stem.size() - 5);
		r.names.push_back(stem);
		requests.push_back(std::move(r));
	}
	// Covers arrive one by one; show each as it lands.
	const std::string id = v.console.id;
	covers_.fetch(v.console, std::move(requests), [this, id] {
		post([this, id] {
			for (size_t i = 0; i < consoles_.size(); i++)
				if (consoles_[i].console.id == id)
					refreshCovers(i, false);
			++libraryRevision;
		});
	});
}

void App::addFolder(size_t index, const std::string& folder)
{
	if (folder.empty())
		return;
	library_.addFolder(consoles_[index].console.id, folder);
	rescan(index);
}

void App::checkForUpdates(size_t index)
{
	if (consoles_[index].console.localOnly)
		return;
	runJob([this, index] {
		post([this, index] { consoles_[index].checking = true; });
		Release r;
		std::string error;
		bool ok = latestRelease(consoles_[index].console, r, error);
		post([this, index, ok, r, error] {
			ConsoleView& v = consoles_[index];
			v.checking = false;
			if (ok) {
				v.latest = r;
				v.checkError.clear();
				bool current = v.installed.current && sameBuild(*v.installed.current, r);
				setMessage(v.console.emulator + (current ? " is up to date (" : ": version available, ") + r.version
						+ (current ? ")" : ""));
			}
			else {
				v.checkError = error;
				setMessage(v.console.emulator + ": couldn't check for updates: " + error);
			}
		});
	});
}

void App::install(size_t index)
{
	if (consoles_[index].console.localOnly || !consoles_[index].latest)
		return;
	Console c = consoles_[index].console;
	Release r = *consoles_[index].latest;
	runJob([this, index, c, r] {
		std::string error;
		bool ok = installRelease(c, r, [this](const std::string& step, float f) {
			{
				std::lock_guard<std::mutex> _(lock_);
				jobStep_ = step;
			}
			jobFraction_ = f;
		}, cancel_, error);
		post([this, index, ok, error, c, r] {
			refreshInstall(index);
			std::string message = ok ? "Installed " + c.emulator + " " + r.version
					: "Installing " + c.emulator + " failed: " + error;
			const auto& previous = consoles_[index].installed.previous;
			if (ok && c.id == "ps3" && previous && hasKrakenProfile(installDir(c, *previous)))
				message += ". Previous Kraken data was kept in " + paths::toUtf8(installDir(c, *previous)) +
						". Check this folder if saves are missing.";
			setMessage(message);
		});
		std::lock_guard<std::mutex> _(lock_);
		jobStep_.clear();
	});
}

void App::rollBack(size_t index)
{
	std::string error;
	ConsoleView& v = consoles_[index];
	if (::rollBack(v.console, error))
	{
		refreshInstall(index);
		setMessage(v.console.emulator + " is back on " + v.installed.current->tag);
	}
	else
		setMessage(v.console.emulator + ": " + error);
}

void App::openLogs(size_t index)
{
	paths::openFolder(paths::consoleRoot(consoles_[index].console.id) / "logs");
}

std::string App::runningName() const
{
	if (running_ < 0)
		return std::string();
	return consoles_[(size_t)running_].console.emulator;
}

void App::play(size_t index, const Game *game, bool settings)
{
	if (!game && consoles_[index].console.requiresGame)
		return;
	if (running_ >= 0 || busy_ || pending_)
		return;
	ConsoleView& v = consoles_[index];
	if (!v.installed.current)
	{
		setMessage(v.console.emulator + " isn't installed yet");
		return;
	}
	if (needsMissingAvx2(v.console, *v.installed.current))
	{
		setMessage(v.console.emulator + " " + v.installed.current->tag +
				" is the AVX2 build, which this processor can't run. Install the standard build from Settings.");
		return;
	}
#ifdef _WIN32
	if (GetEnvironmentVariableW(L"ARCADIA_PRIVATE_TV",nullptr,0) &&
	    (!game || settings || !streaming::tvActive() ||
	     !fs::is_regular_file(installDir(v.console,*v.installed.current)/"data"/"private-tv-v1"))) {
		setMessage("Independent TV requires a matching private TV emulator build.");
		return;
	}
	if (game && !settings) {
		// Disc information may pass a temporary Game, so own the selection.
		// Capability belongs to the selected install, so rollback to a legacy
		// build also restores launcher playback without passing unknown flags.
		std::error_code ec;
		const auto marker = installDir(v.console, *v.installed.current) / "data" / "arcadia-startup-v1";
		const Opening opening = fs::is_regular_file(marker, ec) ? Opening::Emulator : Opening::Launcher;
		pending_ = PendingGame{index, *game, opening};
		return;
	}
#endif
	startEmulator(index, game, settings);
}

void App::finishIntro(uintptr_t cover)
{
	if (!pending_) return;
	auto launch = std::move(*pending_);
	pending_.reset();
	startEmulator(launch.index, &launch.game, false, launch.opening == Opening::Emulator ? std::optional<uintptr_t>(cover) : std::nullopt);
}

void App::startEmulator(size_t index, const Game *game, bool settings, std::optional<uintptr_t> cover)
{
	ConsoleView& v = consoles_[index];
	fs::path dir = installDir(v.console, *v.installed.current);
	fs::path exe = dir / paths::fromUtf8(v.console.exe);
	fs::path root = paths::consoleRoot(v.console.id);
	fs::path data = root / "data";
	fs::path logs = root / "logs";
	std::error_code ec;
	fs::create_directories(data, ec);
	fs::create_directories(logs, ec);
	for (const auto& [name, body] : v.console.initialFiles)
	{
		fs::path f = data / paths::fromUtf8(name);
		if (!fs::exists(f, ec))
			paths::writeFileAtomic(f, body);
	}
	std::map<std::string, std::string> vars{
		{ "data", paths::toUtf8(data) },
		{ "logs", paths::toUtf8(logs) },
		{ "install", paths::toUtf8(dir) },
		{ "game", game ? paths::toUtf8(game->path) : std::string() },
	};
	std::vector<std::string> args;
	for (const auto& a : v.console.args)
		args.push_back(expandArg(a, vars));
	bool tvGame = false;
#ifdef _WIN32
	tvGame = game && !settings && streaming::tvActive();
	if (tvGame)
		args.insert(args.end(), v.console.tvFullscreenArgs.begin(), v.console.tvFullscreenArgs.end());
#endif
	if (cover) {
		args.push_back("--arcadia-startup-v1");
		args.push_back(paths::toUtf8(paths::exeDir() / "assets" / "branding" / "power-on.mp4"));
		args.push_back(std::to_string(*cover));
	}
	if (game)
		for (const auto& a : v.console.gameArgs)
			args.push_back(expandArg(a, vars));
	previousSessionRecord_.clear();
	paths::readFile(logs / "last-session.json", previousSessionRecord_);
	std::string error;
	if (!process_.start(exe, args, dir, error, tvGame))
	{
		setMessage(error);
		return;
	}
#ifdef _WIN32
	if (tvGame) streaming::gameStarted(v.console.id, paths::toUtf8(game->path));
#endif
	running_ = (int)index;
	settingsSession_ = settings;
	if (game) {
		library_.setLastGame(v.console.id, paths::toUtf8(game->path));
		++libraryRevision;
	}
	setMessage(v.console.emulator + " is running" + (game ? ": " + game->title : std::string()));
}

SessionResult App::readSession(size_t index, unsigned long expectedPid)
{
	SessionResult s;
	fs::path f = paths::consoleRoot(consoles_[index].console.id) / "logs" / "last-session.json";
	std::string text;
	if (!paths::readFile(f, text))
		return s;
	if (expectedPid && text == previousSessionRecord_)
		return s;
	try {
		json j = json::parse(text);
		if (expectedPid &&
			(!j.contains("pid") || !j["pid"].is_number_integer() ||
			 j["pid"].get<int64_t>() != static_cast<int64_t>(expectedPid)))
			return s;
		s.known = true;
		s.state = j.value("state", std::string());
		s.detail = j.value("detail", std::string());
		s.version = j.value("version", std::string());
		s.started = j.value("started", std::string());
		s.ended = j.is_object() && j.contains("ended") && j["ended"].is_string() ? j["ended"].get<std::string>() : "";
	} catch (...) {
		return SessionResult();
	}
	if (s.state == "running")
		s.summary = "the last run ended without recording why (it may have crashed)";
	else if (s.state == "exited")
		s.summary = "the last run ended normally";
	else if (s.state == "crashed")
		s.summary = "the last run crashed" + (s.detail.empty() ? std::string() : ": " + s.detail);
	else if (s.state == "failed")
		s.summary = "the last run failed" + (s.detail.empty() ? std::string() : ": " + s.detail);
	else
		s.summary = "last run: " + s.state;
	return s;
}

void App::importBuild(size_t index)
{
	auto& v = consoles_.at(index);
	if (busy() || emulatorRunning() || !v.console.localOnly)
		return;
	auto folder = pickFolder(L"Choose a trusted folder containing the emulator and its runtime files");
	if (folder.empty())
		return;
	std::string error;
	if (installLocal(v.console, paths::fromUtf8(folder), error)) {
		refreshInstall(index);
		setMessage("Installed " + v.console.emulator + " " + v.installed.current->tag);
	} else
		setMessage(v.console.emulator + " installation failed. " + error);
}

std::string App::pickFolder(const wchar_t *title)
{
#ifdef _WIN32
	std::string result;
	HRESULT init = CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);
	IFileOpenDialog *dialog = nullptr;
	if (SUCCEEDED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER,
			IID_PPV_ARGS(&dialog))))
	{
		DWORD opts = 0;
		dialog->GetOptions(&opts);
		dialog->SetOptions(opts | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM);
		dialog->SetTitle(title);
		if (SUCCEEDED(dialog->Show(nullptr)))
		{
			IShellItem *item = nullptr;
			if (SUCCEEDED(dialog->GetResult(&item)))
			{
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)))
				{
					result = paths::toUtf8(fs::path(path));
					CoTaskMemFree(path);
				}
				item->Release();
			}
		}
		dialog->Release();
	}
	if (SUCCEEDED(init))
		CoUninitialize();
	return result;
#else
	FILE *p = popen("zenity --file-selection --directory 2>/dev/null", "r");
	if (!p)
		return std::string();
	char buf[4096];
	std::string out;
	while (fgets(buf, sizeof(buf), p))
		out += buf;
	pclose(p);
	while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
		out.pop_back();
	return out;
#endif
}
