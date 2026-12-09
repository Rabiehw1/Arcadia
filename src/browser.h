// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "desk.h"

enum class Page { Library, All, Console, Bookmarks, Settings };

class LibraryBrowser
{
  public:
	void show(Page page, size_t console = 0);
	Page page() const { return page_; }
	size_t console() const { return console_; }
	void catalog(App& app);
	void restoreGameFocus() { focusGame_ = true; }
	void inspector(App& app);

  private:
	struct Entry {
		size_t console, game;
		std::string path;
		int64_t played;
		std::string date;
	};
	void rebuild(App& app);
	void setSort(App& app, int order);
	void list(App& app);
	void grid(App& app);
	void select(App& app, size_t index, bool launch);
	bool header(const std::string& name);
	void toolbar(App& app);

	Page page_ = Page::Library;
	size_t console_ = 0;
	char query_[192]{};
	bool dirty_ = true, scroll_ = false, initialized_ = false, focusGame_ = false;
	int sort_ = 0;
	unsigned revision_ = ~0u;
	size_t total_ = 0, index_ = 0;
	std::string selectedPath_, selectedConsole_;
	std::vector<Entry> entries_;
};
