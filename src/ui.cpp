// SPDX-License-Identifier: GPL-2.0-or-later
// Arcadia's window: consoles on the left, the selected console's emulator
// and games on the right.
#include "ui.h"
#include "app.h"
#include <imgui.h>
#include <cstdio>
#include <cstring>

static std::string sizeText(uint64_t bytes)
{
	char buf[32];
	if (bytes >= (1ull << 30))
		snprintf(buf, sizeof(buf), "%.1f GB", bytes / double(1ull << 30));
	else
		snprintf(buf, sizeof(buf), "%.0f MB", bytes / double(1ull << 20));
	return buf;
}

static bool containsNoCase(const std::string& hay, const char *needle)
{
	if (!*needle)
		return true;
	std::string h, n(needle);
	for (char c : hay) h += (char)tolower((unsigned char)c);
	for (char& c : n) c = (char)tolower((unsigned char)c);
	return h.find(n) != std::string::npos;
}

static void emulatorPanel(App& app, size_t i)
{
	ConsoleView& v = app.consoles()[i];
	ImGui::TextDisabled("%s", v.console.description.c_str());
	ImGui::Spacing();

	const bool installed = v.installed.current.has_value();
	const bool upToDate = installed && v.latest && v.latest->tag == v.installed.current->tag;
	if (installed)
		ImGui::Text("%s %s installed", v.console.emulator.c_str(), v.installed.current->tag.c_str());
	else
		ImGui::Text("%s isn't installed", v.console.emulator.c_str());
	ImGui::SameLine();
	if (v.checking)
		ImGui::TextDisabled("  checking for updates...");
	else if (!v.checkError.empty())
		ImGui::TextColored(ImVec4(1, .6f, .3f, 1), "  couldn't check for updates");
	else if (upToDate)
		ImGui::TextDisabled("  up to date");
	else if (v.latest)
		ImGui::TextColored(ImVec4(.5f, .9f, .5f, 1), "  %s available", v.latest->tag.c_str());
	if (!v.checkError.empty() && ImGui::IsItemHovered())
		ImGui::SetTooltip("%s", v.checkError.c_str());

	ImGui::BeginDisabled(app.busy() || app.emulatorRunning());
	if (v.latest && !upToDate)
	{
		std::string label = (installed ? "Update to " : "Install ") + v.latest->tag;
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

static void gamesPanel(App& app, size_t i)
{
	ConsoleView& v = app.consoles()[i];
	static char filter[128];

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
		ImGui::Separator();
	}

	ImGui::SetNextItemWidth(260);
	ImGui::InputTextWithHint("##filter", "Search games", filter, sizeof(filter));
	ImGui::SameLine();
	ImGui::BeginDisabled(!v.installed.current || app.emulatorRunning() || app.busy());
	if (ImGui::Button("Start without a game"))
		app.play(i, nullptr);
	ImGui::EndDisabled();

	const std::string last = app.library().lastGame(v.console.id);
	if (ImGui::BeginTable("games", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY |
			ImGuiTableFlags_BordersInnerH, ImVec2(0, ImGui::GetContentRegionAvail().y)))
	{
		ImGui::TableSetupScrollFreeze(0, 1);
		ImGui::TableSetupColumn("Game", ImGuiTableColumnFlags_WidthStretch);
		ImGui::TableSetupColumn("Size", ImGuiTableColumnFlags_WidthFixed, 80);
		ImGui::TableSetupColumn("", ImGuiTableColumnFlags_WidthFixed, 60);
		ImGui::TableHeadersRow();
		for (size_t g = 0; g < v.games.size(); g++)
		{
			const Game& game = v.games[g];
			if (!containsNoCase(game.title, filter))
				continue;
			ImGui::TableNextRow();
			ImGui::PushID((int)g);
			ImGui::TableSetColumnIndex(0);
			bool isLast = paths::toUtf8(game.path) == last;
			ImGui::Selectable(game.title.c_str(), isLast, ImGuiSelectableFlags_SpanAllColumns |
					ImGuiSelectableFlags_AllowOverlap | ImGuiSelectableFlags_AllowDoubleClick);
			bool launch = ImGui::IsItemHovered() && ImGui::IsMouseDoubleClicked(0);
			if (ImGui::IsItemHovered())
				ImGui::SetTooltip("%s", paths::toUtf8(game.path).c_str());
			ImGui::TableSetColumnIndex(1);
			ImGui::TextDisabled("%s", sizeText(game.size).c_str());
			ImGui::TableSetColumnIndex(2);
			ImGui::BeginDisabled(!v.installed.current || app.emulatorRunning() || app.busy());
			launch |= ImGui::SmallButton("Play");
			ImGui::EndDisabled();
			if (launch && v.installed.current && !app.emulatorRunning() && !app.busy())
				app.play(i, &game);
			ImGui::PopID();
		}
		if (v.games.empty())
		{
			ImGui::TableNextRow();
			ImGui::TableSetColumnIndex(0);
			ImGui::TextDisabled("No games found yet. Add the folder that holds your %s games.",
					v.console.name.c_str());
		}
		ImGui::EndTable();
	}
}

void drawUi(App& app)
{
	ImGuiViewport *vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->WorkPos);
	ImGui::SetNextWindowSize(vp->WorkSize);
	ImGui::Begin("Arcadia", nullptr, ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
			ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoBringToFrontOnFocus);

	auto& consoles = app.consoles();
	const float statusHeight = ImGui::GetFrameHeightWithSpacing() * 1.4f;

	ImGui::BeginChild("consoles", ImVec2(200, -statusHeight), ImGuiChildFlags_Borders);
	ImGui::TextDisabled("CONSOLES");
	ImGui::Spacing();
	for (size_t i = 0; i < consoles.size(); i++)
	{
		const ConsoleView& v = consoles[i];
		std::string label = v.console.name + "\n" + v.console.emulator;
		if (ImGui::Selectable(label.c_str(), app.selected == (int)i, 0, ImVec2(0, ImGui::GetTextLineHeight() * 2.4f)))
			app.selected = (int)i;
	}
	if (consoles.empty())
		ImGui::TextWrapped("No console descriptions found in the consoles folder.");
	for (const auto& e : app.loadErrors())
		ImGui::TextColored(ImVec4(1, .5f, .4f, 1), "%s", e.c_str());
	ImGui::EndChild();

	ImGui::SameLine();
	ImGui::BeginChild("main", ImVec2(0, -statusHeight));
	if (!consoles.empty())
	{
		if (app.selected >= (int)consoles.size())
			app.selected = 0;
		size_t i = (size_t)app.selected;
		const ConsoleView& v = consoles[i];
		ImGui::SetWindowFontScale(1.5f);
		ImGui::Text("%s", v.console.name.c_str());
		ImGui::SetWindowFontScale(1.0f);
		ImGui::SameLine();
		ImGui::TextDisabled("  %s", v.console.emulator.c_str());
		emulatorPanel(app, i);
		ImGui::Separator();
		gamesPanel(app, i);
	}
	ImGui::EndChild();

	ImGui::Separator();
	if (app.busy() && !app.jobStep().empty())
	{
		ImGui::ProgressBar(app.jobFraction(), ImVec2(260, 0));
		ImGui::SameLine();
		ImGui::TextUnformatted(app.jobStep().c_str());
		ImGui::SameLine();
		if (ImGui::SmallButton("Cancel"))
			app.cancelJob();
	}
	else if (app.emulatorRunning())
		ImGui::Text("%s is running. Arcadia will come back when it closes.", app.runningName().c_str());
	else
		ImGui::TextUnformatted(app.message().c_str());
	ImGui::SameLine(ImGui::GetWindowWidth() - 110);
	ImGui::TextDisabled("Arcadia %s", ARCADIA_VERSION);

	ImGui::End();
}
