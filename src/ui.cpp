// SPDX-License-Identifier: GPL-2.0-or-later
// Modified by Arcadia contributors on 2026-12-18 for product settings and credits.
#include "ui.h"
#include "browser.h"
#include "emulator-settings.h"
#include <SDL.h>
#include <algorithm>

using namespace desk;

static void emulatorPanel(App& app, size_t i)
{
	ConsoleView& v = app.consoles()[i];
	ImGui::TextDisabled("%s", v.console.description.c_str());
	ImGui::Spacing();

	const bool installed = v.installed.current.has_value();
	const bool upToDate = installed && v.latest && sameBuild(*v.installed.current, *v.latest);
	if (installed) {
		const bool avx2 = !v.console.packageAvx2.empty() && v.installed.current->package == v.console.packageAvx2;
		ImGui::Text("%s %s%s installed", v.console.emulator.c_str(), v.installed.current->tag.c_str(),
				avx2 ? " (AVX2 build)" : "");
	}
	else
		ImGui::Text("%s isn't installed", v.console.emulator.c_str());
	ImGui::SameLine();
	if (v.checking)
		ImGui::TextDisabled("  checking for updates...");
	else if (!v.checkError.empty())
		ImGui::TextColored(ImVec4(.62f, .24f, .09f, 1), "  couldn't check for updates");
	else if (upToDate)
		ImGui::TextDisabled("  up to date");
	else if (v.latest)
		ImGui::TextColored(ImVec4(.1f, .4f, .23f, 1), "  %s available", v.latest->tag.c_str());
	if (!v.checkError.empty() && ImGui::IsItemHovered())
		ImGui::SetTooltip("%s", v.checkError.c_str());

	ImGui::BeginDisabled(app.busy() || app.emulatorRunning());
	if (v.latest && !upToDate)
	{
		std::string label = (installed ? "Update to " : "Install ") + v.latest->tag;
		if (!v.console.packageAvx2.empty() && v.latest->package == v.console.packageAvx2)
			label += " (AVX2 build)";
		if (ImGui::Button(label.c_str()))
			app.install(i);
		ImGui::SameLine();
	}
	if (ImGui::Button("Check for updates"))
		app.checkForUpdates(i);
	if (v.installed.previous)
	{
		ImGui::SameLine();
		std::string label = "Go back to " + v.installed.previous->tag;
		if (ImGui::Button(label.c_str()))
			app.rollBack(i);
	}
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Open logs"))
		app.openLogs(i);

	if (v.lastSession.known)
		ImGui::TextDisabled("%s %s: %s", v.console.emulator.c_str(), v.lastSession.version.c_str(),
				v.lastSession.summary.c_str());
}

static void foldersPanel(App& app, size_t i)
{
	ConsoleView& v = app.consoles()[i];
	if (ImGui::CollapsingHeader("Game folders", v.games.empty() ? ImGuiTreeNodeFlags_DefaultOpen : 0))
	{
		const auto& folders = app.library().folders(v.console.id);
		int remove = -1;
		for (size_t f = 0; f < folders.size(); f++)
		{
			ImGui::PushID((int)f);
			if (ImGui::SmallButton("Remove"))
				remove = (int)f;
			ImGui::PopID();
			ImGui::SameLine();
			ImGui::TextUnformatted(folders[f].c_str());
		}
		if (remove >= 0)
		{
			app.library().removeFolder(v.console.id, (size_t)remove);
			app.rescan(i);
		}
		if (ImGui::Button("Add folder..."))
			app.addFolder(i, App::pickFolder());
		ImGui::SameLine();
		static char typed[1024];
		ImGui::SetNextItemWidth(320);
		ImGui::InputTextWithHint("##typed", "or paste a folder path", typed, sizeof(typed));
		ImGui::SameLine();
		if (ImGui::Button("Add") && typed[0])
		{
			app.addFolder(i, typed);
			typed[0] = '\0';
		}
		ImGui::SameLine();
		if (ImGui::Button("Rescan"))
			app.rescan(i);
		std::string kinds;
		for (const auto& e : v.console.extensions)
			kinds += (kinds.empty() ? "" : ", ") + e;
		ImGui::TextDisabled("Looks for %s files, two folder levels deep.", kinds.c_str());
		if (!v.console.thumbnails.empty()) {
			bool download = app.library().downloadCovers();
			if (ImGui::Checkbox("Download box art from libretro-thumbnails", &download)) {
				app.library().setDownloadCovers(download);
				if (download)
					for (size_t c = 0; c < app.consoles().size(); c++)
						app.rescan(c);
			}
			ImGui::TextDisabled("Covers for the games in your folders, fetched after each scan. Games with no match keep their own title image.");
		}
		ImGui::Separator();
	}

}

