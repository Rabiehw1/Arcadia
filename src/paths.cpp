// SPDX-License-Identifier: GPL-2.0-or-later
#include "paths.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <system_error>
#include <utility>
#include <vector>
#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#include <shlobj.h>
#else
#include <unistd.h>
#include <climits>
#endif

namespace paths
{

fs::path fromUtf8(const std::string& s)
{
#if defined(__cpp_char8_t)
	return fs::path(std::u8string(s.begin(), s.end()));
#else
	return fs::u8path(s);
#endif
}

std::string toUtf8(const fs::path& p)
{
	auto u = p.u8string();
	return std::string(u.begin(), u.end());
}

fs::path exeDir()
{
#ifdef _WIN32
	wchar_t buf[MAX_PATH * 4];
	DWORD n = GetModuleFileNameW(nullptr, buf, (DWORD)(sizeof(buf) / sizeof(buf[0])));
	return fs::path(std::wstring(buf, n)).parent_path();
#else
	char buf[PATH_MAX];
	ssize_t n = readlink("/proc/self/exe", buf, sizeof(buf) - 1);
	if (n <= 0)
		return fs::current_path();
	return fs::path(std::string(buf, n)).parent_path();
#endif
}

#ifdef _WIN32
// Where Arcadia 0.1.14 and earlier kept everything: %LOCALAPPDATA%\Arcadia.
static fs::path legacyRoot()
{
	fs::path root;
	PWSTR local = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)))
		root = fs::path(local) / L"Arcadia";
	CoTaskMemFree(local);
	return root;
}

// Arcadia in a folder it can't write to (Program Files, say) keeps using
// %LOCALAPPDATA%\Arcadia.
static bool canWrite(const fs::path& dir)
{
	std::error_code ec;
	fs::create_directories(dir, ec);
	fs::path probe = dir / (".arcadia-write-test." + std::to_string(GetCurrentProcessId()));
	{
		std::ofstream f(probe, std::ios::binary | std::ios::trunc);
		if (!f)
			return false;
		f << "ok";
		if (!f)
		{
			f.close();
			fs::remove(probe, ec);
			return false;
		}
	}
	fs::remove(probe, ec);
	return true;
}

static bool isEmptyDir(const fs::path& p)
{
	std::error_code ec;
	return fs::is_directory(p, ec) && fs::is_empty(p, ec) && !ec;
}

// Moves a folder or file into place unless something is already there.
// An empty folder in the way (made by an earlier run) is replaced.
static bool place(const fs::path& from, const fs::path& to)
{
	std::error_code ec;
	if (isEmptyDir(to))
		fs::remove(to, ec);
	if (fs::exists(to, ec))
		return false;
	fs::create_directories(to.parent_path(), ec);
	fs::rename(from, to, ec);
	return !ec;
}

