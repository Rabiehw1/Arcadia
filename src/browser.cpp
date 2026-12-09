// SPDX-License-Identifier: GPL-2.0-or-later
#include "browser.h"
#include <SDL_stdinc.h>
#include <algorithm>
#include <array>
#include <cmath>

using namespace desk;

enum SortOrder { TitleAZ, TitleZA, ConsoleAZ, ConsoleZA, Newest, Oldest, Recent, LeastRecent, OrderCount };
static constexpr std::array<const char*, OrderCount> sortNames = {
	"Title (A–Z)",		"Title (Z–A)",		"Console (A–Z)",		"Console (Z–A)",
	"Release (newest)", "Release (oldest)", "Last played (recent)", "Last played (oldest)"};

void LibraryBrowser::show(Page page, size_t console)
{
	page_ = page;
	console_ = console;
	query_[0] = '\0';
	dirty_ = true;
	scroll_ = true;
}

void LibraryBrowser::rebuild(App& app)
{
	entries_.clear();
	total_ = 0;
	auto& consoles = app.consoles();
	for (size_t i = 0; i < consoles.size(); ++i) {
		if (page_ == Page::Console && i != console_)
			continue;
		const auto& games = consoles[i].games;
		for (size_t j = 0; j < games.size(); ++j) {
			const auto& g = games[j];
			auto key = paths::toUtf8(g.path);
			if (page_ == Page::Bookmarks && !app.library().bookmarked(key))
				continue;
			++total_;
			if (*query_ && !SDL_strcasestr(g.info.title.c_str(), query_) &&
				!SDL_strcasestr(g.title.c_str(), query_))
				continue;
			auto when = app.library().lastPlayed(key);
			entries_.push_back({i, j, std::move(key), when, playedDate(when)});
		}
	}
	std::stable_sort(entries_.begin(), entries_.end(), [&](const Entry& a, const Entry& b) {
		auto& left = consoles[a.console];
		auto& right = consoles[b.console];
		auto& x = left.games[a.game].info;
		auto& y = right.games[b.game].info;
		if (sort_ == ConsoleAZ || sort_ == ConsoleZA) {
			int cmp = SDL_strcasecmp(consoleName(left.console), consoleName(right.console));
			if (cmp)
				return sort_ == ConsoleAZ ? cmp < 0 : cmp > 0;
		}
		if ((sort_ == Newest || sort_ == Oldest) && x.year != y.year) {
			if (!x.year || !y.year)
				return x.year != 0;
			return sort_ == Newest ? x.year > y.year : x.year < y.year;
		}
		if ((sort_ == Recent || sort_ == LeastRecent) && a.played != b.played) {
			if (!a.played || !b.played)
				return a.played != 0;
			return sort_ == Recent ? a.played > b.played : a.played < b.played;
		}
		int cmp = SDL_strcasecmp(x.title.c_str(), y.title.c_str());
		if (cmp)
			return sort_ == TitleZA ? cmp > 0 : cmp < 0;
		return a.path < b.path;
	});
	auto it = std::find_if(entries_.begin(), entries_.end(), [&](const Entry& e) {
		return e.path == selectedPath_ && consoles[e.console].console.id == selectedConsole_;
	});
	index_ = it == entries_.end() ? 0 : size_t(it - entries_.begin());
	dirty_ = false;
	revision_ = app.libraryRevision;
}

void LibraryBrowser::setSort(App& app, int order)
{
	if (sort_ == order)
		return;
	sort_ = order;
	app.library().setView(order, app.library().gridView());
	dirty_ = true;
	scroll_ = true;
}

void LibraryBrowser::select(App& app, size_t index, bool launch)
{
	index_ = index;
	const auto& e = entries_[index];
	auto& system = app.consoles()[e.console];
	selectedPath_ = e.path;
	selectedConsole_ = system.console.id;
	if (launch && canPlay(app, system))
		app.play(e.console, &system.games[e.game]);
}

bool LibraryBrowser::header(const std::string& name)
{
	auto start = ImGui::GetCursorPos();
	float w = ImGui::GetContentRegionAvail().x;
	float searchW = std::clamp(w * .32f, px(145), px(205));
	auto* large = font(Face::Heading);
	float titleW = large->CalcTextSizeA(displaySize(large), FLT_MAX, 0, name.c_str()).x;
	bool beside = w - titleW > searchW + px(20);
	text(Face::Heading, name);
	auto below = ImGui::GetCursorPos();
	if (beside)
		ImGui::SetCursorPos(ImVec2(start.x + w - searchW, start.y + px(12)));
	else {
		ImGui::TextDisabled("Your multi-console game collection");
		gap(2);
	}
	auto p = ImGui::GetCursorScreenPos();
	ImGui::SetNextItemWidth(beside ? searchW : w);
	ImGui::PushFont(font(Face::Small));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(31), px(6)));
	bool changed = ImGui::InputTextWithHint("##Search games", "Search games", query_, sizeof(query_));
	auto b = ImGui::GetItemRectMax();
	icon(Icon::Search, ImVec2(p.x + px(9), p.y + (b.y - p.y - px(15)) / 2), px(15), muted);
	ImGui::PopStyleVar();
	ImGui::PopFont();
	if (beside) {
		ImGui::SetCursorPos(below);
		ImGui::TextDisabled("Your multi-console game collection");
	}
	gap(10);
	line(ink);
	return changed;
}