static bool navigation(const char* id,Icon glyph,const std::string& name,bool active,bool compact)
{
	float w=ImGui::GetContentRegionAvail().x, h=px(44), size=px(25);
	auto a=ImGui::GetCursorScreenPos();
	bool pressed=ImGui::InvisibleButton(id,ImVec2(w,h),ImGuiButtonFlags_EnableNav);
	auto b = ImGui::GetItemRectMax();
	bool hover = ImGui::IsItemHovered();
	auto* d = ImGui::GetWindowDrawList();
	if (active || hover)
		d->AddRectFilled(a, b, active ? cobalt : IM_COL32(237, 234, 229, 255), px(7));
	auto fg = active ? IM_COL32_WHITE : ink;
	icon(glyph, ImVec2(a.x + (compact ? (w - size) / 2 : px(13)), a.y + (h - size) / 2), size, fg);
	if (!compact) {
		float x = a.x + px(52);
		auto* f = font(active ? Face::Strong : Face::Body);
		float available = b.x - x - px(4);
		float textW = f->CalcTextSizeA(displaySize(f), FLT_MAX, 0, name.c_str()).x;
		float fs = std::min(displaySize(f), displaySize(f) * available / std::max(textW, 1.f));
		fs = std::max(fs, displaySize(font(Face::Small)));
		d->PushClipRect(ImVec2(x, a.y), b, true);
		d->AddText(f, fs, ImVec2(x, a.y + (h - fs) / 2), fg, name.c_str());
		d->PopClipRect();
	}
	focusRing(a, b, px(6));
	if (compact && ImGui::IsItemHovered())
		ImGui::SetTooltip("%s", name.c_str());
	return pressed;
}

static void sidebar(App& app, LibraryBrowser& browser, bool compact)
{
	auto p = ImGui::GetCursorScreenPos();
	float w = ImGui::GetContentRegionAvail().x;
	icon(Icon::Brand, ImVec2(p.x + (compact ? (w - px(36)) / 2 : px(5)), p.y), px(36), cobalt);
	if (!compact) {
		auto* f = font(Face::Wordmark);
		ImGui::GetWindowDrawList()->AddText(f, displaySize(f), ImVec2(p.x + px(50), p.y - px(1)), ink,
											"ARCADIA");
	}
	ImGui::Dummy(ImVec2(w, px(42)));
	gap(8);
	line(ink);
	gap(9);
	if (navigation("Library", Icon::Book, "Library", browser.page() == Page::Library, compact))
		browser.show(Page::Library);
	if (navigation("All games", Icon::AllGames, "All games", browser.page() == Page::All, compact))
		browser.show(Page::All);
	if (app.library().hasBookmarks() || browser.page() == Page::Bookmarks) {
		if (navigation("Bookmarks", Icon::Bookmark, "Bookmarks", browser.page() == Page::Bookmarks, compact))
			browser.show(Page::Bookmarks);
	}
	for (size_t n = app.consoles().size(); n > 0; --n) {
		size_t i = n - 1;
		const auto& c = app.consoles()[i].console;
		if (navigation(c.id.c_str(), consoleIcon(c), std::string(consoleName(c)) + " · " + c.emulator,
					   browser.page() == Page::Console && browser.console() == i, compact))
			browser.show(Page::Console, i);
	}
	gap(7);
	line(ink);
	gap(7);
	if (navigation("Settings", Icon::Settings, "Settings", browser.page() == Page::Settings, compact))
		browser.show(Page::Settings);
	for (const auto& error : app.loadErrors())
		ImGui::TextWrapped("%s", error.c_str());

	// Keep the launcher's own updater reachable without filling the navigation
	// with status text. Reserve space for replies when the check is used.
	float footer = px(compact ? 44 : 77);
	if (!compact && !app.launcherUpdateStatus.empty())
		footer += ImGui::CalcTextSize(app.launcherUpdateStatus.c_str(), nullptr, false, w).y + px(8);
	ImGui::SetCursorPosY(std::max(ImGui::GetCursorPosY() + px(12), ImGui::GetWindowHeight() - footer - px(12)));
	if (!compact) {
		ImGui::PushFont(font(Face::Small));
		ImGui::TextDisabled("Arcadia %s", ARCADIA_VERSION);
		ImGui::PopFont();
	}
	ImGui::BeginDisabled(app.busy() || app.emulatorRunning());
	if (button("Check for updates", Icon::Update, compact ? nullptr : "Check for updates", ImVec2(w, px(34)),
			   Surface::Outline, "Check for Arcadia updates"))
		app.checkLauncherUpdate();
	ImGui::EndDisabled();
	if (!app.launcherUpdateStatus.empty()) {
		if (compact) {
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", app.launcherUpdateStatus.c_str());
		} else
			text(Face::Small, app.launcherUpdateStatus);
	}

}

