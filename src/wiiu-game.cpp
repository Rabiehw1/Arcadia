// SPDX-License-Identifier: GPL-2.0-or-later
#include "wiiu-game.h"
#include "paths.h"
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <system_error>

namespace fs = std::filesystem;

namespace wiiu {
namespace {

std::string lower(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
	return s;
}

// The text of the first <name ...>text</name> in a small XML file, with entities decoded.
std::string elementText(const std::string& xml, const std::string& name)
{
	const auto open = xml.find("<" + name);
	if (open == xml.npos)
		return {};
	const auto start = xml.find('>', open);
	if (start == xml.npos || xml[start - 1] == '/')
		return {};
	const auto end = xml.find("</" + name + ">", start);
	if (end == xml.npos)
		return {};
	const auto raw = xml.substr(start + 1, end - start - 1);
	std::string out;
	for (size_t i = 0; i < raw.size(); ++i) {
		if (raw[i] != '&') {
			out += raw[i];
			continue;
		}
		const auto semi = raw.find(';', i);
		const auto entity = semi == raw.npos ? std::string() : raw.substr(i + 1, semi - i - 1);
		if (entity == "amp") out += '&';
		else if (entity == "lt") out += '<';
		else if (entity == "gt") out += '>';
		else if (entity == "quot") out += '"';
		else if (entity == "apos") out += '\'';
		else if (entity.size() > 1 && entity[0] == '#') {
			const bool hex = entity[1] == 'x' || entity[1] == 'X';
			const unsigned long cp = std::strtoul(entity.c_str() + (hex ? 2 : 1), nullptr, hex ? 16 : 10);
			if (cp == 10 || cp == 13)
				out += ' ';
			else if (cp >= 32 && cp < 128)
				out += char(cp);
		} else {
			out += '&';
			continue;
		}
		i = semi;
	}
	// one line, single spaces
	std::string line;
	for (char ch : out) {
		const bool space = ch == '\n' || ch == '\r' || ch == '\t' || ch == ' ';
		if (space) {
			if (!line.empty() && line.back() != ' ')
				line += ' ';
		} else
			line += ch;
	}
	while (!line.empty() && line.back() == ' ')
		line.pop_back();
	return line;
}

} // namespace

fs::path gameFolder(const fs::path& rpx)
{
	const auto code = rpx.parent_path();
	if (lower(paths::toUtf8(code.filename())) != "code" || !code.has_parent_path())
		return {};
	const auto folder = code.parent_path();
	std::error_code ec;
	if (!fs::is_regular_file(folder / "meta" / "meta.xml", ec))
		return {};
	return folder;
}

bool isStartProgram(const fs::path& rpx)
{
	const auto folder = gameFolder(rpx);
	if (folder.empty())
		return true;
	std::string cos;
	if (!paths::readFile(folder / "code" / "cos.xml", cos))
		return true;
	// argstr is the program's file name, sometimes followed by its arguments
	auto program = elementText(cos, "argstr");
	const auto space = program.find(' ');
	if (space != program.npos)
		program.resize(space);
	if (program.empty())
		return true;
	return lower(program) == lower(paths::toUtf8(rpx.filename()));
}

std::string metaTitle(const fs::path& folder)
{
	std::string meta;
	if (!paths::readFile(folder / "meta" / "meta.xml", meta))
		return {};
	return elementText(meta, "longname_en");
}

} // namespace wiiu
