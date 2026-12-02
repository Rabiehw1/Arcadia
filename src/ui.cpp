// SPDX-License-Identifier: GPL-2.0-or-later
// Library Desk: console navigation, a shared catalog and selected-game details.
#include "ui.h"
#include "artwork.h"
#include <algorithm>
#include <cctype>
#include "app.h"
#include <imgui.h>
#include <SDL.h>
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
		ImGui::Separator();
	}

}

struct Entry {
	size_t console, game;
	std::string key;
};

static bool playable(const App& app, const ConsoleView& v)
{
	return v.installed.current && !app.busy() && !app.emulatorRunning();
}

static void heading(const char* text, float scale)
{
	ImGui::SetWindowFontScale(scale);
	ImGui::TextWrapped("%s", text);
	ImGui::SetWindowFontScale(1);
}

static ImFont* face(int slot)
{
	auto& fonts = ImGui::GetIO().Fonts->Fonts;
	return fonts[slot < fonts.Size ? slot : 0];
}

static const ImVec4 cobalt(.025f,.105f,.66f,1);
static std::string displayTitle(const Game& game)
{
	auto pos = game.title.find(" (");
	if (pos == std::string::npos) return game.title;
	auto end = game.title.rfind(')');
	return game.title.substr(0,pos) + (end != std::string::npos ? game.title.substr(end+1) : "");
}

static const char* consoleName(const Console& c)
{
	return c.id=="xbox" ? "Original Xbox" : c.name.c_str();
}

static void title(const std::string& text, int slot)
{
	ImGui::PushFont(face(slot));
	ImGui::TextWrapped("%s",text.c_str());
	ImGui::PopFont();
}

static void placeholder(ImVec2 a, ImVec2 b, bool thumbnail)
{
	static Artwork small, large;
	static bool initialized = false;
	if (!initialized) {
		auto assets = paths::exeDir() / "assets";
		small.load(assets / "thumbnail-placeholder.png");
		large.load(assets / "detail-placeholder.png");
		initialized = true;
	}
	auto& image = thumbnail ? small : large;
	auto* draw = ImGui::GetWindowDrawList();
	if (image.texture) draw->AddImageRounded(image.texture,a,b,ImVec2(0,0),ImVec2(1,1),IM_COL32_WHITE,4);
	else draw->AddRectFilled(a,b,IM_COL32(23,44,115,255),4);
}

struct ThumbnailTexture {
	Artwork image;
	int lastFrame = -1;
};

static std::map<std::string, ThumbnailTexture> thumbnails;

static void drawThumbnail(ImVec2 a, ImVec2 b, const std::string& path)
{
	if (!path.empty()) {
		auto& cached = thumbnails[path];
		if (cached.lastFrame < 0) cached.image.load(paths::fromUtf8(path), 256);
		cached.lastFrame = ImGui::GetFrameCount();
		const auto& image = cached.image;
		if (image.texture) {
			float ratio = (b.x-a.x)/(b.y-a.y);
			float source = float(image.width)/image.height;
			float x = .5f*std::min(1.f,ratio/source);
			float y = .5f*std::min(1.f,source/ratio);
			ImGui::GetWindowDrawList()->AddImageRounded(image.texture,a,b,
					ImVec2(.5f-x,.5f-y),ImVec2(.5f+x,.5f+y),IM_COL32_WHITE,4);
			return;
		}
	}
	placeholder(a,b,true);
}

static bool nav(const char* icon,const std::string& label,bool active,float u)
{
	ImVec2 p=ImGui::GetCursorScreenPos();
	bool clicked=ImGui::Selectable(("##"+label).c_str(),false,0,ImVec2(0,2.5f*u));
	auto* d=ImGui::GetWindowDrawList();
	if (active) d->AddRectFilled(p,ImVec2(p.x+ImGui::GetContentRegionAvail().x,p.y+2.5f*u),ImGui::GetColorU32(cobalt),5);
	auto color=active?IM_COL32_WHITE:IM_COL32(20,20,24,255);
	d->AddText(face(1),u,ImVec2(p.x+.6f*u,p.y+.67f*u),color,icon);
	d->AddText(face(active?1:0),u,ImVec2(p.x+2.4f*u,p.y+.67f*u),color,label.c_str());
	return clicked;
}