// Moves the old %LOCALAPPDATA%\Arcadia into Arcadia's own folder: arcadia.json
// beside arcadia.exe and each console's installs, settings, logs and covers
// under consoles\<id>. Everything is copied to a staging folder first, which
// may be on another drive, and the old folder is only deleted once every
// part is in place. Returns false if the copy failed, in which case the old
// folder is left untouched and still used.
static bool migrate(const fs::path& from, const fs::path& to)
{
	std::error_code ec;
	if (from.empty() || !fs::is_directory(from, ec))
		return true;
	// Arcadia unpacked into %LOCALAPPDATA%\Arcadia itself: already in place.
	if (fs::equivalent(from, to, ec))
		return true;
	// Arcadia unpacked somewhere inside it: copying would include the copy.
	const fs::path a = fs::weakly_canonical(from, ec), b = fs::weakly_canonical(to, ec);
	if (ec)
		return false;
	auto rel = b.lexically_relative(a);
	if (!rel.empty() && *rel.begin() != "..")
		return false;
	const fs::path stage = to / ".arcadia-move";
	fs::remove_all(stage, ec);
	ec.clear();
	fs::copy(from, stage, fs::copy_options::recursive, ec);
	if (ec)
	{
		fs::remove_all(stage, ec);
		return false;
	}
	// Collect first: entries are renamed out of the folders being listed.
	std::vector<std::pair<fs::path, fs::path>> moves;
	for (const auto& e : fs::directory_iterator(stage, ec))
	{
		const fs::path name = e.path().filename();
		if (name == "consoles" && e.is_directory())
		{
			std::error_code cec;
			for (const auto& c : fs::directory_iterator(e.path(), cec))
				moves.emplace_back(c.path(), to / "consoles" / c.path().filename());
			if (cec)
				ec = cec;
		}
		else
			moves.emplace_back(e.path(), to / name);
	}
	bool complete = !ec;
	for (const auto& [src, dst] : moves)
		if (!place(src, dst))
			complete = false;
	fs::remove_all(stage, ec);
	if (complete)
		fs::remove_all(from, ec);
	else
		// Something was already in Arcadia's folder. Keep the old copy, renamed
		// so it isn't moved again on every start.
		fs::rename(from, from.parent_path() / L"Arcadia (not moved)", ec);
	return true;
}
#endif

fs::path dataRoot()
{
	static fs::path root;
	if (!root.empty())
		return root;
#if defined(_WIN32) && defined(ARCADIA_ISOLATED_PREVIEW)
	// A test launcher must never migrate a user’s installed library into a preview folder.
	root = exeDir();
#elif defined(_WIN32)
	// Arcadia keeps its data in its own folder, beside arcadia.exe.
	const fs::path own = exeDir();
	const fs::path legacy = legacyRoot();
	if (canWrite(own) && migrate(legacy, own))
		root = own;
	else if (!legacy.empty())
		root = legacy;
	else
		root = own;
#else
	const char *xdg = getenv("XDG_DATA_HOME");
	const char *home = getenv("HOME");
	if (xdg && *xdg)
		root = fs::path(xdg) / "Arcadia";
	else if (home && *home)
		root = fs::path(home) / ".local" / "share" / "Arcadia";
	else
		root = exeDir() / "ArcadiaData";
#endif
	std::error_code ec;
	fs::create_directories(root, ec);
	return root;
}

fs::path consoleRoot(const std::string& id)
{
	fs::path p = dataRoot() / "consoles" / fromUtf8(id);
	std::error_code ec;
	fs::create_directories(p, ec);
	return p;
}

bool readFile(const fs::path& p, std::string& out)
{
	std::ifstream f(p, std::ios::binary);
	if (!f)
		return false;
	out.assign(std::istreambuf_iterator<char>(f), std::istreambuf_iterator<char>());
	return true;
}

bool writeFileAtomic(const fs::path& p, const std::string& data)
{
	std::error_code ec;
	fs::create_directories(p.parent_path(), ec);
	fs::path tmp = p;
	static std::atomic<unsigned long> serial{0};
#ifdef _WIN32
	const auto pid = GetCurrentProcessId();
#else
	const auto pid = getpid();
#endif
	tmp += ".new." + std::to_string(pid) + "." + std::to_string(serial++);
	{
		std::ofstream f(tmp, std::ios::binary | std::ios::trunc);
		if (!f)
			return false;
		f.write(data.data(), (std::streamsize)data.size());
		f.close();
		if (!f) {
			fs::remove(tmp, ec);
			return false;
		}
	}
	fs::rename(tmp, p, ec);
	if (ec)
	{
		fs::remove(tmp, ec);
		return false;
	}
	return !ec;
}

void openFolder(const fs::path& p)
{
	std::error_code ec;
	fs::create_directories(p, ec);
#ifdef _WIN32
	ShellExecuteW(nullptr, L"open", p.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
	std::string cmd = "xdg-open '" + toUtf8(p) + "' >/dev/null 2>&1 &";
	if (system(cmd.c_str()) != 0) { }
#endif
}

}
