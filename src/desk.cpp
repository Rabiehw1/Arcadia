// SPDX-License-Identifier: GPL-2.0-or-later
#include "desk.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <array>
#include <algorithm>
#include <ctime>

namespace desk
{

static float scale = 1;
static float dpiScale = 1;
static ImGuiStyle baseStyle;
static std::array<ImFont*, 7> fonts{};
static GLuint iconTexture;

float px(float value) { return value * scale; }
ImFont* font(Face face) { return fonts[static_cast<size_t>(face)]; }
float displaySize(const ImFont* face) { return face->FontSize * ImGui::GetIO().FontGlobalScale; }

void adaptToWidth(float logicalWidth)
{
	// The reference layout runs from the default window to a wide desktop.
	// Rasterize type once at the largest size so resizing never rebuilds its atlas.
	float zoom = std::clamp(logicalWidth / (1360.f * dpiScale), 1.f, 1.25f);
	float desired = dpiScale * zoom;
	if (std::abs(desired - scale) < .001f)
		return;
	scale = desired;
	ImGui::GetIO().FontGlobalScale = zoom / 1.25f;
	ImGui::GetStyle() = baseStyle;
	ImGui::GetStyle().ScaleAllSizes(scale);
}

void initialize(float dpi)
{
	scale = dpiScale = dpi;
	auto& io = ImGui::GetIO();
	fs::path regular, bold;
#ifdef _WIN32
	if (auto windows = SDL_getenv("WINDIR")) {
		auto dir = paths::fromUtf8(windows) / "Fonts";
		regular = dir / "segoeui.ttf";
		bold = dir / "segoeuib.ttf";
	}
#else
	regular = "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf";
	bold = "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf";
#endif
	static const ImWchar ranges[] = {0x20, 0xff, 0x100, 0x24f, 0x400, 0x52f, 0x2000, 0x206f, 0};
	const std::array<float, 7> sizes = {22, 22.5f, 19, 25, 39, 48, 68};
	for (size_t i = 0; i < fonts.size(); ++i) {
		ImFontConfig config;
		config.SizePixels = px(sizes[i]) * 1.25f;
		const fs::path& file = (i == size_t(Face::Body) || i == size_t(Face::Small)) ? regular : bold;
		std::error_code ec;
		if (fs::is_regular_file(file, ec))
			fonts[i] =
				io.Fonts->AddFontFromFileTTF(paths::toUtf8(file).c_str(), config.SizePixels, &config, ranges);
		if (!fonts[i])
			fonts[i] = io.Fonts->AddFontDefault(&config);
	}
	io.FontDefault = font(Face::Body);
	io.FontGlobalScale = 1.f / 1.25f;
	ImGui::StyleColorsLight();
	auto& style = ImGui::GetStyle();
	style.WindowPadding = ImVec2(12, 12);
	style.FramePadding = ImVec2(10, 6);
	style.ItemSpacing = ImVec2(8, 6);
	style.PopupRounding = 7;
	style.WindowRounding = 0;
	style.FrameRounding = style.GrabRounding = 6;
	style.ScrollbarSize = 9;
	style.ScrollbarRounding = 6;
	style.WindowBorderSize = 0;
	style.ChildBorderSize = 0;
	style.PopupBorderSize = 1;
	style.FrameBorderSize = 1;
	auto color = [&](ImGuiCol id, ImU32 value) { style.Colors[id] = ImGui::ColorConvertU32ToFloat4(value); };
	color(ImGuiCol_Text, ink);
	color(ImGuiCol_TextDisabled, muted);
	color(ImGuiCol_WindowBg, paper);
	color(ImGuiCol_PopupBg, IM_COL32(255, 253, 249, 255));
	color(ImGuiCol_FrameBg, IM_COL32(255, 253, 249, 255));
	color(ImGuiCol_Border, rule);
	color(ImGuiCol_Separator, rule);
	color(ImGuiCol_Button, IM_COL32(244, 241, 236, 255));
	color(ImGuiCol_ButtonHovered, IM_COL32(228, 232, 248, 255));
	color(ImGuiCol_Header, IM_COL32(226, 231, 252, 255));
	color(ImGuiCol_HeaderHovered, IM_COL32(231, 234, 246, 255));
	color(ImGuiCol_NavCursor, cobalt);
	baseStyle = style;
	style.ScaleAllSizes(scale);

	// A single antialiased coverage sheet works with both light and selected controls.
	auto* bmp = SDL_LoadBMP(paths::toUtf8(paths::exeDir() / "assets" / "interface.bmp").c_str());
	if (!bmp)
		return;
	auto* rgba = SDL_ConvertSurfaceFormat(bmp, SDL_PIXELFORMAT_RGBA32, 0);
	SDL_FreeSurface(bmp);
	if (!rgba)
		return;
	for (int y = 0; y < rgba->h; ++y) {
		auto* row = static_cast<Uint8*>(rgba->pixels) + y * rgba->pitch;
		for (int x = 0; x < rgba->w; ++x) {
			Uint8* p = row + 4 * x;
			p[3] = p[0];
			p[0] = p[1] = p[2] = 255;
		}
	}
	glGenTextures(1, &iconTexture);
	glBindTexture(GL_TEXTURE_2D, iconTexture);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
	glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
	glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, rgba->w, rgba->h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba->pixels);
	using GenerateMipmap = void(APIENTRY*)(GLenum);
	auto mipmaps = reinterpret_cast<GenerateMipmap>(SDL_GL_GetProcAddress("glGenerateMipmap"));
	if (mipmaps) {
		mipmaps(GL_TEXTURE_2D);
		glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
	}
	SDL_FreeSurface(rgba);
}

