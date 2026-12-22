// SPDX-License-Identifier: GPL-2.0-or-later
// Builds small extracted Wii U game folders and checks that each is listed once, by the
// program code/cos.xml names, under the title in meta/meta.xml.
#include "../src/wiiu-game.h"
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>

namespace fs = std::filesystem;

static int failures = 0;

static void check(bool ok, const std::string& what)
{
	if (!ok) {
		std::cerr << "FAIL: " << what << "\n";
		++failures;
	}
}

static void write(const fs::path& p, const std::string& text)
{
	fs::create_directories(p.parent_path());
	std::ofstream(p, std::ios::binary) << text;
}

int main()
{
	const fs::path root = fs::temp_directory_path() / "arcadia-wiiu-game-test";
	fs::remove_all(root);

	// An extracted game with a cos.xml naming its program and a two-line title.
	const fs::path game = root / "Garden Game [00050000101ABC00]";
	write(game / "code" / "app.xml", "<app/>");
	write(game / "code" / "cos.xml", "<?xml version=\"1.0\"?>\n<app>\n  <argstr type=\"string\" length=\"4096\">Garden.rpx</argstr>\n</app>\n");
	write(game / "code" / "Garden.rpx", "rpx");
	write(game / "code" / "Tools.rpx", "rpx");
	write(game / "content" / "data.bin", "x");
	write(game / "meta" / "meta.xml",
		"<?xml version=\"1.0\"?>\n<menu>\n  <longname_ja type=\"string\">x</longname_ja>\n"
		"  <longname_en type=\"string\" length=\"512\">Garden Game\n  Deluxe &amp; More</longname_en>\n</menu>\n");

	check(wiiu::gameFolder(game / "code" / "Garden.rpx") == game, "the game folder of code/Garden.rpx");
	check(wiiu::isStartProgram(game / "code" / "Garden.rpx"), "the program cos.xml names is listed");
	check(!wiiu::isStartProgram(game / "code" / "Tools.rpx"), "another program is not listed");
	check(wiiu::metaTitle(game) == "Garden Game Deluxe & More", "the title from meta.xml, on one line");

	// cos.xml names the program in another case, with arguments after it.
	write(game / "code" / "cos.xml", "<app><argstr>garden.RPX -mode 1</argstr></app>");
	check(wiiu::isStartProgram(game / "code" / "Garden.rpx"), "case and arguments are ignored");

	// A game without cos.xml lists its programs.
	const fs::path plain = root / "Plain";
	write(plain / "code" / "Main.rpx", "rpx");
	write(plain / "meta" / "meta.xml", "<menu><longname_en>Plain&#x0A;Game</longname_en></menu>");
	check(wiiu::isStartProgram(plain / "code" / "Main.rpx"), "no cos.xml: the program is listed");
	check(wiiu::metaTitle(plain) == "Plain Game", "a numeric line break becomes a space");

	// A loose .rpx (homebrew) is listed as itself.
	write(root / "homebrew.rpx", "rpx");
	check(wiiu::gameFolder(root / "homebrew.rpx").empty(), "a loose .rpx has no game folder");
	check(wiiu::isStartProgram(root / "homebrew.rpx"), "a loose .rpx is listed");

	// A code folder without meta/meta.xml is not an extracted game.
	write(root / "Other" / "code" / "x.rpx", "rpx");
	check(wiiu::gameFolder(root / "Other" / "code" / "x.rpx").empty(), "no meta.xml: no game folder");
	check(wiiu::metaTitle(root / "Other").empty(), "no meta.xml: no title");

	fs::remove_all(root);
	if (failures)
		return 1;
	std::cout << "Wii U game folder tests passed\n";
	return 0;
}
