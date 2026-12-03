// SPDX-License-Identifier: GPL-2.0-or-later
#include "paths.h"
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <system_error>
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

fs::path dataRoot()
{
	static fs::path root;
	if (!root.empty())
		return root;
#ifdef _WIN32
	PWSTR local = nullptr;
	if (SUCCEEDED(SHGetKnownFolderPath(FOLDERID_LocalAppData, 0, nullptr, &local)))
	{
		root = fs::path(local) / L"Arcadia";
		CoTaskMemFree(local);
	}
	else
		root = exeDir() / L"ArcadiaData";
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
