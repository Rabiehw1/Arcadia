// SPDX-License-Identifier: GPL-2.0-or-later
#include "archive.h"
#include "paths.h"
#include <miniz.h>
#include <vector>

static bool unsafePath(const std::string& name)
{
	return name.empty() || name[0] == '/' || name.find(':') != std::string::npos
			|| ("/" + name + "/").find("/../") != std::string::npos;
}

bool unzipChecked(const std::filesystem::path& zip, const std::filesystem::path& dir,
		const ArchiveLimits& limits, std::string& error)
{
	namespace fs = std::filesystem;
	mz_zip_archive ar{};
	if (!mz_zip_reader_init_file(&ar, paths::toUtf8(zip).c_str(), 0))
	{
		error = "the download isn't a valid zip";
		return false;
	}
	struct Item { mz_uint index; std::string name; bool directory; };
	std::vector<Item> items;
	bool ok = true;
	const mz_uint n = mz_zip_reader_get_num_files(&ar);
	if (limits.maxEntries == 0 || limits.maxExpanded == 0)
	{
		error = "no unpack limits were set";
		ok = false;
	}
	else if (n > limits.maxEntries)
	{
		error = "the package holds too many files (" + std::to_string(n) + ")";
		ok = false;
	}
	// Check everything first: paths and the total unpacked size.
	uint64_t total = 0;
	for (mz_uint i = 0; i < n && ok; i++)
	{
		mz_zip_archive_file_stat st;
		if (!mz_zip_reader_file_stat(&ar, i, &st))
		{
			error = "the download isn't a valid zip";
			ok = false;
			break;
		}
		std::string name = st.m_filename;
		for (auto& ch : name)
			if (ch == '\\')
				ch = '/';
		if (unsafePath(name))
		{
			error = "the zip contains an unsafe path: " + name;
			ok = false;
			break;
		}
		const bool directory = mz_zip_reader_is_file_a_directory(&ar, i);
		if (!directory && st.m_uncomp_size > limits.maxExpanded - total)
		{
			error = "the package unpacks to more than Arcadia accepts";
			ok = false;
			break;
		}
		if (!directory)
			total += st.m_uncomp_size;
		items.push_back({ i, name, directory });
	}
	// miniz checks each file's size and CRC as it extracts.
	for (const auto& item : items)
	{
		if (!ok)
			break;
		fs::path target = dir / paths::fromUtf8(item.name);
		std::error_code ec;
		if (item.directory)
		{
			fs::create_directories(target, ec);
			continue;
		}
		fs::create_directories(target.parent_path(), ec);
		if (!mz_zip_reader_extract_to_file(&ar, item.index, paths::toUtf8(target).c_str(), 0))
		{
			error = "unpacking " + item.name + " failed";
			ok = false;
		}
	}
	mz_zip_reader_end(&ar);
	return ok;
}
