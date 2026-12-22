// SPDX-License-Identifier: GPL-2.0-or-later
#include "install.h"
#include "archive.h"
#include "launcher-update.h"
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
		// A manifest that names each asset's platform must name the one chosen.
		if (a.contains("platform") && a.at("platform").get<std::string>() != out.package)
		{
			error = "the release manifest lists the " + out.package + " package for another platform";
			return false;
		}
		out.assetName = a.at("name").get<std::string>();
		out.assetUrl = a.at("url").get<std::string>();
		out.assetSize = a.at("size").get<uint64_t>();
		out.assetSha256 = a.at("sha256").get<std::string>();
		static const std::regex namePattern("^[A-Za-z0-9_.-]+\\.zip$");
		static const std::regex shaPattern("^[0-9a-f]{64}$");
		if (!std::regex_match(out.assetName, namePattern) || out.assetUrl != base + out.assetName
				|| !std::regex_match(out.assetSha256, shaPattern) || out.assetSize == 0
				|| out.assetSize > limits::kPackageDownload)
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

static bool downloadPackage(const Console& c, const Release& r, const fs::path& stage,
        const InstallProgress& progress, const std::atomic<bool>& cancel, std::string& error)
{
    std::error_code ec;
    fs::path zip = stage / "package.zip";
	progress("Downloading " + c.emulator + " " + r.version, 0.f);
	bool ok = http::download(r.assetUrl, zip, DownloadLimits{ r.assetSize, limits::kPackageDownload },
			[&](uint64_t done, uint64_t total) {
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
	if (!unzipChecked(zip, unpacked, ArchiveLimits{ limits::kPackageExpanded, limits::kPackageEntries }, error))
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
	if (discard && (!state.previous || state.previous->id != discard->id)) {
		const auto old = installDir(c, *discard);
		if (c.id != "ps3" || !hasKrakenProfile(old))
			fs::remove_all(old, ec);
	}
	progress("Installed " + c.emulator + " " + r.version, 1.f);
	return true;
}

bool installLocal(const Console& c, const fs::path& folder, std::string& error)
{
	const auto exe = paths::fromUtf8(c.exe);
	if (!c.localOnly || exe.empty() || exe != exe.filename() || exe.extension() != ".exe") {
		error = "This profile does not support local installation.";
		return false;
	}
	auto state = loadState(c);
	Installed fresh{ "local", newId(), c.package };
	const auto dir = installDir(c, fresh);
	std::error_code ec;
	fs::create_directories(dir.parent_path(), ec);
	if (ec || !fs::create_directory(dir, ec)) {
		error = "Cannot create a new installation folder.";
		return false;
	}
	auto fail = [&](const std::string& message) {
		error = message;
		fs::remove_all(dir, ec);
		return false;
	};
	// Copy only the requested executable and supported local runtime files.
	for (auto name : { c.exe, std::string("libgcc_s_seh-1.dll"), std::string("libstdc++-6.dll"),
			std::string("libwinpthread-1.dll") }) {
		auto file = paths::fromUtf8(name);
		auto source = folder / file;
		if (file != exe && !fs::exists(source, ec) && !ec)
			continue;
		std::string before, after;
		if (!fs::is_regular_file(source, ec) || fs::is_symlink(source, ec) || ec ||
				!Sha256::file(source, before) || !fs::copy_file(source, dir / file, ec) ||
				!Sha256::file(dir / file, after) || before != after)
			return fail("Cannot copy and verify " + name);
		if (file == exe) {
#ifdef _WIN32
			DWORD type{};
			if (!GetBinaryTypeW((dir / file).c_str(), &type) || type != SCS_64BIT_BINARY)
				return fail("Expected a Windows x64 executable.");
#endif
			fresh.tag += "-" + after.substr(0, 12);
		}
	}
	state.previous = state.current;
	state.current = fresh;
	if (!saveState(c, state))
		return fail("Could not save the installation state.");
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
    bool success = false;
    try {
        fs::create_directory(stage);
        if (!downloadPackage(launcher, release, stage, progress, cancel, error))
            throw std::runtime_error(error.empty() ? "Download cancelled." : error);
        for (const char *console : { "xbox", "dreamcast", "saturn", "n64", "ps1", "gamecube", "wii", "xbox360", "ps2", "ps3" })
            if (!fs::is_regular_file(payload / "consoles" / (std::string(console) + ".json")))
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
        if (!launcher_update::apply(root, stage, files, error))
            throw std::runtime_error(error);
        // Start the new version and keep the old files until it reports that
        // it is up; if it doesn't within a minute, put everything back.
        if (!launcher_update::markLaunched(root)) {
            std::string undoError;
            if (!launcher_update::rollback(root, undoError))
                throw std::runtime_error("Could not record startup or restore Arcadia: " + undoError);
            throw std::runtime_error("Could not record startup. The previous version was restored.");
        }
        Process next;
        std::string startError;
        bool started = next.start(root / "arcadia.exe", { "--confirm-update" }, root, startError);
        for (int waited = 0; started && waited < 600 && !launcher_update::confirmed(root); waited++) {
            if (!next.running()) break;
            Sleep(100);
        }
        if (!launcher_update::confirmed(root)) {
            if (started) next.terminate();
            std::string undoError;
            const bool restored = launcher_update::rollback(root, undoError);
            throw std::runtime_error(std::string(started ? "Arcadia " + release.version +
                    " didn't start correctly" : "Arcadia " + release.version + " couldn't be started: " +
                    startError) + (restored ? "; the current version was kept." :
                    "; restoring the current version failed (" + undoError + ")."));
        }
        launcher_update::finish(root);
        success = true;
    } catch (const std::exception& e) {
        error = e.what();
        std::error_code ec;
        if (!fs::exists(launcher_update::journalPath(root), ec))
            fs::remove_all(stage, ec);
    }
    CloseHandle(lock);
    return success;
#endif
}
