// SPDX-License-Identifier: GPL-2.0-or-later
#include "install.h"
#include "http.h"
#include "process.h"
#ifdef _WIN32
#include <windows.h>
#endif
#include "sha256.h"
#include "cpu.h"
#include <miniz.h>
#include <nlohmann/json.hpp>
#include <random>
#include <regex>

using nlohmann::json;

static fs::path statePath(const Console& c)
{
	return paths::consoleRoot(c.id) / "state.json";
}

static std::optional<Installed> readInstalled(const json& j, const char *key)
{
	if (!j.contains(key) || j.at(key).is_null())
		return std::nullopt;
	Installed i;
	i.tag = j.at(key).value("tag", std::string());
	i.id = j.at(key).value("id", std::string());
	i.package = j.at(key).value("package", std::string());
	static const std::regex idPattern("^[0-9a-f]{32}$");
	if (i.tag.empty() || !std::regex_match(i.id, idPattern))
		return std::nullopt;
	return i;
}

InstallState loadState(const Console& c)
{
	InstallState s;
	std::string text;
	if (!paths::readFile(statePath(c), text))
		return s;
	try {
		json j = json::parse(text);
		s.current = readInstalled(j, "current");
		s.previous = readInstalled(j, "previous");
	} catch (...) {
	}
	return s;
}

static json toJson(const std::optional<Installed>& i)
{
	if (!i)
		return nullptr;
	json j{ { "tag", i->tag }, { "id", i->id } };
	if (!i->package.empty())
		j["package"] = i->package;
	return j;
}

static bool saveState(const Console& c, const InstallState& s)
{
	json j{ { "current", toJson(s.current) }, { "previous", toJson(s.previous) } };
	return paths::writeFileAtomic(statePath(c), j.dump(2) + "\n");
}

bool sameBuild(const Installed& i, const Release& r)
{
	return i.tag == r.tag && (i.package.empty() || i.package == r.package);
}

bool needsMissingAvx2(const Console& c, const Installed& i)
{
	return !c.packageAvx2.empty() && i.package == c.packageAvx2 && !cpu::hasAvx2();
}

fs::path installDir(const Console& c, const Installed& i)
{
	return paths::consoleRoot(c.id) / ("install-" + i.id);
}

bool latestRelease(const Console& c, Release& out, std::string& error)
{
	std::string body;
	if (!http::get("https://api.github.com/repos/" + c.repo + "/releases/latest", body, error))
		return false;
	try {
		json rel = json::parse(body);
		out.tag = rel.at("tag_name").get<std::string>();
		static const std::regex tagPattern("^v[0-9]+\\.[0-9]+\\.[0-9]+$");
		if (!std::regex_match(out.tag, tagPattern))
		{
			error = "unexpected release tag " + out.tag;
			return false;
		}
		std::string base = "https://github.com/" + c.repo + "/releases/download/" + out.tag + "/";
		if (!http::get(base + "manifest.json", body, error))
			return false;
		json m = json::parse(body);
		if (m.value("schema", 0) != 1 || m.value("tag", std::string()) != out.tag)
		{
			error = "the release manifest doesn't match the release";
			return false;
		}
		out.version = m.value("version", out.tag);
		// The AVX2 build when the console has one, the release carries it and
		// this processor can run it; otherwise the standard build.
		const json& assets = m.at("assets");
		out.package = c.package;
		if (!c.packageAvx2.empty() && assets.contains(c.packageAvx2) && cpu::hasAvx2())
			out.package = c.packageAvx2;
		const json& a = assets.at(out.package);
		out.assetName = a.at("name").get<std::string>();
		out.assetUrl = a.at("url").get<std::string>();
		out.assetSize = a.at("size").get<uint64_t>();
		out.assetSha256 = a.at("sha256").get<std::string>();
		static const std::regex namePattern("^[A-Za-z0-9_.-]+\\.zip$");
		static const std::regex shaPattern("^[0-9a-f]{64}$");
		if (!std::regex_match(out.assetName, namePattern) || out.assetUrl != base + out.assetName
				|| !std::regex_match(out.assetSha256, shaPattern) || out.assetSize == 0)
		{
			error = "the release manifest has an invalid " + out.package + " entry";
			return false;
		}
		return true;
	} catch (const std::exception& e) {
		error = std::string("reading the release: ") + e.what();
		return false;
	}
}