void LibraryBrowser::toolbar(App& app)
{
	const float w = ImGui::GetContentRegionAvail().x;
	const float h = px(33), segment = px(38);
	bool wide = w >= px(493);
	auto* labelFont = font(Face::Small);
	float valueW = labelFont->CalcTextSizeA(displaySize(labelFont), FLT_MAX, 0, sortNames[sort_]).x;
	float comboW = std::min(std::max(px(165), valueW + px(42)), w - px(wide ? 258 : 182));
	float controls = comboW + segment * 2 + px(12) + (wide ? px(61) : 0);
	auto start = ImGui::GetCursorPos();
	ImGui::SetCursorPosY(start.y + px(4));
	if (*query_)
		ImGui::Text("%zu of %zu games", entries_.size(), total_);
	else
		ImGui::Text("%zu %s", total_, total_ == 1 ? "game" : "games");
	ImGui::SetCursorPos(ImVec2(start.x + w - controls, start.y));
	if (wide) {
		ImGui::AlignTextToFramePadding();
		ImGui::TextDisabled("Sort by");
		ImGui::SameLine(start.x + w - controls + px(61));
	}
	auto pos = ImGui::GetCursorScreenPos();
	ImGui::SetNextItemWidth(comboW);
	ImGui::PushFont(font(Face::Small));
	ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(px(12), (h - displaySize(font(Face::Small))) * .5f));
	bool open = ImGui::BeginCombo("##Sort by", sortNames[sort_], ImGuiComboFlags_NoArrowButton);
	ImGui::PopStyleVar();
	if (open) {
		for (int i = 0; i < OrderCount; ++i) {
			if (ImGui::Selectable(sortNames[i], sort_ == i))
				setSort(app, i);
			if (sort_ == i)
				ImGui::SetItemDefaultFocus();
		}
		ImGui::EndCombo();
	}
	ImGui::PopFont();
	icon(Icon::Down, ImVec2(pos.x + comboW - px(22), pos.y + (h - px(14)) / 2), px(14), ink);
	ImGui::SameLine(0, px(12));
	bool gridView = app.library().gridView();
	if (button("List view", Icon::List, nullptr, ImVec2(segment, h),
			   gridView ? Surface::Outline : Surface::Primary, "List view", ImDrawFlags_RoundCornersLeft) &&
		gridView) {
		app.library().setView(sort_, false);
		scroll_ = true;
	}
	ImGui::SameLine(0, 0);
	if (button("Grid view", Icon::Grid, nullptr, ImVec2(segment, h),
			   gridView ? Surface::Primary : Surface::Outline, "Grid view", ImDrawFlags_RoundCornersRight) &&
		!gridView) {
		app.library().setView(sort_, true);
		scroll_ = true;
	}
}

// Keep both the column headings and scrolled rows on identical guides.
struct Columns {
	float width, console, release, played;
	bool showYear, showDate;
	explicit Columns(float w) : width(w), showYear(w >= px(343)), showDate(w >= px(485))
	{
		played = showDate ? w * .827f : w;
		release = showYear ? played - (showDate ? w * .132f : px(65)) : played;
		console = release - (showDate ? w * .253f : std::min(px(141), w * .31f));
	}
};

static void wrappedLabel(ImVec2 a, ImVec2 b, ImFont* f, ImU32 color, const std::string& value)
{
	float wrap = std::max(1.f, b.x - a.x);
	float height = f->CalcTextSizeA(displaySize(f), FLT_MAX, wrap, value.c_str()).y;
	auto* d = ImGui::GetWindowDrawList();
	d->PushClipRect(a, b, true);
	d->AddText(f, displaySize(f), ImVec2(a.x, a.y + std::max(0.f, (b.y - a.y - height) * .5f)), color,
			   value.c_str(), nullptr, wrap);
	d->PopClipRect();
}

