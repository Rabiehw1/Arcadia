// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher-update.h"
#include "paths.h"
#include <nlohmann/json.hpp>
#ifdef _WIN32
#include <windows.h>
#include <cstring>
#endif

using nlohmann::json;

namespace launcher_update
{
namespace {

struct Step
{
	fs::path file;
	bool moved = false;      // an old copy must be saved in stage/previous
	bool installed = false;  // replacement planned, possibly complete
};

struct Journal
{
	std::string state;  // installing, launched, confirmed
	fs::path stage;
	std::vector<Step> steps;
};

bool save(const fs::path& root, const Journal& j)
{
	json out{ { "state", j.state }, { "stage", paths::toUtf8(j.stage) }, { "steps", json::array() } };
	for (const auto& s : j.steps)
		out["steps"].push_back({ { "file", paths::toUtf8(s.file) }, { "moved", s.moved },
				{ "installed", s.installed } });
	return paths::writeFileAtomic(journalPath(root), out.dump(1) + "\n");
}

bool load(const fs::path& root, Journal& j)
{
	std::string text;
	if (!paths::readFile(journalPath(root), text))
		return false;
	try {
		const json in = json::parse(text);
		j.state = in.at("state").get<std::string>();
		j.stage = paths::fromUtf8(in.at("stage").get<std::string>());
		if (j.stage.parent_path() != root ||
				paths::toUtf8(j.stage.filename()).rfind(".arcadia-update-", 0) != 0)
			return false;
		for (const auto& s : in.at("steps")) {
			Step step;
			step.file = paths::fromUtf8(s.at("file").get<std::string>());
			step.moved = s.at("moved").get<bool>();
			step.installed = s.at("installed").get<bool>();
			// Only plain relative paths inside the installation.
			if (step.file.empty() || step.file.has_root_path() ||
					step.file != step.file.lexically_normal() || *step.file.begin() == ".." ||
					step.file == ".")
				return false;
			j.steps.push_back(step);
		}
		return !j.stage.empty();
	} catch (...) {
		return false;
	}
}

// Keep one link to each running image and replace the public name in
// one operation. Never fall back to renaming arcadia.exe out of the way.
void replaceImage(const fs::path& source, const fs::path& target, std::error_code& ec)
{
#ifdef _WIN32
	// Extended rename permits open handles to continue using the old file.
	// Require a modern Windows SDK and filesystem with POSIX rename support.
	const auto destination = fs::absolute(target, ec);
	if (ec)
		return;
	const auto bytes = destination.native().size() * sizeof(wchar_t);
	std::vector<unsigned char> buffer(sizeof(FILE_RENAME_INFO) + bytes);
	auto *info = reinterpret_cast<FILE_RENAME_INFO *>(buffer.data());
	info->Flags = FILE_RENAME_FLAG_REPLACE_IF_EXISTS | FILE_RENAME_FLAG_POSIX_SEMANTICS;
	info->FileNameLength = static_cast<DWORD>(bytes);
	std::memcpy(info->FileName, destination.c_str(), bytes);
	HANDLE file = CreateFileW(source.c_str(), DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE |
			FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
	if (file == INVALID_HANDLE_VALUE) {
		ec.assign(GetLastError(), std::system_category());
		return;
	}
	if (!SetFileInformationByHandle(file, FileRenameInfoEx, info, static_cast<DWORD>(buffer.size())))
		ec.assign(GetLastError(), std::system_category());
	CloseHandle(file);
#else
	fs::rename(source, target, ec);
#endif
}

bool undo(const fs::path& root, Journal& j, std::string& error, bool *relaunch = nullptr)
{
	bool ok = true;
	for (auto i = j.steps.rbegin(); i != j.steps.rend(); ++i) {
		std::error_code ec;
		const fs::path target = root / i->file;
		const fs::path backup = j.stage / "previous" / i->file;
		// Intent is durable before either rename. If the old copy has
		// not moved yet, or was already restored, leave it untouched.
		if (i->moved && !fs::exists(backup, ec)) {
			if (!ec && fs::is_regular_file(target, ec))
				continue;
			error = "can't locate the old " + paths::toUtf8(i->file);
			ok = false;
			continue;
		}
		if (i->moved && i->file == "arcadia.exe") {
			const bool present = fs::exists(target, ec);
			if (present && fs::equivalent(target, backup, ec))
				continue;  // interrupted between creating the link and replacing
			if (!ec && present) {
				const auto failed = j.stage / "failed" / i->file;
				fs::create_directories(failed.parent_path(), ec);
				if (!ec) {
					const bool linked = fs::exists(failed, ec);
					if (!ec && !linked)
						fs::create_hard_link(target, failed, ec);
				}
			}
			if (!ec)
				replaceImage(backup, target, ec);
			if (ec) {
				error = "can't restore arcadia.exe: " + ec.message();
				return false;
			}
			if (relaunch)
				*relaunch = true;
			continue;
		}
		if (i->installed) {
			const fs::path failed = j.stage / "failed" / i->file;
			if (fs::exists(target, ec)) {
				fs::create_directories(failed.parent_path(), ec);
				if (!ec)
					fs::rename(target, failed, ec);
			}
			if (ec) {
				ok = false;
				error = "can't set aside the new " + paths::toUtf8(i->file) + ": " + ec.message();
				continue;
			}
		}
		if (i->moved) {
			fs::rename(backup, target, ec);
			if (ec) {
				ok = false;
				error = "can't restore " + paths::toUtf8(i->file) + ": " + ec.message();
				continue;
			}
		}
	}
	return ok;
}

}  // namespace

fs::path journalPath(const fs::path& root)
{
	return root / ".arcadia-update.json";
}

bool apply(const fs::path& root, const fs::path& stage, const std::vector<fs::path>& files,
		std::string& error)
{
	error.clear();
	std::error_code ec;
	if (fs::exists(journalPath(root), ec) || ec) {
		error = "an earlier update needs recovery before another can start";
		return false;
	}
	Journal j{ "installing", stage, {} };
	// Record the complete plan before changing any installed file.
	// A missing backup distinguishes untouched or restored originals.
	for (const auto& file : files) {
		const fs::path target = root / file;
		const bool present = fs::exists(target, ec);
		if (ec || (present && !fs::is_regular_file(target, ec)) ||
				!fs::is_regular_file(stage / "payload" / file, ec)) {
			error = "can't replace package file " + paths::toUtf8(file);
			return false;
		}
		if (file == "arcadia.exe" && !present) {
			error = "the current arcadia.exe is missing";
			return false;
		}
		j.steps.push_back({ file, present, true });
	}
	if (!save(root, j)) {
		error = "can't write the update journal";
		return false;
	}
	for (const auto& s : j.steps) {
		const fs::path target = root / s.file, backup = stage / "previous" / s.file;
		fs::create_directories(target.parent_path(), ec);
		if (!ec && s.moved) {
			fs::create_directories(backup.parent_path(), ec);
			if (!ec && s.file == "arcadia.exe")
				fs::create_hard_link(target, backup, ec);
			else if (!ec)
				fs::rename(target, backup, ec);
		}
		if (!ec && s.file == "arcadia.exe")
			replaceImage(stage / "payload" / s.file, target, ec);
		else if (!ec)
			fs::rename(stage / "payload" / s.file, target, ec);
		if (ec) {
			error = "can't install " + paths::toUtf8(s.file) + ": " + ec.message();
			break;
		}
	}
	if (error.empty())
		return true;
	std::string undoError;
	if (undo(root, j, undoError))
		finish(root);
	else
		error += "; " + undoError;
	return false;
}

bool markLaunched(const fs::path& root)
{
	Journal j;
	if (!load(root, j))
		return false;
	j.state = "launched";
	return save(root, j);
}

bool confirm(const fs::path& root)
{
	Journal j;
	if (!load(root, j) || j.state != "launched")
		return false;
	j.state = "confirmed";
	return save(root, j);
}

bool confirmed(const fs::path& root)
{
	Journal j;
	return load(root, j) && j.state == "confirmed";
}

bool rollback(const fs::path& root, std::string& error)
{
	Journal j;
	if (!load(root, j)) {
		error = "the update journal is missing or damaged";
		return false;
	}
	if (!undo(root, j, error))
		return false;
	finish(root);
	return true;
}

void finish(const fs::path& root)
{
	Journal j;
	std::error_code ec;
	if (!load(root, j))
		return;
	fs::remove_all(j.stage, ec);
	fs::remove(journalPath(root), ec);
}

Recovery recover(const fs::path& root, bool& relaunch, std::string& error)
{
	relaunch = false;
	std::error_code ec;
	if (!fs::exists(journalPath(root), ec)) {
		if (ec) {
			error = "can't check the update journal: " + ec.message();
			return Recovery::Failed;
		}
		return Recovery::None;
	}
	Journal j;
	if (!load(root, j)) {
		error = "the update journal is damaged";
		return Recovery::Failed;
	}
	if (j.state == "confirmed") {
		finish(root);
		return Recovery::Finished;
	}
	if (!undo(root, j, error, &relaunch)) {
		relaunch = false;
		return Recovery::Failed;
	}
	finish(root);
	return Recovery::RolledBack;
}

void removeStaleStages(const fs::path& root)
{
	std::error_code ec;
	if (fs::exists(journalPath(root), ec) || ec)
		return;
	for (const auto& e : fs::directory_iterator(root, ec))
		if (e.is_directory(ec) && e.path().filename().string().rfind(".arcadia-update-", 0) == 0)
			fs::remove_all(e.path(), ec);
}
}
