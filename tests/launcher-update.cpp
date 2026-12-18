// SPDX-License-Identifier: GPL-2.0-or-later
// Self-update verification and recovery (review #2): signed manifests are
// accepted only from Arcadia's trusted key and unchanged; a self-update is
// reversible until the new version confirms it started, including after an
// interruption, and recovering twice changes nothing.
#include "../src/launcher-update.h"
#include "../src/install.h"
#include "../src/process.h"
#include <chrono>
#include <thread>
#include <nlohmann/json.hpp>
#include "../src/paths.h"
#include "../src/release-signature.h"
#include <cstdio>
#include <fstream>
#include <string>

namespace fs = std::filesystem;

static int failures = 0;
#define CHECK(cond) do { if (!(cond)) { std::fprintf(stderr, "%s:%d: %s\n", __FILE__, __LINE__, #cond); failures++; } } while (0)

static void signatures()
{
	// Signed with the release key (key id 8d61cac763e04fcb).
	const std::string message = "{\"schema\": 1, \"test\": \"Arcadia signature test vector\"}\n";
	const std::string good = "wZC2WFyhnFi1XLz0YPKs1tkB6suocnUiw/hTx8g9fU3YZ/CWEme9HyfAf5k/2biwFEHF+PKTAlQN5hQg0OhODQ==";
	auto sig = [](const std::string& id, const std::string& signature, const std::string& algorithm = "ed25519") {
		return "{\"algorithm\": \"" + algorithm + "\", \"key_id\": \"" + id + "\", \"signature\": \"" + signature + "\"}";
	};
	std::string key, error;
	CHECK(verifyManifestSignature(message, sig("8d61cac763e04fcb", good), key, error));
	CHECK(key == "8d61cac763e04fcb");
	// A changed manifest (another version, size or digest).
	std::string changed = message;
	changed[changed.size() - 3] ^= 1;
	CHECK(!verifyManifestSignature(changed, sig("8d61cac763e04fcb", good), key, error));
	// Another key.
	CHECK(!verifyManifestSignature(message, sig("0000000000000000", good), key, error));
	// Damaged signatures.
	std::string flipped = good;
	flipped[5] = flipped[5] == 'A' ? 'B' : 'A';
	CHECK(!verifyManifestSignature(message, sig("8d61cac763e04fcb", flipped), key, error));
	CHECK(!verifyManifestSignature(message, sig("8d61cac763e04fcb", good.substr(0, 40)), key, error));
	CHECK(!verifyManifestSignature(message, sig("8d61cac763e04fcb", good, "rsa"), key, error));
	CHECK(!verifyManifestSignature(message, "not json", key, error));
	CHECK(!verifyManifestSignature(message, "{}", key, error));
}

static void write(const fs::path& p, const std::string& text)
{
	fs::create_directories(p.parent_path());
	std::ofstream(p, std::ios::binary) << text;
}

static void packages()
{
	Console launcher;
	launcher.package = "windows-x86_64";
	launcher.signedReleases = true;
	Release r;
	r.tag = "v1.2.3";
	const std::string base = "https://example.org/v1.2.3/";
	const std::string name = "arcadia-1.2.3-windows-x86_64.zip";
	nlohmann::json manifest{
		{ "schema", 1 }, { "version", "1.2.3" }, { "tag", r.tag }
	};
	auto& asset = manifest["assets"][launcher.package];
	asset = { { "name", name }, { "url", base + name }, { "size", 3 },
		{ "platform", launcher.package },
		{ "sha256", "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad" } };
	std::string error;
	auto select = [&] { return selectPackage(launcher, r, base, manifest.dump(), false, error); };
	CHECK(select());
	const auto zip = fs::temp_directory_path() / "arcadia-test-digest.zip";
	write(zip, "abc");
	CHECK(verifyPackage(zip, r, error));
	write(zip, "abd");
	CHECK(!verifyPackage(zip, r, error));
	write(zip, "ab");
	CHECK(!verifyPackage(zip, r, error));
	fs::remove(zip);
	asset["platform"] = "linux-x86_64";
	CHECK(!select());
	asset.erase("platform");
	CHECK(!select());
	launcher.signedReleases = false;
	CHECK(select());  // legacy emulator, not Arcadia
	launcher.signedReleases = true;
	asset["platform"] = launcher.package;
	asset["size"] = 3.5;
	CHECK(!select());
	asset["size"] = 3;
	manifest["version"] = "2.0.0";
	CHECK(!select());
}

static std::string read(const fs::path& p)
{
	std::string out;
	paths::readFile(p, out);
	return out;
}

// An installation with version 1, and a staged package with version 2.
static fs::path setup(const char *name, fs::path& stage)
{
	const fs::path root = fs::temp_directory_path() / name;
	std::error_code ec;
	fs::remove_all(root, ec);
	write(root / "arcadia.exe", "exe 1");
	write(root / "consoles/xbox.json", "xbox 1");
	write(root / "assets/old.png", "kept");
	stage = root / ".arcadia-update-test";
	write(stage / "payload/arcadia.exe", "exe 2");
	write(stage / "payload/consoles/xbox.json", "xbox 2");
	write(stage / "payload/assets/new.png", "new");
	return root;
}

static const std::vector<fs::path> kFiles = { "consoles/xbox.json", "assets/new.png", "arcadia.exe" };

static bool isVersion(const fs::path& root, int v)
{
	if (v == 1)
		return read(root / "arcadia.exe") == "exe 1" && read(root / "consoles/xbox.json") == "xbox 1"
				&& !fs::exists(root / "assets/new.png") && read(root / "assets/old.png") == "kept";
	return read(root / "arcadia.exe") == "exe 2" && read(root / "consoles/xbox.json") == "xbox 2"
			&& read(root / "assets/new.png") == "new" && read(root / "assets/old.png") == "kept";
}