void LibraryBrowser::list(App& app)
{
	auto start = ImGui::GetCursorPos();
	float width = ImGui::GetContentRegionAvail().x - ImGui::GetStyle().ScrollbarSize;
	Columns cols(width);
	const float row = px(width >= px(485) ? 116 : 94), head = px(32);
	auto column = [&](const char* label, float x, float end, int forward, int reverse) {
		ImGui::SetCursorPos(ImVec2(start.x + x, start.y));
		auto p = ImGui::GetCursorScreenPos();
		if (ImGui::InvisibleButton(label, ImVec2(end - x, head), ImGuiButtonFlags_EnableNav))
			setSort(app, sort_ == forward ? reverse : forward);
		auto* f = font(Face::Strong);
		float pad = x == 0 ? px(9) : 0;
		ImGui::GetWindowDrawList()->AddText(f, displaySize(f),
											ImVec2(p.x + pad, p.y + (head - displaySize(f)) * .5f), ink, label);
		if (sort_ == forward || sort_ == reverse) {
			float textW = f->CalcTextSizeA(displaySize(f), FLT_MAX, 0, label).x;
			icon(sort_ == forward ? Icon::Up : Icon::Down,
				 ImVec2(p.x + pad + textW + px(4), p.y + (head - px(12)) / 2), px(12), ink);
		}
	};
	column("Title", 0, cols.console, TitleAZ, TitleZA);
	column("Console", cols.console, cols.release, ConsoleAZ, ConsoleZA);
	if (cols.showYear)
		column("Release", cols.release, cols.played, Newest, Oldest);
	if (cols.showDate)
		column("Last played", cols.played, width, Recent, LeastRecent);
	ImGui::SetCursorPos(ImVec2(start.x, start.y + head));
	line(ink);
	if (dirty_)
		rebuild(app);
	ImGui::BeginChild("Game list", ImVec2(0, 0), 0, ImGuiWindowFlags_AlwaysVerticalScrollbar);
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(0, 0));
	if (scroll_) {
		ImGui::SetScrollY(std::max(0.f, index_ * row - ImGui::GetWindowHeight() * .4f));
		scroll_ = false;
	}
	ImGuiListClipper clip;
	clip.Begin(static_cast<int>(entries_.size()), row);
	if (focusGame_)
		clip.IncludeItemByIndex(static_cast<int>(index_));
	while (clip.Step())
		for (int n = clip.DisplayStart; n < clip.DisplayEnd; ++n) {
			auto& e = entries_[n];
			auto& system = app.consoles()[e.console];
			auto& game = system.games[e.game];
			auto a = ImGui::GetCursorScreenPos();
			ImGui::PushID(n);
			if (focusGame_ && static_cast<size_t>(n) == index_)
			{
				ImGui::SetKeyboardFocusHere();
				focusGame_ = false;
			}
			bool pressed =
				ImGui::InvisibleButton("Select game", ImVec2(width, row), ImGuiButtonFlags_EnableNav);
			bool hover = ImGui::IsItemHovered();
			bool launch = hover && ImGui::IsMouseDoubleClicked(0);
			if (pressed || launch)
				select(app, n, launch);
			bool active = index_ == static_cast<size_t>(n);
			auto* d = ImGui::GetWindowDrawList();
			ImVec2 b(a.x + width, a.y + row);
			if (active || hover)
				d->AddRectFilled(ImVec2(a.x, a.y + px(2)), ImVec2(b.x, b.y - px(2)),
								 active ? cobalt : IM_COL32(236, 233, 227, 255), px(7));
			else
				d->AddLine(ImVec2(a.x + px(4), b.y - 1), ImVec2(b.x - px(3), b.y - 1), rule);
			float h = row - px(18), artW = h * .82f, x = a.x + px(10);
			thumbnail(ImVec2(x, a.y + px(9)), ImVec2(x + artW, a.y + px(9) + h),
					  app.library().thumbnail(e.path), game.boxart, game.titleImage);
			auto fg = active ? IM_COL32_WHITE : ink;
			wrappedLabel(ImVec2(x + artW + px(11), a.y + px(4)),
						 ImVec2(a.x + cols.console - px(7), b.y - px(4)), font(Face::Strong), fg,
						 game.info.title);
			float logo = px(23);
			icon(consoleIcon(system.console), ImVec2(a.x + cols.console, a.y + (row - logo) / 2), logo, fg);
			wrappedLabel(ImVec2(a.x + cols.console + logo + px(7), a.y),
						 ImVec2(a.x + cols.release - px(4), b.y), font(Face::Small), fg,
						 std::string(consoleName(system.console)) + " ·\n" + system.console.emulator);
			if (cols.showYear)
				wrappedLabel(ImVec2(a.x + cols.release, a.y), ImVec2(a.x + cols.played - px(4), b.y),
							 font(Face::Body), fg, game.info.year ? std::to_string(game.info.year) : "—");
			if (cols.showDate)
				wrappedLabel(ImVec2(a.x + cols.played, a.y), ImVec2(b.x - px(4), b.y), font(Face::Small), fg,
							 e.date);
			focusRing(a, b, px(6));
			if (ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
				ImGui::SetTooltip("%s", e.path.c_str());
			ImGui::PopID();
		}
	ImGui::PopStyleVar();
	ImGui::EndChild();
}