void shutdown()
{
	if (iconTexture)
		glDeleteTextures(1, &iconTexture);
}

void icon(Icon glyph, ImVec2 p, float size, ImU32 color)
{
	if (glyph == Icon::None || !iconTexture)
		return;
	int i = static_cast<int>(glyph);
	constexpr int columns = 5;
	constexpr int rows = (static_cast<int>(Icon::None) + columns - 1) / columns;
	ImVec2 uv((i % columns) / float(columns), (i / columns) / float(rows));
	ImGui::GetWindowDrawList()->AddImage(iconTexture, p, ImVec2(p.x + size, p.y + size), uv,
										 ImVec2(uv.x + 1.f / columns, uv.y + 1.f / rows), color);
}

Icon consoleIcon(const Console& c)
{
	if (c.id == "xbox")
		return Icon::Xbox;
	if (c.id == "dreamcast")
		return Icon::Dreamcast;
	if (c.id == "saturn")
		return Icon::Saturn;
	if (c.id == "ps1" || c.id == "ps2" || c.id == "ps3")
		return Icon::PlayStation;
	if (c.id == "n64")
		return Icon::Nintendo64;
	return Icon::Console;
}

const char* consoleName(const Console& c) { return c.id == "xbox" ? "Original Xbox" : c.name.c_str(); }
bool canPlay(const App& app, const ConsoleView& c)
{
	return c.installed.current && !app.emulatorRunning() && !app.busy();
}

void text(Face face, const std::string& value)
{
	ImGui::PushFont(font(face));
	ImGui::TextWrapped("%s", value.c_str());
	ImGui::PopFont();
}

void gap(float height) { ImGui::Dummy(ImVec2(0, px(height))); }

void line(ImU32 color)
{
	auto p = ImGui::GetCursorScreenPos();
	ImGui::GetWindowDrawList()->AddLine(p, ImVec2(p.x + ImGui::GetContentRegionAvail().x, p.y), color, px(1));
	ImGui::Dummy(ImVec2(0, px(1)));
}

void focusRing(ImVec2 a, ImVec2 b, float radius)
{
	if (ImGui::IsItemFocused() && ImGui::GetIO().NavVisible)
		ImGui::GetWindowDrawList()->AddRect(ImVec2(a.x + 2, a.y + 2), ImVec2(b.x - 2, b.y - 2),
											IM_COL32(120, 156, 245, 255), radius, 0, px(2));
}

bool button(const char* id, Icon glyph, const char* label, ImVec2 size, Surface surface, const char* hint,
			ImDrawFlags corners)
{
	auto a = ImGui::GetCursorScreenPos();
	bool pressed = ImGui::InvisibleButton(id, size, ImGuiButtonFlags_EnableNav);
	auto b = ImGui::GetItemRectMax();
	bool primary = surface == Surface::Primary;
	bool hover = ImGui::IsItemHovered();
	auto* d = ImGui::GetWindowDrawList();
	auto fg = ImGui::GetColorU32(primary ? IM_COL32_WHITE : ink);
	auto bg = primary ? (hover ? IM_COL32(22, 55, 198, 255) : cobalt)
					  : (hover ? IM_COL32(235, 233, 229, 255) : paper);
	if (surface != Surface::Plain || hover)
		d->AddRectFilled(a, b, ImGui::GetColorU32(bg), px(7), corners);
	if (surface == Surface::Outline)
		d->AddRect(a, b, IM_COL32(151, 149, 145, 255), px(7), corners, px(1));
	ImFont* f = font(primary && label ? Face::Action : Face::Body);
	float labelW = label ? f->CalcTextSizeA(displaySize(f), FLT_MAX, 0, label).x : 0.f;
	float iconSize = glyph == Icon::None ? 0 : std::min(px(label ? 20 : 22), size.y * .55f);
	float between = label && iconSize ? px(8) : 0;
	float x = a.x + (size.x - labelW - iconSize - between) / 2;
	icon(glyph, ImVec2(x, a.y + (size.y - iconSize) / 2), iconSize, fg);
	if (label)
		d->AddText(f, displaySize(f), ImVec2(x + iconSize + between, a.y + (size.y - displaySize(f)) / 2), fg,
				   label);
	focusRing(a, b, px(6));
	if (hint && ImGui::IsItemHovered(ImGuiHoveredFlags_DelayNormal))
		ImGui::SetTooltip("%s", hint);
	return pressed;
}

std::string playedDate(int64_t timestamp)
{
	if (timestamp <= 0)
		return "—";
	auto t = static_cast<std::time_t>(timestamp);
	std::tm date{};
#ifdef _WIN32
	if (localtime_s(&date, &t) != 0)
		return "—";
#else
	if (!localtime_r(&t, &date))
		return "—";
#endif
	char month[16];
	if (!std::strftime(month, sizeof(month), "%b", &date))
		return "—";
	return std::string(month) + " " + std::to_string(date.tm_mday) + ", " + std::to_string(date.tm_year + 1900);
}
} // namespace desk