static void updates()
{
	using namespace launcher_update;
	fs::path stage;
	std::string error;
	bool relaunch;

	// A valid update the new version confirms.
	fs::path root = setup("arcadia-update-ok", stage);
	CHECK(apply(root, stage, kFiles, error));
	CHECK(isVersion(root, 2));
	CHECK(markLaunched(root) && !confirmed(root));
	CHECK(confirm(root) && confirmed(root));
	finish(root);
	CHECK(isVersion(root, 2) && !fs::exists(journalPath(root)) && !fs::exists(stage));
	CHECK(recover(root, relaunch, error) == Recovery::None);

	// The new version never confirms: the updater puts everything back.
	root = setup("arcadia-update-rejected", stage);
	CHECK(apply(root, stage, kFiles, error));
	CHECK(markLaunched(root));
	CHECK(rollback(root, error));
	CHECK(isVersion(root, 1) && !fs::exists(journalPath(root)));

	// Interrupted after installing: the next start reverses it once, and
	// asks to start the restored arcadia.exe.
	root = setup("arcadia-update-interrupted", stage);
	CHECK(apply(root, stage, kFiles, error));
	CHECK(recover(root, relaunch, error) == Recovery::RolledBack && relaunch);
	CHECK(isVersion(root, 1));
	CHECK(recover(root, relaunch, error) == Recovery::None && !relaunch);
	CHECK(isVersion(root, 1));

	// Interrupted after the new version confirmed: the next start keeps it.
	root = setup("arcadia-update-confirmed", stage);
	CHECK(apply(root, stage, kFiles, error));
	CHECK(markLaunched(root) && confirm(root));
	CHECK(recover(root, relaunch, error) == Recovery::Finished && !relaunch);
	CHECK(isVersion(root, 2) && !fs::exists(stage));

	// Crash between linking the executable backup and swapping the
	// public name. Nothing needs to relaunch the unchanged executable.
	root = setup("arcadia-update-linked", stage);
	CHECK(apply(root, stage, kFiles, error));
	fs::rename(root / "arcadia.exe", stage / "payload/arcadia.exe");
	fs::create_hard_link(stage / "previous/arcadia.exe", root / "arcadia.exe");
	CHECK(recover(root, relaunch, error) == Recovery::RolledBack && !relaunch);
	CHECK(isVersion(root, 1));
	CHECK(recover(root, relaunch, error) == Recovery::None);

	// Older releases could be interrupted after moving the old executable aside,
	// before its replacement. The same journal also covers a second
	// interruption just after another original was restored.
	root = setup("arcadia-update-midway", stage);
	CHECK(apply(root, stage, kFiles, error));
	CHECK(!confirm(root));
	fs::rename(root / "arcadia.exe", stage / "payload/arcadia.exe");
	fs::remove(root / "consoles/xbox.json");
	fs::rename(stage / "previous/consoles/xbox.json", root / "consoles/xbox.json");
	CHECK(!apply(root, stage, kFiles, error));
	CHECK(recover(root, relaunch, error) == Recovery::RolledBack);
	CHECK(isVersion(root, 1));
	CHECK(recover(root, relaunch, error) == Recovery::None);
	CHECK(isVersion(root, 1));

	// An incomplete payload must not alter the installed files.
	root = setup("arcadia-update-broken", stage);
	fs::remove(stage / "payload/assets/new.png");
	CHECK(!apply(root, stage, kFiles, error) && !error.empty());
	CHECK(isVersion(root, 1) && !fs::exists(journalPath(root)));

	// Stale stage folders without a journal are removed.
	root = setup("arcadia-update-stale", stage);
	removeStaleStages(root);
	CHECK(!fs::exists(stage) && isVersion(root, 1));

	for (const char *name : { "ok", "rejected", "interrupted", "confirmed", "broken", "stale", "midway", "linked" }) {
		std::error_code ec;
		fs::remove_all(fs::temp_directory_path() / (std::string("arcadia-update-") + name), ec);
	}
}

// Exercise real image mappings on the release runner. Both processes
// stay alive through the replacement and the reverse operation.
static void runningImages(const fs::path& self)
{
	using namespace launcher_update;
	fs::path stage;
	auto root = setup("arcadia-update-running", stage);
	auto exe = root / "arcadia.exe";
	fs::copy_file(self, exe, fs::copy_options::overwrite_existing);
	fs::copy_file(self, stage / "payload/arcadia.exe", fs::copy_options::overwrite_existing);
	fs::create_hard_link(exe, root / "original");
	Process old, next;
	std::string error;
	CHECK(old.start(exe, { "--hold-image" }, root, error));
	CHECK(old.running());
	if (old.running()) {
		const bool applied = apply(root, stage, kFiles, error);
		if (!applied)
			std::fprintf(stderr, "live replacement failed: %s\n", error.c_str());
		CHECK(applied);
		if (applied) {
			CHECK(!fs::equivalent(exe, root / "original"));
			CHECK(next.start(exe, { "--hold-image" }, root, error));
			CHECK(rollback(root, error));
			CHECK(fs::equivalent(exe, root / "original"));
			CHECK(old.running() && next.running());
			next.terminate();
		}
		old.terminate();
	}
	fs::remove_all(root);
}

int main(int argc, char **argv)
{
	if (argc == 2 && std::string(argv[1]) == "--hold-image") {
		std::this_thread::sleep_for(std::chrono::seconds(30));
		return 0;
	}
	runningImages(fs::absolute(argv[0]));
	signatures();
	packages();
	updates();
	if (failures) {
		std::fprintf(stderr, "%d failure(s)\n", failures);
		return 1;
	}
	std::printf("launcher update: all tests passed\n");
	return 0;
}