static void detail(App& app, const Entry& e)
{
	auto& v = app.consoles()[e.console];
	const auto& game = v.games[e.game];
	static Artwork art;
	static std::string loadedGame, loadedCover, loadedConsole;
	static unsigned revision;
	auto assigned = app.library().cover(e.key);
	if (loadedGame != e.key || loadedConsole != v.console.id || loadedCover != assigned || revision != app.libraryRevision) {
		loadedGame = e.key;
		loadedConsole = v.console.id;
		loadedCover = assigned;
		revision = app.libraryRevision;
		art.load(paths::fromUtf8(assigned));
		if (!art.texture) {
			for (auto suffix : {".cover.jpg", ".cover.png", ".cover.jpeg", ".cover.bmp"}) {
				auto sidecar = game.path;
				sidecar.replace_extension(suffix);
				std::error_code ec;
				if (fs::is_regular_file(sidecar, ec)) art.load(sidecar);
				if (art.texture) break;
			}
		}
	}
	float w = ImGui::GetContentRegionAvail().x;
	float h = w*.60f;
	ImVec2 p = ImGui::GetCursorScreenPos(), end(p.x+w,p.y+h);
	auto* d = ImGui::GetWindowDrawList();
	if (art.texture) {
		float fit=std::min(w/art.width,h/art.height);
		ImVec2 a(p.x+(w-fit*art.width)/2,p.y+(h-fit*art.height)/2);
		d->AddImage(art.texture,a,ImVec2(a.x+fit*art.width,a.y+fit*art.height));
	} else placeholder(p,end,false);
	ImGui::Dummy(ImVec2(w,h));
	title(displayTitle(game),2);
	ImGui::Text("%s  ·  %s",consoleName(v.console),v.console.emulator.c_str());
	ImGui::Spacing();
	ImGui::BeginDisabled(!playable(app,v));
	ImGui::PushStyleColor(ImGuiCol_Button, cobalt);
	ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1,1,1,1));
	if (ImGui::Button("Play",ImVec2(w-ImGui::GetFontSize()*5.0f,ImGui::GetFontSize()*2.6f))) app.play(e.console,&game);
	ImGui::PopStyleColor(2);
	ImGui::EndDisabled();
	ImGui::SameLine();
	if (ImGui::Button("Images",ImVec2(-1,ImGui::GetFontSize()*2.6f))) ImGui::OpenPopup("Artwork");
	if (ImGui::BeginPopup("Artwork")) {
		if (ImGui::MenuItem("Choose library thumbnail...")) {
			auto image = pickCover();
			if (!image.empty()) {
				app.library().setThumbnail(e.key,image);
				auto it = thumbnails.find(image);
				if (it != thumbnails.end()) it->second.lastFrame = -1;
			}
		}
		if (ImGui::MenuItem("Choose detail image...")) {
			auto image = pickCover();
			if (!image.empty()) { app.library().setCover(e.key,image); loadedGame.clear(); }
		}
		if (ImGui::MenuItem("Reset thumbnail",nullptr,false,!app.library().thumbnail(e.key).empty()))
			app.library().setThumbnail(e.key,{});
		if (ImGui::MenuItem("Reset detail image",nullptr,false,!assigned.empty()))
			app.library().setCover(e.key,{});
		ImGui::EndPopup();
	}
	if (!v.installed.current) ImGui::TextWrapped("Install %s in Settings to play.",v.console.emulator.c_str());
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::TextDisabled("Console"); ImGui::SameLine(w*.38f); ImGui::TextUnformatted(consoleName(v.console));
	ImGui::TextDisabled("Emulator"); ImGui::SameLine(w*.38f); ImGui::TextUnformatted(v.console.emulator.c_str());
	ImGui::TextDisabled("Disc size"); ImGui::SameLine(w*.38f); ImGui::TextUnformatted(sizeText(game.size).c_str());
	ImGui::Separator(); ImGui::TextWrapped("%s",e.key.c_str());
}