static std::string newId()
{
	std::random_device rd;
	std::string id;
	static const char digits[] = "0123456789abcdef";
	for (int i = 0; i < 32; i++)
		id += digits[rd() & 15];
	return id;
}

// Unpacks a zip, refusing entries that would land outside the folder.
static bool unzip(const fs::path& zip, const fs::path& dir, std::string& error)
{
	mz_zip_archive ar{};
	if (!mz_zip_reader_init_file(&ar, paths::toUtf8(zip).c_str(), 0))
	{
		error = "the download isn't a valid zip";
		return false;
	}
	bool ok = true;
	mz_uint n = mz_zip_reader_get_num_files(&ar);
	for (mz_uint i = 0; i < n && ok; i++)
	{
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(&ar, i, &st))
		{
			ok = false;
			break;
		}
		std::string name = st.m_filename;
		for (auto& ch : name)
			if (ch == '\\')
				ch = '/';
		if (name.empty() || name[0] == '/' || name.find(':') != std::string::npos
				|| ("/" + name + "/").find("/../") != std::string::npos)
		{
			error = "the zip contains an unsafe path: " + name;
			ok = false;
			break;
		}
		fs::path target = dir / paths::fromUtf8(name);
		std::error_code ec;
		if (mz_zip_reader_is_file_a_directory(&ar, i))
		{
			fs::create_directories(target, ec);
			continue;
		}
		fs::create_directories(target.parent_path(), ec);
		if (!mz_zip_reader_extract_to_file(&ar, i, paths::toUtf8(target).c_str(), 0))
		{
			error = "unpacking " + name + " failed";
			ok = false;
		}
	}
	mz_zip_reader_end(&ar);
	return ok;
}

static bool downloadPackage(const Console& c, const Release& r, const fs::path& stage,
        const InstallProgress& progress, const std::atomic<bool>& cancel, std::string& error)
{
    std::error_code ec;
    fs::path zip = stage / "package.zip";
	progress("Downloading " + c.emulator + " " + r.version, 0.f);
	bool ok = http::download(r.assetUrl, zip, [&](uint64_t done, uint64_t total) {
		uint64_t t = total ? total : r.assetSize;
		progress("Downloading " + c.emulator + " " + r.version, t ? (float)done / (float)t : 0.f);
	}, cancel, error);
	if (!ok)
	{
		return false;
	}
	progress("Checking the download", 1.f);
	std::string sha;
	if (fs::file_size(zip, ec) != r.assetSize || !Sha256::file(zip, sha) || sha != r.assetSha256)
	{
		error = "the download doesn't match the release manifest (size or SHA-256)";
		return false;
	}
	progress("Unpacking", 1.f);
	fs::path unpacked = stage / "payload";
	if (!unzip(zip, unpacked, error))
	{
		return false;
	}
	if (!fs::is_regular_file(unpacked / paths::fromUtf8(c.exe)))
	{
		error = "the package doesn't contain " + c.exe;
		return false;
	}
    if (cancel) {
        error = "Update cancelled.";
        return false;
    }
    return true;
}

bool installRelease(const Console& c, const Release& r, const InstallProgress& progress,
		const std::atomic<bool>& cancel, std::string& error)
{
	InstallState state = loadState(c);
	Installed fresh{ r.tag, newId(), r.package };
	fs::path root = paths::consoleRoot(c.id);
	fs::path stage = root / ("stage-" + fresh.id);
	fs::path dir = installDir(c, fresh);
	std::error_code ec;
	fs::create_directories(stage, ec);
	if (ec)
	{
		error = "creating the staging directory failed: " + ec.message();
		return false;
	}
	auto cleanup = [&] {
		std::error_code cleanupError;
		fs::remove_all(stage, cleanupError);
	};

    if (!downloadPackage(c,r,stage,progress,cancel,error)) {
        cleanup();
        return false;
    }
    fs::path unpacked = stage / "payload";
	fs::rename(unpacked, dir, ec);
	cleanup();
	if (ec)
	{
		error = "installing failed: " + ec.message();
		return false;
	}
	std::optional<Installed> discard = state.previous;
	state.previous = state.current;
	state.current = fresh;
	if (!saveState(c, state))
	{
		fs::remove_all(dir, ec);
		error = "saving the install state failed";
		return false;
	}
	if (discard)
		fs::remove_all(installDir(c, *discard), ec);
	progress("Installed " + c.emulator + " " + r.version, 1.f);
	return true;
}

