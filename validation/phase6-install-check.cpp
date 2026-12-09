#include "http.h"
#include "install.h"
#include "sha256.h"

#include <fstream>
#include <iostream>
#include <miniz.h>
#include <stdexcept>

namespace {
fs::path packageFile;
void require(bool ok, const std::string& message)
{
	if (!ok)
		throw std::runtime_error(message);
}
}

bool http::get(const std::string&, std::string&, std::string&)
{
	throw std::runtime_error("Unexpected metadata request");
}

bool http::download(const std::string&, const fs::path& path, const Progress& progress,
                    const std::atomic<bool>& cancel, std::string& error)
{
	if (cancel)
	{
		error = "cancelled";
		return false;
	}
	std::error_code ec;
	fs::copy_file(packageFile, path, ec);
	if (ec)
	{
		error = ec.message();
		return false;
	}
	const auto bytes = fs::file_size(path);
	progress(bytes, bytes);
	return true;
}

int main()
{
	try
	{
		require(paths::exeDir() == paths::dataRoot(), "Expected a portable test directory");
		packageFile = paths::exeDir() / "fixture.zip";
		mz_zip_archive zip{};
		const char data[] = "executable fixture";
		const auto zipPath = paths::toUtf8(packageFile);
		require(mz_zip_writer_init_file(&zip, zipPath.c_str(), 0), "Create test package");
		require(mz_zip_writer_add_mem(&zip, "fixture.exe", data, sizeof(data), 0), "Add test executable");
		require(mz_zip_writer_finalize_archive(&zip), "Finalize test package");
		mz_zip_writer_end(&zip);

		Console console;
		console.id = "phase6-update-fixture";
		console.emulator = "Fixture";
		console.exe = "fixture.exe";
		const auto root = paths::consoleRoot(console.id);

		Release release;
		release.tag = release.version = "v1.0.0";
		release.package = "windows-x86_64";
		release.assetSize = fs::file_size(packageFile);
		require(Sha256::file(packageFile, release.assetSha256), "Hash test package");
		const std::atomic<bool> running{false};
		const auto ignore = [](const std::string&, float) {};
		std::string error;
		const auto install = [&](const Release& package, const InstallProgress& progress) {
			error.clear();
			return installRelease(console, package, progress, running, error);
		};

		bool ok = install(release, ignore);
		require(ok, "Initial install: " + error);
		const auto first = loadState(console);
		require(first.current && first.current->tag == release.tag, "Initial release was not activated");

		release.tag = release.version = "v1.1.0";
		auto wrong = release;
		wrong.assetSha256.assign(64, '0');
		require(!install(wrong, ignore) && error.find("SHA-256") != std::string::npos,
		        "Hash mismatch did not fail");
		require(loadState(console).current->id == first.current->id, "Hash failure changed current release");

		fs::path blocked;
		const auto blockActivation = [&](const std::string& step, float) {
			if (step != "Unpacking")
				return;
			for (const auto& entry : fs::directory_iterator(root))
			{
				const auto folder = paths::toUtf8(entry.path().filename());
				if (folder.rfind("stage-", 0) == 0)
				{
					blocked = root / ("install-" + folder.substr(6));
					fs::create_directory(blocked);
					std::ofstream(blocked / "blocker.txt") << "Do not overwrite";
				}
			}
		};
		require(!install(release, blockActivation) && error.find("installing failed:") != std::string::npos,
		        "Activation failure was hidden by staging cleanup: " + error);
		require(!blocked.empty() && fs::exists(blocked / "blocker.txt"), "Activation overwrote existing files");
		require(loadState(console).current->id == first.current->id, "Activation failure changed current release");

		ok = install(release, ignore);
		require(ok, "Managed update: " + error);
		const auto updated = loadState(console);
		require(updated.current && updated.previous && updated.current->tag == release.tag &&
		        updated.previous->id == first.current->id, "Managed update lost the rollback version");
		ok = rollBack(console, error);
		require(ok, "Rollback: " + error);
		require(loadState(console).current->id == first.current->id, "Rollback did not restore the previous version");

		fs::remove(installDir(console, *updated.current) / console.exe);
		require(!rollBack(console, error), "Rollback accepted a missing executable");
		require(loadState(console).current->id == first.current->id, "Invalid rollback changed the current version");
		std::cout << "PASS initial install, SHA-256 rejection, activation failure recovery, update, rollback, missing executable\n";
		return 0;
	}
	catch (const std::exception& error)
	{
		std::cerr << error.what() << '\n';
		return 1;
	}
}