void drawUi(App& app)
{
	for (auto it = thumbnails.begin(); it != thumbnails.end();) {
		if (it->second.lastFrame < ImGui::GetFrameCount()-1) {
			it->second.image.clear();
			it = thumbnails.erase(it);
		} else ++it;
	}
	auto* vp = ImGui::GetMainViewport();
	ImGui::SetNextWindowPos(vp->WorkPos);
	ImGui::SetNextWindowSize(vp->WorkSize);
	ImGui::Begin("Arcadia",nullptr,ImGuiWindowFlags_NoDecoration|ImGuiWindowFlags_NoSavedSettings);
	const float unit = ImGui::GetFontSize();
	const float statusHeight = ImGui::GetFrameHeightWithSpacing()*1.35f;
	auto& consoles = app.consoles();
	static int scope = -1;
	static bool settings = false;
	static char query[160]{};
	static std::vector<Entry> entries;
	static unsigned revision = ~0u;
	static bool byConsole = false, descending = false, sortChanged = false;
	static std::string selected, selectedConsole;
	bool refresh = revision != app.libraryRevision || sortChanged;
	sortChanged = false;
	auto rail=vp->WorkSize.x*.18f;
	ImGui::BeginChild("navigation",ImVec2(rail,-statusHeight),ImGuiChildFlags_AlwaysUseWindowPadding);
	auto p=ImGui::GetCursorScreenPos();
	auto* draw=ImGui::GetWindowDrawList();
	draw->PathArcTo(ImVec2(p.x+unit,p.y+unit*1.55f),unit*.76f,3.14159f,6.28318f,32);
	draw->PathStroke(ImGui::GetColorU32(cobalt),0,unit*.38f);
	ImGui::Indent(2.4f*unit); title("ARCADIA",2); ImGui::Unindent(2.4f*unit);
	ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
	if (nav("L","Library",!settings && scope<0,unit) || nav("#","All games",false,unit)) {scope=-1;settings=false;refresh=true;}
	for (int i=(int)consoles.size()-1;i>=0;--i) {
		auto& c=consoles[i].console;
		if (nav(c.id=="xbox"?"X":"O",std::string(consoleName(c))+" · "+c.emulator,scope==i && !settings,unit*.91f)) {
			scope=i;settings=false;refresh=true;
		}
	}
	ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
	if(nav("+","Settings",settings,unit)) settings=true;
	ImGui::Spacing();
	ImGui::Separator();
	ImGui::TextDisabled("Arcadia %s", ARCADIA_VERSION);
	ImGui::BeginDisabled(app.busy());
	if (ImGui::Button("Check for updates", ImVec2(-1, 0))) app.checkLauncherUpdate();
	ImGui::EndDisabled();
	if (!app.launcherUpdateStatus.empty()) ImGui::TextWrapped("%s", app.launcherUpdateStatus.c_str());
	if (!app.launcherDownloadUrl.empty() && ImGui::Button("Download update", ImVec2(-1, 0))) {
		if (SDL_OpenURL(app.launcherDownloadUrl.c_str()) != 0)
			app.launcherUpdateStatus = "Could not open the download: " + std::string(SDL_GetError());
		else
			app.launcherUpdateStatus = "Close Arcadia and extract the downloaded ZIP into your Arcadia folder.";
	}
	for (const auto& error:app.loadErrors()) ImGui::TextWrapped("%s",error.c_str());
	ImGui::EndChild();
	ImGui::SameLine();
	if (settings) {
		ImGui::BeginChild("settings",ImVec2(0,-statusHeight),ImGuiChildFlags_AlwaysUseWindowPadding);
		heading("Settings",1.6f);
		if (ImGui::BeginTabBar("Systems")) {
			for (size_t i=0;i<consoles.size();++i) {
				auto& v=consoles[i];
				if (!ImGui::BeginTabItem(v.console.name.c_str())) continue;
				ImGui::PushID(v.console.id.c_str());
				emulatorPanel(app,i);
				ImGui::Separator();
				foldersPanel(app,i);
				ImGui::BeginDisabled(!playable(app,v));
				if (ImGui::Button("Start without a game")) app.play(i,nullptr);
				ImGui::EndDisabled();
				ImGui::PopID();
				ImGui::EndTabItem();
			}
			ImGui::EndTabBar();
		}
		ImGui::EndChild();
	} else {
		float available=ImGui::GetContentRegionAvail().x;
		ImGui::BeginChild("catalog",ImVec2(available*.59f,-statusHeight),ImGuiChildFlags_AlwaysUseWindowPadding);
		title(scope<0?"Library":consoleName(consoles[scope].console),3);
		ImGui::TextDisabled("Your multi-console game collection");
		ImGui::Spacing(); ImGui::Separator(); ImGui::Spacing();
		ImGui::SetNextItemWidth(ImGui::GetContentRegionAvail().x*.55f);
		refresh |= ImGui::InputTextWithHint("##search","Search games",query,sizeof(query));
		if (refresh) {
			revision=app.libraryRevision;
			entries.clear();
			for (size_t i=0;i<consoles.size();++i) {
				if (scope>=0 && scope!=(int)i) continue;
				for (size_t j=0;j<consoles[i].games.size();++j) {
					const auto& game=consoles[i].games[j];
					if (containsNoCase(game.title,query)) entries.push_back({i,j,paths::toUtf8(game.path)});
				}
			}
			std::stable_sort(entries.begin(),entries.end(),[&](const Entry& a,const Entry& b){
				int order = byConsole ? SDL_strcasecmp(consoles[a.console].console.name.c_str(),
						consoles[b.console].console.name.c_str()) : 0;
				if (!order) order = SDL_strcasecmp(consoles[a.console].games[a.game].title.c_str(),
						consoles[b.console].games[b.game].title.c_str());
				return descending ? order > 0 : order < 0;
			});
		}
		static size_t index=0;
		if (refresh && !entries.empty()) {
			auto it=std::find_if(entries.begin(),entries.end(),[&](const Entry& e){
				return e.key==selected && consoles[e.console].console.id==selectedConsole;
			});
			index=it==entries.end()?0:size_t(it-entries.begin());
		}
		ImGui::SameLine(); ImGui::TextDisabled("%zu games",entries.size());
		ImGui::Spacing();
		if (entries.empty()) {
			ImGui::TextWrapped(*query?"No games match your search.":"Add a game folder in Settings to fill your library.");
			if (!*query && ImGui::Button("Open settings")) settings=true;
		} else if (ImGui::BeginTable("titles",3,ImGuiTableFlags_ScrollY|ImGuiTableFlags_BordersInnerH|ImGuiTableFlags_Sortable)) {
			ImGui::TableSetupScrollFreeze(0,1);
			ImGui::TableSetupColumn("Title",ImGuiTableColumnFlags_WidthStretch);
			ImGui::TableSetupColumn("Console",ImGuiTableColumnFlags_WidthFixed,unit*7);
			ImGui::TableSetupColumn("Size",ImGuiTableColumnFlags_WidthFixed|ImGuiTableColumnFlags_NoSort,unit*3.8f);
			ImGui::TableHeadersRow();
			if (auto* sort = ImGui::TableGetSortSpecs(); sort && sort->SpecsDirty && sort->SpecsCount) {
				byConsole = sort->Specs[0].ColumnIndex == 1;
				descending = sort->Specs[0].SortDirection == ImGuiSortDirection_Descending;
				sortChanged = true;
				sort->SpecsDirty = false;
			}
			ImGuiListClipper clip;
			clip.Begin((int)entries.size());
			while (clip.Step()) for (int n=clip.DisplayStart;n<clip.DisplayEnd;++n) {
				const auto& e=entries[n];
				auto& v=consoles[e.console];
				const auto& game=v.games[e.game];
				ImGui::TableNextRow();
				ImGui::TableSetColumnIndex(0);
				ImGui::PushID(n);
				bool active = index == (size_t)n;
				if (active) {
					ImGui::PushStyleColor(ImGuiCol_Header, cobalt);
					ImGui::PushStyleColor(ImGuiCol_HeaderHovered, ImVec4(.17f,.30f,.77f,1));
					ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(1,1,1,1));
				}
				auto pos=ImGui::GetCursorScreenPos();
				float row=unit*4.6f;
				if (ImGui::Selectable("##game",index==(size_t)n,
						ImGuiSelectableFlags_SpanAllColumns|ImGuiSelectableFlags_AllowDoubleClick,ImVec2(0,row))) {
					index=n;
					if (ImGui::IsMouseDoubleClicked(0) && playable(app,v)) app.play(e.console,&game);
				}
				if (ImGui::IsItemHovered()) ImGui::SetTooltip("%s",e.key.c_str());
				ImGui::PopID();
				auto d=ImGui::GetWindowDrawList();
				float thumb=row*.70f;
				drawThumbnail(ImVec2(pos.x+4,pos.y+3),ImVec2(pos.x+thumb,pos.y+row-3),
						app.library().thumbnail(e.key));
				float x=pos.x+thumb+unit*.6f;
				float wrap=std::max(unit*3, ImGui::GetContentRegionAvail().x-thumb-unit);
				auto name=displayTitle(game);
				d->PushClipRect(ImVec2(x,pos.y),ImVec2(x+wrap,pos.y+row),true);
				d->AddText(face(1),unit,ImVec2(x,pos.y+row*.32f),ImGui::GetColorU32(ImGuiCol_Text),name.c_str(),nullptr,wrap);
				d->PopClipRect();
				ImGui::TableSetColumnIndex(1);
				ImGui::SetCursorPosY(ImGui::GetCursorPosY()+unit);

				ImGui::Text("%s\n%s",consoleName(v.console),v.console.emulator.c_str());
				ImGui::TableSetColumnIndex(2); ImGui::SetCursorPosY(ImGui::GetCursorPosY()+unit*1.5f); ImGui::TextUnformatted(sizeText(game.size).c_str());
				if (active) ImGui::PopStyleColor(3);
			}
			ImGui::EndTable();
		}
		ImGui::EndChild();
		ImGui::SameLine();
		ImGui::BeginChild("inspector",ImVec2(0,-statusHeight),ImGuiChildFlags_AlwaysUseWindowPadding);
		if (!entries.empty()) {
			const auto& e=entries[index];
			selected=e.key;
			selectedConsole=consoles[e.console].console.id;
			detail(app,e);
		} else ImGui::TextDisabled("Game details");
		ImGui::EndChild();
	}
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
