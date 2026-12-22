// SPDX-License-Identifier: GPL-2.0-or-later
#include "console.h"
#include "paths.h"
#include <algorithm>
#include <nlohmann/json.hpp>

using nlohmann::json;

static std::vector<std::string> strings(const json& j, const char *key)
{
	std::vector<std::string> out;
	if (j.contains(key))
		for (const auto& v : j.at(key))
			out.push_back(v.get<std::string>());
	return out;
}

std::vector<Console> loadConsoles(std::vector<std::string>& errors)
{
	std::vector<Console> out;
	fs::path dir = paths::exeDir() / "consoles";
	std::error_code ec;
	std::vector<fs::path> files;
	for (const auto& e : fs::directory_iterator(dir, ec))
		if (e.path().extension() == ".json")
			files.push_back(e.path());
	std::sort(files.begin(), files.end());
	for (const auto& f : files)
	{
		std::string text;
		if (!paths::readFile(f, text))
			continue;
		try {
			json j = json::parse(text);
			if (j.value("schema", 0) != 1)
				throw std::runtime_error("unsupported schema");
			Console c;
			c.id = j.at("id").get<std::string>();
			c.name = j.at("name").get<std::string>();
			c.emulator = j.at("emulator").get<std::string>();
			c.localOnly = j.value("local_only", false);
			c.requiresGame = j.value("requires_game", false);
			c.repo = j.at("repo").get<std::string>();
			c.package = j.value("package", std::string("windows-x86_64"));
			c.packageAvx2 = j.value("package_avx2", std::string());
			c.exe = j.at("exe").get<std::string>();
			c.extensions = strings(j, "extensions");
			for (auto& e : c.extensions)
				std::transform(e.begin(), e.end(), e.begin(), [](unsigned char ch) { return (char)std::tolower(ch); });
			c.args = strings(j, "args");
			c.gameArgs = strings(j, "game_args");
			c.tvFullscreenArgs = strings(j, "tv_fullscreen_args");
			c.description = j.value("description", std::string());
			c.thumbnails = j.value("thumbnails", std::string());
			if (j.contains("initial_files"))
				for (const auto& [name, body] : j.at("initial_files").items())
					c.initialFiles[name] = body.get<std::string>();
			if (j.contains("settings"))
				c.settings = parseConsoleSettings(j.at("settings"));
			if (c.id.empty() || c.id.find_first_of("/\\.:") != std::string::npos)
				throw std::runtime_error("bad id");
			if (c.exe.find_first_of("/\\") != std::string::npos)
				throw std::runtime_error("exe must be a plain file name");
			out.push_back(std::move(c));
		} catch (const std::exception& e) {
			errors.push_back(paths::toUtf8(f.filename()) + ": " + e.what());
		}
	}
	return out;
}

std::string expandArg(const std::string& tmpl, const std::map<std::string, std::string>& vars)
{
	std::string out;
	for (size_t i = 0; i < tmpl.size();)
	{
		if (tmpl[i] == '{')
		{
			size_t end = tmpl.find('}', i);
			if (end != std::string::npos)
			{
				auto it = vars.find(tmpl.substr(i + 1, end - i - 1));
				if (it != vars.end())
				{
					out += it->second;
					i = end + 1;
					continue;
				}
			}
		}
		out += tmpl[i++];
	}
	return out;
}
