// SPDX-License-Identifier: GPL-2.0-or-later
#include "install.h"
#include "download-limits.h"
#include "sha256.h"
#include <nlohmann/json.hpp>
#include <regex>

using nlohmann::json;

bool selectPackage(const Console& c, Release& out, const std::string& base, const std::string& body,
		bool hasAvx2, std::string& error)
{
	try {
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
		if (!c.packageAvx2.empty() && assets.contains(c.packageAvx2) && hasAvx2)
			out.package = c.packageAvx2;
		const json& a = assets.at(out.package);
		// Signed manifests name each asset's platform; it must be the one chosen.
		if ((c.signedReleases || a.contains("platform")) &&
				a.value("platform", std::string()) != out.package)
		{
			error = "the release manifest lists the " + out.package + " package for another platform";
			return false;
		}
		out.assetName = a.at("name").get<std::string>();
		out.assetUrl = a.at("url").get<std::string>();
		if (!a.at("size").is_number_unsigned())
		{
			error = "the release manifest does not list a whole byte count";
			return false;
		}
		out.assetSize = a.at("size").get<uint64_t>();
		out.assetSha256 = a.at("sha256").get<std::string>();
		if (c.signedReleases && ("v" + out.version != out.tag ||
				out.assetName != "arcadia-" + out.version + "-" + out.package + ".zip"))
		{
			error = "the signed version or package name does not match the release";
			return false;
		}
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
		error = std::string("reading the release manifest: ") + e.what();
		return false;
	}
}

bool verifyPackage(const fs::path& zip, const Release& r, std::string& error)
{
	std::error_code ec;
	std::string sha;
	if (fs::file_size(zip, ec) != r.assetSize || !Sha256::file(zip, sha) || sha != r.assetSha256)
	{
		error = "the download doesn't match the release manifest (size or SHA-256)";
		return false;
	}
	return true;
}
