// SPDX-License-Identifier: GPL-2.0-or-later
#include "desk.h"
#include "artwork.h"
#include <algorithm>

namespace desk
{

struct ThumbnailTexture {
	Artwork image;
	int lastFrame = -1;
};
static std::map<std::string, ThumbnailTexture> thumbnails;

void pruneThumbnails()
{
	for (auto it = thumbnails.begin(); it != thumbnails.end();) {
		if (it->second.lastFrame < ImGui::GetFrameCount() - 1) {
			it->second.image.clear();
			it = thumbnails.erase(it);
		} else
			++it;
	}
}

// Preserve the artwork's proportions. Portraits chosen for the landscape
// inspector fit in full; landscape artwork and thumbnails fill their frame.
// Images are always shown whole: nothing is cropped. Portrait slots (list
// and grid) centre the image. The landscape details box is filled when the
// image nearly matches it; otherwise the image sits over a dimmed, enlarged
// copy of itself, so there are no plain bars.
static void image(const Artwork& art, ImVec2 a, ImVec2 b, bool portraitSlot)
{
	const float radius = px(5);
	auto* d = ImGui::GetWindowDrawList();
	if (!art.texture || art.width <= 0 || art.height <= 0) {
		d->AddRectFilled(a, b, IM_COL32(23, 44, 115, 255), radius);
		return;
	}
	const float w = b.x - a.x, h = b.y - a.y, aspect = float(art.width) / art.height, slot = w / h;
	auto contain = [&] {
		float iw = w, ih = w / aspect;
		if (ih > h)
			ih = h, iw = h * aspect;
		const ImVec2 p(a.x + (w - iw) / 2, a.y + (h - ih) / 2);
		d->AddImageRounded(art.texture, p, ImVec2(p.x + iw, p.y + ih), ImVec2(0, 0), ImVec2(1, 1),
			IM_COL32_WHITE, radius);
	};
	// Fraction of the image a cover-fill would cut away.
	const float cut = 1 - std::min(aspect, slot) / std::max(aspect, slot);
	if (portraitSlot) {
		contain();
		return;
	}
	float u = .5f, v = .5f;
	if (aspect > slot) u *= slot / aspect;
	else v *= aspect / slot;
	if (cut <= .04f) {
		d->AddImageRounded(art.texture, a, b, ImVec2(.5f - u, .5f - v), ImVec2(.5f + u, .5f + v), IM_COL32_WHITE,
			radius);
		return;
	}
	// Backdrop: the middle of the image, enlarged and dimmed
	d->AddImageRounded(art.texture, a, b, ImVec2(.5f - u * .6f, .5f - v * .6f), ImVec2(.5f + u * .6f, .5f + v * .6f),
		IM_COL32(70, 70, 70, 255), radius);
	contain();
}

static const Artwork& placeholder(bool portrait)
{
	static Artwork cover, landscape;
	static bool loaded = false;
	if (!loaded) {
		auto dir = paths::exeDir() / "assets";
		cover.load(dir / "thumbnail-placeholder.png");
		landscape.load(dir / "detail-placeholder.png");
		loaded = true;
	}
	return portrait ? cover : landscape;
}

static const Artwork& cachedImage(const std::string& path)
{
	auto& cached = thumbnails[path];
	if (cached.lastFrame < 0)
		cached.image.load(paths::fromUtf8(path), 384);
	cached.lastFrame = ImGui::GetFrameCount();
	return cached.image;
}

// Title images are small and square: show them whole on a dark card.
static void titleCard(const Artwork& art, ImVec2 a, ImVec2 b)
{
	auto* d = ImGui::GetWindowDrawList();
	const float radius = px(5);
	d->AddRectFilled(a, b, IM_COL32(18, 20, 24, 255), radius);
	const float w = b.x - a.x, h = b.y - a.y;
	const float side = std::min(w, h) * .9f;
	ImVec2 p(a.x + (w - side) / 2, a.y + (h - side) / 2);
	d->AddImage(art.texture, p, ImVec2(p.x + side, p.y + side));
}

void thumbnail(ImVec2 a, ImVec2 b, const std::string& path, const std::string& boxart, const std::string& titleImage)
{
	for (const auto* art : { &path, &boxart }) {
		if (art->empty())
			continue;
		const Artwork& loaded = cachedImage(*art);
		if (loaded.texture) {
			image(loaded, a, b, true);
			return;
		}
	}
	if (!titleImage.empty()) {
		const Artwork& art = cachedImage(titleImage);
		if (art.texture) {
			titleCard(art, a, b);
			return;
		}
	}
	image(placeholder(true), a, b, true);
}

// Returns true when the loaded image is a title screen (shown whole).
static bool loadDetail(Artwork& art, const fs::path& disc, const std::string& assigned, const std::string& titleScreen,
	const std::string& boxart)
{
	art.load(paths::fromUtf8(assigned));
	if (art.texture)
		return false;
	for (auto ext : {".cover.jpg", ".cover.png", ".cover.jpeg", ".cover.bmp"}) {
		auto sidecar = disc;
		sidecar.replace_extension(ext);
		std::error_code ec;
		if (fs::is_regular_file(sidecar, ec))
			art.load(sidecar);
		if (art.texture)
			return false;
	}
	if (!titleScreen.empty()) {
		art.load(paths::fromUtf8(titleScreen));
		if (art.texture)
			return true;
	}
	if (!boxart.empty())
		art.load(paths::fromUtf8(boxart));
	return false;
}

static void field(const char* name, const std::string& value)
{
	ImGui::TableNextRow();
	ImGui::TableSetColumnIndex(0);
	ImGui::TextDisabled("%s", name);
	ImGui::TableSetColumnIndex(1);
	ImGui::TextWrapped("%s", value.empty() ? "—" : value.c_str());
}

static void discInfo(App& app, size_t index, const Game& game, const std::string& path, int64_t played)
{
	if (!ImGui::BeginPopup("Disc information"))
		return;
	ImGui::PushTextWrapPos(ImGui::GetCursorPosX() + px(340));
	text(Face::Strong, "Disc information");
	ImGui::Separator();
	ImGui::TextWrapped("%s", path.c_str());
	ImGui::Text("Size  %.2f GiB", game.size / double(1ull << 30));
	ImGui::Text("Last played  %s", playedDate(played).c_str());
	if (ImGui::Button("Copy path"))
		ImGui::SetClipboardText(path.c_str());
	ImGui::SameLine();
	if (ImGui::Button("Open folder"))
		paths::openFolder(game.path.parent_path());
	if (!game.titleId.empty()) {
		ImGui::Spacing();
		ImGui::Text("Title ID  %s", game.titleId.c_str());
	}
	if (!game.otherCopies.empty()) {
		ImGui::Spacing();
		text(Face::Strong, "Other copies");
		ImGui::TextDisabled("Files of the same game, shown here once.");
		for (size_t i = 0; i < game.otherCopies.size(); i++) {
			const auto& other = game.otherCopies[i];
			ImGui::PushID(int(i));
			ImGui::TextWrapped("%s", paths::toUtf8(other.filename()).c_str());
			ImGui::BeginDisabled(!canPlay(app, app.consoles()[index]));
			if (ImGui::SmallButton("Play this copy")) {
				Game copy = game;
				copy.path = other;
				copy.otherCopies.clear();
				app.play(index, &copy);
				ImGui::CloseCurrentPopup();
			}
			ImGui::EndDisabled();
			ImGui::PopID();
		}
	}
	ImGui::PopTextWrapPos();
	ImGui::EndPopup();
}

void gameDetails(App& app, size_t index, const Game& game, const std::string& path)
{
	const auto& console = app.consoles()[index];
	auto& library = app.library();
	static Artwork detailArt;
	static std::string loadedGame, loadedCover, loadedBoxart, loadedScreen;
	static unsigned revision;
	auto assigned = library.cover(path);
	if (loadedGame != path || loadedCover != assigned || loadedBoxart != game.boxart ||
		loadedScreen != game.titleScreen || revision != app.libraryRevision) {
		loadDetail(detailArt, game.path, assigned, game.titleScreen, game.boxart);
		loadedGame = path;
		loadedCover = assigned;
		loadedBoxart = game.boxart;
		loadedScreen = game.titleScreen;
		revision = app.libraryRevision;
	}
	float w = ImGui::GetContentRegionAvail().x;
	float h = w * .60f;
	auto p = ImGui::GetCursorScreenPos();
	const Artwork* title = detailArt.texture || game.titleImage.empty() ? nullptr : &cachedImage(game.titleImage);
	if (title && title->texture)
		titleCard(*title, p, ImVec2(p.x + w, p.y + h));
	else
		image(detailArt.texture ? detailArt : placeholder(false), p, ImVec2(p.x + w, p.y + h), false);
	ImGui::Dummy(ImVec2(w, h));
	gap(3);
	const auto& info = game.info;
	text(Face::GameTitle, info.title);
	p = ImGui::GetCursorScreenPos();
	float mark = px(28);
	icon(consoleIcon(console.console), p, mark, ink);
	ImGui::Dummy(ImVec2(mark, mark));
	ImGui::SameLine(0, px(10));
	ImGui::SetCursorPosY(ImGui::GetCursorPosY() + px(3));
	ImGui::TextDisabled("%s · %s", consoleName(console.console), console.console.emulator.c_str());
	gap(12);

	ImGui::PushID(path.c_str());
	const float height = px(47), square = px(52), space = px(9);
	ImGui::BeginDisabled(!canPlay(app, console));
	bool launch = false;
#ifdef _WIN32
	// A held launch press must be released before it can skip Power On.
	launch = canPlay(app, console) &&
		!ImGui::GetIO().WantTextInput && !ImGui::IsPopupOpen(nullptr, ImGuiPopupFlags_AnyPopup) &&
		ImGui::IsKeyPressed(ImGuiKey_GamepadStart, false);
#endif
	if (button("Play", Icon::Play, "Play", ImVec2(std::max(px(90), w - 2 * (square + space)), height),
			   Surface::Primary) || launch)
		app.play(index, &game);
	ImGui::EndDisabled();
	ImGui::SameLine(0, space);
	bool saved = library.bookmarked(path);
	if (button("Bookmark", saved ? Icon::Bookmarked : Icon::Bookmark, nullptr, ImVec2(square, height),
			   saved ? Surface::Primary : Surface::Outline, saved ? "Remove bookmark" : "Bookmark game")) {
		if (library.setBookmarked(path, !saved))
			++app.libraryRevision;
		else
			ImGui::OpenPopup("Could not save bookmark");
	}
	ImGui::SameLine(0, space);
	if (button("More", Icon::More, nullptr, ImVec2(square, height), Surface::Outline, "More options"))
		ImGui::OpenPopup("Game options");
	bool showFile = false;
	if (ImGui::BeginPopup("Game options")) {
		if (ImGui::MenuItem("Choose library thumbnail...")) {
			auto file = pickCover();
			if (!file.empty()) {
				library.setThumbnail(path, file);
				auto it = thumbnails.find(file);
				if (it != thumbnails.end())
					it->second.lastFrame = -1;
			}
		}
		if (ImGui::MenuItem("Choose detail image...")) {
			auto file = pickCover();
			if (!file.empty()) {
				library.setCover(path, file);
				loadedGame.clear();
			}
		}
		if (ImGui::MenuItem("Reset thumbnail", nullptr, false, !library.thumbnail(path).empty()))
			library.setThumbnail(path, {});
		if (ImGui::MenuItem("Reset detail image", nullptr, false, !assigned.empty()))
			library.setCover(path, {});
		ImGui::Separator();
		showFile = ImGui::MenuItem("Disc information...");
		ImGui::EndPopup();
	}
	if (showFile)
		ImGui::OpenPopup("Disc information");
	discInfo(app, index, game, path, library.lastPlayed(path));
	if (ImGui::BeginPopup("Could not save bookmark")) {
		ImGui::TextUnformatted("Could not write Arcadia's library settings.");
		ImGui::EndPopup();
	}
	ImGui::PopID();
	if (!console.installed.current)
		ImGui::TextWrapped("Install %s in Settings to play.", console.console.emulator.c_str());
	gap(11);
	line(ink);
	gap(4);
	ImGui::PushStyleVar(ImGuiStyleVar_CellPadding, ImVec2(0, px(3)));
	if (ImGui::BeginTable("Game information", 2, ImGuiTableFlags_SizingStretchProp)) {
		ImGui::TableSetupColumn("Field", ImGuiTableColumnFlags_WidthStretch, .34f);
		ImGui::TableSetupColumn("Value", ImGuiTableColumnFlags_WidthStretch, .66f);
		field(info.firstRelease ? "First release" : "Release", !info.releaseDate.empty() ? info.releaseDate :
			  info.year ? std::to_string(info.year) : "");
		field("Developer", info.developer);
		field("Publisher", info.publisher);
		field("Genre", info.genre);
		field("Players", info.players);
		ImGui::EndTable();
	}
	ImGui::PopStyleVar();
	gap(5);
	line(ink);
	gap(3);
	if (!info.description.empty())
		ImGui::TextWrapped("%s", info.description.c_str());
	else
		ImGui::TextDisabled("No description available.");
}
} // namespace desk
