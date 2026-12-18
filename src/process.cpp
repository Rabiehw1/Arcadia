// SPDX-License-Identifier: GPL-2.0-or-later
#include "process.h"
#ifdef _WIN32
#include <windows.h>
#else
#include <cerrno>
#include <cstring>
#include <signal.h>
#include <spawn.h>
#include <sys/wait.h>
#include <unistd.h>
extern char **environ;
#endif

#ifdef _WIN32
// Quotes one argument the way CommandLineToArgvW reads it back.
static std::wstring quote(const std::wstring& arg)
{
	if (!arg.empty() && arg.find_first_of(L" \t\n\v\"") == std::wstring::npos)
		return arg;
	std::wstring out = L"\"";
	for (size_t i = 0;; i++)
	{
		size_t backslashes = 0;
		while (i < arg.size() && arg[i] == L'\\')
		{
			i++;
			backslashes++;
		}
		if (i == arg.size())
		{
			out.append(backslashes * 2, L'\\');
			break;
		}
		if (arg[i] == L'"')
			out.append(backslashes * 2 + 1, L'\\');
		else
			out.append(backslashes, L'\\');
		out += arg[i];
	}
	return out + L"\"";
}
#endif

Process::~Process()
{
#ifdef _WIN32
	if (handle_)
		CloseHandle((HANDLE)handle_);
#endif
}

bool Process::start(const fs::path& exe, const std::vector<std::string>& args, const fs::path& workDir,
		std::string& error)
{
#ifdef _WIN32
	std::wstring cmd = quote(exe.wstring());
	for (const auto& a : args)
		cmd += L" " + quote(paths::fromUtf8(a).wstring());
	STARTUPINFOW si{};
	si.cb = sizeof(si);
	PROCESS_INFORMATION pi{};
	if (!CreateProcessW(exe.c_str(), &cmd[0], nullptr, nullptr, FALSE, CREATE_NO_WINDOW, nullptr,
			workDir.c_str(), &si, &pi))
	{
		error = "starting " + paths::toUtf8(exe.filename()) + " failed (error " +
				std::to_string(GetLastError()) + ")";
		return false;
	}
	CloseHandle(pi.hThread);
	handle_ = pi.hProcess;
	return true;
#else
	std::vector<std::string> all{ exe.string() };
	all.insert(all.end(), args.begin(), args.end());
	std::vector<char *> argv;
	for (auto& a : all)
		argv.push_back(&a[0]);
	argv.push_back(nullptr);
	std::error_code ec;
	fs::path old = fs::current_path(ec);
	fs::current_path(workDir, ec);
	int rc = posix_spawn(&pid_, exe.c_str(), nullptr, nullptr, argv.data(), environ);
	fs::current_path(old, ec);
	if (rc != 0)
	{
		error = std::string("starting the emulator failed: ") + strerror(rc);
		pid_ = -1;
		return false;
	}
	return true;
#endif
}

unsigned long Process::id() const
{
#ifdef _WIN32
	return handle_ ? GetProcessId((HANDLE)handle_) : 0;
#else
	return pid_ > 0 ? static_cast<unsigned long>(pid_) : 0;
#endif
}

void Process::terminate()
{
#ifdef _WIN32
	if (handle_) {
		TerminateProcess((HANDLE)handle_, 1);
		WaitForSingleObject((HANDLE)handle_, 10000);
	}
#else
	if (pid_ >= 0) {
		::kill(pid_, SIGKILL);
		int status = 0;
		waitpid(pid_, &status, 0);
		pid_ = -1;
	}
#endif
	running();
}

bool Process::running()
{
#ifdef _WIN32
	if (!handle_)
		return false;
	if (WaitForSingleObject((HANDLE)handle_, 0) != WAIT_OBJECT_0)
		return true;
	DWORD code = 0;
	GetExitCodeProcess((HANDLE)handle_, &code);
	exitCode_ = (int)code;
	CloseHandle((HANDLE)handle_);
	handle_ = nullptr;
	return false;
#else
	if (pid_ < 0)
		return false;
	int status = 0;
	pid_t r = waitpid(pid_, &status, WNOHANG);
	if (r == 0)
		return true;
	exitCode_ = WIFEXITED(status) ? WEXITSTATUS(status) : 128 + WTERMSIG(status);
	pid_ = -1;
	return false;
#endif
}
