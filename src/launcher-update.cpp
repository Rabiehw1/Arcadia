// SPDX-License-Identifier: GPL-2.0-or-later
#include "launcher-update.h"
#include "paths.h"
#include <nlohmann/json.hpp>

using nlohmann::json;

namespace launcher_update
{
namespace {

struct Step
{
	fs::path file;
	bool moved = false;      // the old copy is in stage/previous
	bool installed = false;  // the new copy is in root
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
		for (const auto& s : in.at("steps")) {
			Step step;
			step.file = paths::fromUtf8(s.at("file").get<std::string>());
			step.moved = s.at("moved").get<bool>();
			step.installed = s.at("installed").get<bool>();
			// Only plain relative paths inside the installation.
			if (step.file.empty() || step.file.is_absolute() ||
					step.file.lexically_normal().string().rfind("..", 0) == 0)
				return false;
			j.steps.push_back(step);
		}
		return !j.stage.empty();
	} catch (...) {
		return false;
	}
}

bool undo(const fs::path& root, Journal& j, std::string& error)
{
	bool ok = true;
	for (auto i = j.steps.rbegin(); i != j.steps.rend(); ++i) {
		std::error_code ec;
		const fs::path target = root / i->file;
		if (i->installed) {
			// A running program can be renamed but not deleted.
			const fs::path failed = j.stage / "failed" / i->file;
			fs::create_directories(failed.parent_path(), ec);
			fs::remove(failed, ec);
			fs::rename(target, failed, ec);
			if (ec) {
				fs::remove(target, ec);
			}
			if (ec && fs::exists(target)) {
				ok = false;
				error = "can't remove the new " + paths::toUtf8(i->file) + ": " + ec.message();
				continue;
			}
			i->installed = false;
		}
		if (i->moved) {
			fs::rename(j.stage / "previous" / i->file, target, ec);
			if (ec) {
				ok = false;
				error = "can't restore " + paths::toUtf8(i->file) + ": " + ec.message();
				continue;
			}
			i->moved = false;
		}
		save(root, j);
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
	Journal j{ "installing", stage, {} };
	for (const auto& f : files)
		j.steps.push_back({ f });
	if (!save(root, j)) {
		error = "can't write the update journal";
		return false;
	}
	for (auto& s : j.steps) {
		std::error_code ec;
		const fs::path target = root / s.file, backup = stage / "previous" / s.file;
		fs::create_directories(target.parent_path(), ec);
		fs::create_directories(backup.parent_path(), ec);
		if (fs::exists(target, ec)) {
			if (!fs::is_regular_file(target, ec)) {
				error = "a package file conflicts with a folder: " + paths::toUtf8(s.file);
				break;
			}
			fs::rename(target, backup, ec);
			if (ec) {
				error = "can't move " + paths::toUtf8(s.file) + " aside: " + ec.message();
				break;
			}
			s.moved = true;
			save(root, j);
		}
		fs::rename(stage / "payload" / s.file, target, ec);
		if (ec) {
			error = "can't install " + paths::toUtf8(s.file) + ": " + ec.message();
			break;
		}
		s.installed = true;
		if (!save(root, j)) {
			error = "can't write the update journal";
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
	if (!load(root, j) || j.state == "confirmed")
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
	if (load(root, j))
		fs::remove_all(j.stage, ec);
	fs::remove(journalPath(root), ec);
}

Recovery recover(const fs::path& root, bool& relaunch, std::string& error)
{
	relaunch = false;
	std::error_code ec;
	if (!fs::exists(journalPath(root), ec))
		return Recovery::None;
	Journal j;
	if (!load(root, j)) {
		error = "the update journal is damaged";
		return Recovery::Failed;
	}
	if (j.state == "confirmed") {
		finish(root);
		return Recovery::Finished;
	}
	for (const auto& s : j.steps)
		if (s.installed && s.file == "arcadia.exe")
			relaunch = true;
	if (!undo(root, j, error)) {
		relaunch = false;
		return Recovery::Failed;
	}
	finish(root);
	return Recovery::RolledBack;
}

void removeStaleStages(const fs::path& root)
{
	std::error_code ec;
	if (fs::exists(journalPath(root), ec))
		return;
	for (const auto& e : fs::directory_iterator(root, ec))
		if (e.is_directory(ec) && e.path().filename().string().rfind(".arcadia-update-", 0) == 0)
			fs::remove_all(e.path(), ec);
}
}
