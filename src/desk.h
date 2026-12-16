// SPDX-License-Identifier: GPL-2.0-or-later
#pragma once
#include "app.h"
#include <imgui.h>

namespace desk
{

enum class Icon {
	Brand,
	Book,
	AllGames,
	Xbox,
	Dreamcast,
	Settings,
	Search,
	List,
	Grid,
	Bookmark,
	Bookmarked,
	More,
	Play,
	Down,
	Up,
	Console,
	Update,
	Folder,
	Close,
	Saturn,
	Nintendo64,
	PlayStation,
	None
};
enum class Face { Body, Strong, Small, Action, Wordmark, GameTitle, Heading };
enum class Surface { Plain, Outline, Primary };

constexpr ImU32 ink = IM_COL32(24, 24, 25, 255);
constexpr ImU32 muted = IM_COL32(87, 84, 82, 255);
constexpr ImU32 cobalt = IM_COL32(6, 35, 178, 255);
constexpr ImU32 rule = IM_COL32(182, 177, 170, 255);
constexpr ImU32 paper = IM_COL32(251, 248, 243, 255);

void initialize(float dpi);
void adaptToWidth(float logicalWidth);
void shutdown();
float px(float value);
ImFont* font(Face face);
float displaySize(const ImFont* face);
void text(Face face, const std::string& value);
void gap(float height);
void line(ImU32 color = rule);
void icon(Icon glyph, ImVec2 origin, float size, ImU32 color);
Icon consoleIcon(const Console& c);
const char* consoleName(const Console& c);
bool canPlay(const App& app, const ConsoleView& console);
bool button(const char* id, Icon glyph, const char* label, ImVec2 size, Surface surface,
			const char* hint = nullptr, ImDrawFlags corners = ImDrawFlags_RoundCornersAll);
void focusRing(ImVec2 a, ImVec2 b, float radius);

void pruneThumbnails();
// Draws the chosen thumbnail, else the downloaded box art, else the game's
// own title image (shown whole on a dark card), else the placeholder.
void thumbnail(ImVec2 a, ImVec2 b, const std::string& image, const std::string& boxart = {},
			   const std::string& titleImage = {});
void gameDetails(App& app, size_t consoleIndex, const Game& game, const std::string& path);
std::string playedDate(int64_t timestamp);

} // namespace desk