bool rollBack(const Console& c, std::string& error)
{
	InstallState state = loadState(c);
	std::error_code ec;
	if (!state.previous || !fs::is_regular_file(installDir(c, *state.previous) / paths::fromUtf8(c.exe), ec))
	{
		error = "the previous version does not have a usable " + c.exe;
		return false;
	}
	if (needsMissingAvx2(c, *state.previous))
	{
		error = "the previous version requires AVX2";
		return false;
	}
	std::swap(state.current, state.previous);
	if (!saveState(c, state))
	{
		error = "saving the install state failed";
		return false;
	}
	return true;
}

bool installLauncher(const Console& launcher, const Release& release, const InstallProgress& progress,
                     const std::atomic<bool>& cancel, std::string& error)
{
#ifndef _WIN32
    error = "Automatic launcher updates require Windows.";
    return false;
#else
    const fs::path root = paths::exeDir();
    HANDLE lock = CreateFileW((root / L".arcadia-update.lock").c_str(), GENERIC_WRITE | DELETE,
                              0, nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
    if (lock == INVALID_HANDLE_VALUE) {
        error = "Cannot lock the Arcadia installation for updating (Windows error " +
                std::to_string(GetLastError()) + ").";
        return false;
    }
    const auto stage = root / (".arcadia-update-" + newId());
    const auto payload = stage / "payload";
    struct Change { fs::path target, backup; bool moved = false, installed = false; };
    std::vector<Change> changes;
    bool success = false, preserveBackup = false;
    try {
        fs::create_directory(stage);
        if (!downloadPackage(launcher, release, stage, progress, cancel, error))
            throw std::runtime_error(error.empty() ? "Download cancelled." : error);
        if (!fs::is_regular_file(payload / "consoles/xbox.json") ||
            !fs::is_regular_file(payload / "consoles/dreamcast.json") ||
            !fs::is_regular_file(payload / "consoles/saturn.json") ||
            !fs::is_regular_file(payload / "consoles/n64.json") ||
            !fs::is_regular_file(payload / "consoles/ps1.json"))
            throw std::runtime_error("The launcher package is missing its console descriptions.");
        std::vector<fs::path> files;
        for (const auto& entry : fs::recursive_directory_iterator(payload)) {
            if (!entry.is_regular_file()) continue;
            auto rel = entry.path().lexically_relative(payload);
            if (rel == "arcadia.exe") continue;
            if (*rel.begin() != "assets" && *rel.begin() != "consoles" && rel != "LICENSE.txt")
                throw std::runtime_error("Unexpected file in the Arcadia package.");
            files.push_back(rel);
        }
        files.emplace_back("arcadia.exe");
        if (cancel) throw std::runtime_error("Update cancelled.");
        progress("Installing Arcadia " + release.version, 1.f);
        for (const auto& rel : files) {
            const auto target = root / rel;
            const auto backup = rel == "arcadia.exe" ? root / ".arcadia-previous.exe" : stage / "previous" / rel;
            if (rel == "arcadia.exe") fs::remove(backup);
            fs::create_directories(target.parent_path());
            fs::create_directories(backup.parent_path());
            changes.push_back({target, backup});
            auto& change = changes.back();
            if (fs::exists(target)) {
                if (!fs::is_regular_file(target)) throw std::runtime_error("A package file conflicts with a directory.");
                fs::rename(target, backup);
                change.moved = true;
            }
            fs::rename(payload / rel, target);
            change.installed = true;
        }
        Process next;
        if (!next.start(root / "arcadia.exe", {}, root, error))
            throw std::runtime_error(error);
        success = true;
    } catch (const std::exception& e) {
        error = e.what();
        for (auto i = changes.rbegin(); i != changes.rend(); ++i) {
            std::error_code ec;
            if (i->installed) fs::remove(i->target, ec);
            if (!ec && i->moved) fs::rename(i->backup, i->target, ec);
            if (ec) preserveBackup = true;
        }
    }
    std::error_code ec;
    if (!preserveBackup) fs::remove_all(stage, ec);
    else error += " Recovery files were retained in " + paths::toUtf8(stage);
    CloseHandle(lock);
    return success;
#endif
}