void LibraryBrowser::grid(App& app)
{
	ImGui::BeginChild("Cover grid", ImVec2(0, 0), 0, ImGuiWindowFlags_AlwaysVerticalScrollbar);
	float available = ImGui::GetContentRegionAvail().x, gutter = px(10);
	int cols = std::max(1, int((available + gutter) / px(135)));
	float w = (available - (cols - 1) * gutter) / cols, pad = px(7);
	float coverH = (w - 2 * pad) * 1.20f, h = coverH + px(70);
	if (scroll_) {
		ImGui::SetScrollY(std::max(0.f, (index_ / cols) * (h + gutter) - ImGui::GetWindowHeight() * .35f));
		scroll_ = false;
	}
	ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(gutter, gutter));
	ImGuiListClipper clip;
	clip.Begin((static_cast<int>(entries_.size()) + cols - 1) / cols, h + gutter);
	if (focusGame_)
		clip.IncludeItemByIndex(static_cast<int>(index_ / cols));
	while (clip.Step())
		for (int r = clip.DisplayStart; r < clip.DisplayEnd; ++r) {
			for (int col = 0; col < cols; ++col) {
				size_t i = size_t(r) * cols + col;
				if (i >= entries_.size())
					break;
				if (col)
					ImGui::SameLine();
				const auto& e = entries_[i];
				const auto& v = app.consoles()[e.console];
				auto a = ImGui::GetCursorScreenPos();
				ImGui::PushID(static_cast<int>(i));
				if (focusGame_ && i == index_)
				{
					ImGui::SetKeyboardFocusHere();
					focusGame_ = false;
				}
				bool pressed = ImGui::InvisibleButton("Select cover", ImVec2(w, h), ImGuiButtonFlags_EnableNav);
				bool hover = ImGui::IsItemHovered(), launch = hover && ImGui::IsMouseDoubleClicked(0);
				if (pressed || launch)
					select(app, i, launch);
				bool active = i == index_;
				auto b = ImGui::GetItemRectMax();
				auto* d = ImGui::GetWindowDrawList();
				d->AddRectFilled(a, b, active ? cobalt : (hover ? IM_COL32(235, 232, 225, 255) : paper), px(8));
				if (!active)
					d->AddRect(a, b, rule, px(8));
				thumbnail(ImVec2(a.x + pad, a.y + pad), ImVec2(b.x - pad, a.y + pad + coverH),
						  app.library().thumbnail(e.path), v.games[e.game].boxart,
						  v.games[e.game].titleImage);
				wrappedLabel(ImVec2(a.x + pad, a.y + coverH + 2 * pad), ImVec2(b.x - pad, b.y - pad),
							 font(Face::Strong), active ? IM_COL32_WHITE : ink, v.games[e.game].info.title);
				focusRing(a, b, px(7));
				ImGui::PopID();
			}
		}
	ImGui::PopStyleVar();
	ImGui::EndChild();
}

void LibraryBrowser::catalog(App& app)
{
	if (!initialized_) {
		sort_ = std::clamp(app.library().sortOrder(), 0, int(OrderCount) - 1);
		initialized_ = true;
	}
	std::string name;
	switch (page_) {
	case Page::All:
		name = "All games";
		break;
	case Page::Bookmarks:
		name = "Bookmarks";
		break;
	case Page::Console:
		name = consoleName(app.consoles()[console_].console);
		break;
	default:
		name = "Library";
		break;
	}
	if (header(name)) {
		dirty_ = true;
		scroll_ = true;
	}
	if (dirty_ || revision_ != app.libraryRevision)
		rebuild(app);
	gap(5);
	toolbar(app);
	gap(8);
	if (dirty_)
		rebuild(app);
	if (entries_.empty()) {
		focusGame_ = false;
		if (*query_)
			ImGui::TextWrapped("No games match your search.");
		else if (page_ == Page::Bookmarks)
			ImGui::TextWrapped("Bookmark a game beside Play to see it here.");
		else {
			ImGui::TextWrapped("Add a game folder in Settings to fill your library.");
			if (ImGui::Button("Open settings"))
				show(Page::Settings);
		}
		return;
	}
	if (app.library().gridView())
		grid(app);
	else
		list(app);
}

void LibraryBrowser::inspector(App& app)
{
	if (entries_.empty()) {
		ImGui::TextDisabled("Game details");
		return;
	}
	const auto& e = entries_[index_];
	auto& system = app.consoles()[e.console];
	selectedPath_ = e.path;
	selectedConsole_ = system.console.id;
	gameDetails(app, e.console, system.games[e.game], e.path);
}