static void settings(App& app)
{
	text(Face::Heading, "Settings");
	gap(7);
	line(ink);
	gap(6);
	if (ImGui::BeginTabBar("Systems")) {
		for (size_t i = 0; i < app.consoles().size(); ++i) {
			auto& v = app.consoles()[i];
			if (!ImGui::BeginTabItem(consoleName(v.console)))
				continue;
			ImGui::PushID(v.console.id.c_str());
			emulatorPanel(app, i);
#ifdef _WIN32
			bool enabled = app.library().powerOn(v.console.id);
			if (ImGui::Checkbox("Play Power On animation before games", &enabled))
				app.library().setPowerOn(v.console.id, enabled);
#endif
			ImGui::Separator();
			ImGui::BeginDisabled(app.emulatorRunning());
			emulatorSettings(v.console, &app, i);
			ImGui::EndDisabled();
			// Reality and Scarab have no settings window of their own: all of it is
			// edited here (or in their game menu), and they have nothing to show
			// without a game.
			const bool settingsInArcadia = v.console.id == "n64" || v.console.id == "ps1";
#ifdef _WIN32
			if (!settingsInArcadia) {
				ImGui::SeparatorText("Controllers and emulator-specific settings");
				ImGui::BeginDisabled(!canPlay(app, v));
				if (ImGui::Button(("Open " + v.console.emulator + " settings").c_str()))
					app.play(i, nullptr, true);
				ImGui::EndDisabled();
			}
#endif
			foldersPanel(app, i);
			if (!settingsInArcadia) {
				ImGui::BeginDisabled(!canPlay(app, v));
				if (ImGui::Button("Start without a game"))
					app.play(i, nullptr);
				ImGui::EndDisabled();
			}
			ImGui::PopID();
			ImGui::EndTabItem();
		}
		if (ImGui::BeginTabItem("Credits")) {
			ImGui::SeparatorText("Arcadia");
			ImGui::TextWrapped("Arcadia %s is free software under GPL-2.0 or later. See LICENSE.txt for terms and warranty information.", ARCADIA_VERSION);
			ImGui::SeparatorText("Emulators and contributors");
			ImGui::TextWrapped("Coppermine is based on xemu and QEMU.");
			ImGui::TextWrapped("Holly is based on Flycast by flyinghead and contributors, and on reicast.");
			ImGui::TextWrapped("Titan is based on Ymir by StrikerX3 and contributors.");
			ImGui::TextWrapped("Gekko and Broadway are based on Dolphin by the Dolphin Team.");
			ImGui::TextWrapped("Reality uses Mupen64Plus, ParaLLEl-RDP and cxd4.");
			ImGui::TextWrapped("Scarab uses Beetle PSX HW (Mednafen) and a BIOS based on OpenBIOS from PCSX-Redux.");
			ImGui::SeparatorText("Box art");
			ImGui::TextWrapped("Optional artwork comes from libretro-thumbnails. Artwork belongs to the respective rights holders.");
			ImGui::EndTabItem();
		}
		ImGui::EndTabBar();
	}
}

static void beginPane(const char* id, ImVec2 size, float side, float top)
{
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(px(side), px(top)));
	ImGui::BeginChild(id, size, ImGuiChildFlags_AlwaysUseWindowPadding);
	ImGui::PopStyleVar();
}

void drawUi(App& app, bool returnedToLibrary)
{
	pruneThumbnails();
	static LibraryBrowser browser;
	if (returnedToLibrary && browser.page() != Page::Settings)
		browser.restoreGameFocus();
	auto* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->WorkPos);
	ImGui::SetNextWindowSize(vp->WorkSize);
	ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
	ImGui::Begin("Arcadia", nullptr,
				 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoSavedSettings |
					 ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse);
	ImGui::PopStyleVar();
	const bool progress = app.busy() && !app.jobStep().empty();
	const auto message = app.message();
	float h = vp->WorkSize.y - (progress || !message.empty() ? px(46) : 0);
	float w = vp->WorkSize.x;
	bool compact = w < px(1090);
	float rail = compact ? px(65) : w * .188f;
	float catalogWidth = compact ? (w - rail) * .59f : w * .477f;
	auto p = ImGui::GetCursorScreenPos();
	beginPane("Sidebar", ImVec2(rail, h), compact ? 6 : 12, 22);
	sidebar(app, browser, compact);
	ImGui::EndChild();
	ImGui::SameLine(0, 0);
	if (browser.page() == Page::Settings) {
		beginPane("System settings", ImVec2(w - rail, h), 24, 22);
		settings(app);
		ImGui::EndChild();
	} else {
		beginPane("Catalog", ImVec2(catalogWidth, h), compact ? 14 : 21, 20);
		browser.catalog(app);
		ImGui::EndChild();
		ImGui::SameLine(0, 0);
		beginPane("Inspector", ImVec2(0, h), compact ? 12 : 17, 27);
		browser.inspector(app);
		ImGui::EndChild();
		ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + rail + catalogWidth, p.y + px(24)),
											ImVec2(p.x + rail + catalogWidth, p.y + h - px(13)), rule);
	}
	ImGui::GetWindowDrawList()->AddLine(ImVec2(p.x + rail, p.y), ImVec2(p.x + rail, p.y + h), rule);
	if (progress || !message.empty()) {
		ImGui::SetCursorPos(ImVec2(px(12), h + px(4)));
		if (progress) {
			ImGui::ProgressBar(app.jobFraction(), ImVec2(px(170), 0));
			ImGui::SameLine();
			if (ImGui::SmallButton("Cancel"))
				app.cancelJob();
			ImGui::SameLine();
			ImGui::TextUnformatted(app.jobStep().c_str());
		} else
			ImGui::TextWrapped("%s", message.c_str());
	}
	ImGui::End();
}
