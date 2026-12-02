// SPDX-License-Identifier: GPL-2.0-or-later
// Arcadia: one Windows app for the Coppermine (Xbox) and Holly (Dreamcast)
// emulators. SDL2 window, OpenGL 3 context, Dear ImGui interface.
#include "app.h"
#include "ui.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>
#include <cstdlib>
#include <cstring>

int main(int argc, char *argv[])
{
	// --screenshot <file.bmp> renders a few frames, saves one and exits
	// (for automated tests).
	const char *shot = nullptr;
	for (int i = 1; i + 1 < argc; i++)
		if (!strcmp(argv[i], "--screenshot"))
			shot = argv[i + 1];

	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia", SDL_GetError(), nullptr);
		return 1;
	}
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_FLAGS, 0);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
	SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 2);
	SDL_GL_SetAttribute(SDL_GL_DOUBLEBUFFER, 1);
	SDL_SetHint(SDL_HINT_IME_SHOW_UI, "1");

	float dpi = 96.f;
	if (SDL_GetDisplayDPI(0, &dpi, nullptr, nullptr) != 0 || dpi <= 0.f)
		dpi = 96.f;
	float scale = dpi / 96.f;
	SDL_Window *window = SDL_CreateWindow("Arcadia", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
			(int)(1360 * scale), (int)(780 * scale),
			SDL_WINDOW_OPENGL | SDL_WINDOW_RESIZABLE | SDL_WINDOW_ALLOW_HIGHDPI);
	if (!window)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia", SDL_GetError(), nullptr);
		return 1;
	}
	SDL_GLContext gl = SDL_GL_CreateContext(window);
	if (!gl)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia",
				"Arcadia needs OpenGL 3.2 or newer. Update your graphics driver.", window);
		return 1;
	}
	SDL_GL_MakeCurrent(window, gl);
	SDL_GL_SetSwapInterval(1);

	IMGUI_CHECKVERSION();
	ImGui::CreateContext();
	ImGuiIO& io = ImGui::GetIO();
	io.IniFilename = nullptr;
	io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad;
	ImFontConfig font;
	font.SizePixels = 15.f * scale;
	ImFont *body = nullptr;
#ifdef _WIN32
	char *windows = SDL_getenv("WINDIR");
	if (windows) {
		auto file = paths::fromUtf8(windows) / "Fonts" / "segoeui.ttf";
		std::error_code ec;
		if (fs::exists(file, ec))
			body = io.Fonts->AddFontFromFileTTF(paths::toUtf8(file).c_str(), 17.f * scale);
	}
#endif
	if (!body) io.Fonts->AddFontDefault(&font);
	ImFont* regular = io.Fonts->Fonts[0];
#ifdef _WIN32
	if (windows) {
		auto bold = paths::fromUtf8(windows) / "Fonts" / "segoeuib.ttf";
		for (float size : {17.f, 30.f, 44.f}) {
			std::error_code ec;
			if (fs::exists(bold, ec)) io.Fonts->AddFontFromFileTTF(paths::toUtf8(bold).c_str(), size * scale);
		}
	}
#endif
	io.FontDefault = regular;
	ImGui::StyleColorsLight();
	ImGuiStyle& style = ImGui::GetStyle();
	style.WindowRounding = 0.f;
	style.FrameRounding = 4.f;
	style.ChildRounding = 4.f;
	style.WindowPadding = ImVec2(16, 14);
	style.FramePadding = ImVec2(10, 6);
	style.ItemSpacing = ImVec2(9, 8);
	style.Colors[ImGuiCol_WindowBg] = ImVec4(.985f,.97f,.945f,1);
	style.Colors[ImGuiCol_Text] = ImVec4(.10f,.12f,.16f,1);
	style.Colors[ImGuiCol_TextDisabled] = ImVec4(.32f,.34f,.36f,1);
	style.Colors[ImGuiCol_Header] = ImVec4(.78f,.84f,.98f,1);
	style.Colors[ImGuiCol_HeaderHovered] = ImVec4(.84f,.88f,.96f,1);
	style.Colors[ImGuiCol_Button] = ImVec4(.87f,.88f,.86f,1);
	style.ScaleAllSizes(scale);
	SDL_SetWindowMinimumSize(window, (int)(850 * scale), (int)(540 * scale));
	ImGui_ImplSDL2_InitForOpenGL(window, gl);
	ImGui_ImplOpenGL3_Init("#version 150");

	App app;
	app.init();

	bool quit = false;
	bool wasRunning = false;
	int frames = 0;
	while (!quit)
	{
		// While an emulator runs Arcadia stays minimised and wakes rarely.
		SDL_Event ev;
		bool got = app.emulatorRunning() ? SDL_WaitEventTimeout(&ev, 250) : SDL_WaitEventTimeout(&ev, 50);
		while (got)
		{
			ImGui_ImplSDL2_ProcessEvent(&ev);
			if (ev.type == SDL_QUIT && !app.emulatorRunning())
				quit = true;
			got = SDL_PollEvent(&ev);
		}
		app.poll();
		if (app.emulatorRunning() != wasRunning)
		{
			wasRunning = app.emulatorRunning();
			if (wasRunning)
				SDL_MinimizeWindow(window);
			else
			{
				SDL_RestoreWindow(window);
				SDL_RaiseWindow(window);
			}
		}
		if (app.emulatorRunning() && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED))
			continue;

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		ImGui::NewFrame();
		drawUi(app);
		ImGui::Render();
		int w, h;
		SDL_GL_GetDrawableSize(window, &w, &h);
		glViewport(0, 0, w, h);
		glClearColor(0.08f, 0.08f, 0.10f, 1.f);
		glClear(GL_COLOR_BUFFER_BIT);
		ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
		if (shot && ++frames == 30)
		{
			SDL_Surface *s = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ABGR8888);
			glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, s->pixels);
			// OpenGL rows are bottom-up.
			SDL_Surface *flipped = SDL_CreateRGBSurfaceWithFormat(0, w, h, 32, SDL_PIXELFORMAT_ABGR8888);
			for (int y = 0; y < h; y++)
				memcpy((char *)flipped->pixels + y * flipped->pitch,
						(char *)s->pixels + (h - 1 - y) * s->pitch, (size_t)w * 4);
			SDL_SaveBMP(flipped, shot);
			SDL_FreeSurface(s);
			SDL_FreeSurface(flipped);
			quit = true;
		}
		SDL_GL_SwapWindow(window);
	}

	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	ImGui::DestroyContext();
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
