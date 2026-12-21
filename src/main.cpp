// SPDX-License-Identifier: GPL-2.0-or-later
// Arcadia: one Windows app for the Coppermine (Xbox), Holly (Dreamcast),
// Titan (Saturn) and Reality (Nintendo 64) emulators. SDL2 window, OpenGL 3 context, Dear ImGui interface.
#include "app.h"
#include "ui.h"
#include "streaming.h"
#include "desk.h"
#include "settings-host.h"
#include "power-on.h"
#include "launcher-update.h"
#include "paths.h"
#include "process.h"
#include <SDL.h>
#include <SDL_opengl.h>
#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>
#include <cstdlib>
#include <cstring>
#include <string>
#ifdef _WIN32
#include <windows.h>
#include <SDL_syswm.h>
#include "tv-window.h"
#include "tv-pad.h"
#endif

int main(int argc, char *argv[])
{
	// --screenshot <file.bmp> renders a few frames, saves one and exits
	// (for automated tests).
	const char *shot = nullptr;
	bool confirmUpdate = false;
	bool privateTV = false;
	SDL_GameController *remote = nullptr;
	for (int i = 1; i < argc; i++) {
		if (i + 1 < argc && !strcmp(argv[i], "--screenshot"))
			shot = argv[i + 1];
		#if defined(_WIN32) && defined(ARCADIA_ISOLATED_PREVIEW)
		if (!strcmp(argv[i], "--helios-private")) privateTV = true;
#endif
		if (!strcmp(argv[i], "--streaming-settings"))streaming::showSettings();
		if (!strcmp(argv[i], "--confirm-update"))
			confirmUpdate = true;   // started by a self-update, which waits for us
	}
#ifdef _WIN32
	// An interrupted self-update is completed or reversed before anything
	// else, unless an update is running right now (its lock is held).
	if (!confirmUpdate) {
		const fs::path root = paths::exeDir();
		HANDLE lock = CreateFileW((root / L".arcadia-update.lock").c_str(), GENERIC_WRITE | DELETE, 0,
				nullptr, OPEN_ALWAYS, FILE_FLAG_DELETE_ON_CLOSE, nullptr);
		if (lock == INVALID_HANDLE_VALUE && GetLastError() == ERROR_SHARING_VIOLATION) {
			SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_INFORMATION, "Arcadia",
					"Arcadia is updating. Wait for it to finish before opening it again.", nullptr);
			return 1;
		}
		if (lock != INVALID_HANDLE_VALUE) {
			bool relaunch = false;
			std::string error;
			const auto result = launcher_update::recover(root, relaunch, error);
			if (result == launcher_update::Recovery::None)
				launcher_update::removeStaleStages(root);
			CloseHandle(lock);
			if (result == launcher_update::Recovery::Failed) {
				SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia",
						("An interrupted update couldn't be undone: " + error).c_str(), nullptr);
				return 1;
			}
			if (relaunch) {
				Process previous;
				if (previous.start(root / "arcadia.exe", {}, root, error))
					return 0;
				SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia",
						("The previous release was restored. Please start Arcadia again. " + error).c_str(), nullptr);
				return 1;
			}
		}
	}
#endif

#ifdef _WIN32
	if (privateTV) {
		SDL_SetHint(SDL_HINT_WINDOWS_DPI_AWARENESS, "permonitorv2");
		MONITORINFOEXW display {};
		if (!private_tv::locate(display) || !private_tv::guard() ||
		    !SetEnvironmentVariableW(L"ARCADIA_PRIVATE_TV", L"1") ||
		    !SetEnvironmentVariableW(L"SDL_AUDIODRIVER", L"dummy") ||
		    !SetEnvironmentVariableW(L"SDL_AUDIO_DRIVER", L"dummy") ||
		    !SetEnvironmentVariableW(L"SDL_JOYSTICK_RAWINPUT", L"1") ||
		    !SetEnvironmentVariableW(L"SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", L"1")) return 2;
		SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, "1");
	}
	SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON, "101");
	SDL_SetHint(SDL_HINT_WINDOWS_INTRESOURCE_ICON_SMALL, "101");
#endif
	if (SDL_Init(SDL_INIT_VIDEO | SDL_INIT_TIMER) != 0)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia", SDL_GetError(), nullptr);
		return 1;
	}
	if (SDL_InitSubSystem(SDL_INIT_GAMECONTROLLER) != 0)
		SDL_LogWarn(SDL_LOG_CATEGORY_INPUT, "Unable to initialize controllers: %s", SDL_GetError());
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
#ifdef ARCADIA_ISOLATED_PREVIEW
	constexpr auto windowTitle = "Arcadia - Helios Preview";
#else
	constexpr auto windowTitle = "Arcadia";
#endif
	int x = SDL_WINDOWPOS_CENTERED, y = SDL_WINDOWPOS_CENTERED;
	int width = int(1360 * scale), height = int(780 * scale);
#ifdef _WIN32
	// SDL can restore its cached windowed bounds when showing a hidden window.
	// Create it with the final size so both SDL and Windows agree on placement.
	if (privateTV) {
		MONITORINFOEXW tv {};
		if (!private_tv::locate(tv)) return 2;
		x = tv.rcMonitor.left;
		y = tv.rcMonitor.top;
		width = tv.rcMonitor.right - x;
		height = tv.rcMonitor.bottom - y;
	}
#endif
	SDL_Window *window = SDL_CreateWindow(windowTitle, x, y, width, height,
			SDL_WINDOW_OPENGL | (privateTV ? SDL_WINDOW_HIDDEN | SDL_WINDOW_BORDERLESS : SDL_WINDOW_RESIZABLE) | SDL_WINDOW_ALLOW_HIGHDPI);
	if (!window)
	{
		SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "Arcadia", SDL_GetError(), nullptr);
		return 1;
	}
#ifdef _WIN32
	if (privateTV) {
		SDL_SysWMinfo wm {};
		SDL_VERSION(&wm.version);
		if (!SDL_GetWindowWMInfo(window, &wm) || !private_tv::place(wm.info.win.window)) return 2;
		SDL_ShowWindow(window);
	}
#endif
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
	desk::initialize(scale);
	if (!privateTV) SDL_SetWindowMinimumSize(window, (int)(850 * scale), (int)(540 * scale));
	ImGui_ImplSDL2_InitForOpenGL(window, gl);
	ImGui_ImplOpenGL3_Init("#version 150");
#ifdef _WIN32
	// A connected but idle controller must not hide a second player's Start.
	if (privateTV) {
		io.ConfigFlags &= ~(ImGuiConfigFlags_NavEnableKeyboard | ImGuiConfigFlags_NavEnableGamepad);
		io.ConfigFlags |= ImGuiConfigFlags_NoMouse | ImGuiConfigFlags_NoMouseCursorChange;
	} else ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
#endif

	App app;
	app.init();
	// The window, OpenGL and the library are up: this version works.
	if (confirmUpdate)
		launcher_update::confirm(paths::exeDir());

	bool quit = false;
	bool wasRunning = false;
	bool quitAfterSettings = false;
	SettingsHost settingsHost;
	PowerOn intro;
	int frames = 0;
	while (!quit)
	{
		// While an emulator runs Arcadia stays minimised and wakes rarely.
		SDL_Event ev;
		bool got = SDL_WaitEventTimeout(&ev, intro.starting() ? 4 : (app.introPending() || intro.active()) ? 0 :
				(app.emulatorRunning() && !app.editingEmulator() ? 250 : 50));
		while (got)
		{
			if (!privateTV) ImGui_ImplSDL2_ProcessEvent(&ev);
			if (ev.type == SDL_QUIT && !app.emulatorRunning())
				quit = true;
			else if (ev.type == SDL_QUIT && app.editingEmulator()) {
				quitAfterSettings = true;
				settingsHost.close();
			}
			got = SDL_PollEvent(&ev);
		}
		app.poll();
		streaming::tick(app, window);
		if (app.restartStarted) break;
		if (!app.editingEmulator()) {
			settingsHost.reset();
			if (quitAfterSettings)
				break;
		}
		if (quit) break;
		const bool playing = app.emulatorRunning() && !app.editingEmulator() && !intro.active();
		const bool returnedToLibrary = wasRunning && !playing;
		#ifdef _WIN32
		if (privateTV) {
			// Avoid raising the library over the emulator when the TV reconnects.
			if (!app.emulatorRunning() && !intro.active()) private_tv::follow_display(window);
			if (returnedToLibrary) {
				SDL_SysWMinfo wm {};
				SDL_VERSION(&wm.version);
				if (!SDL_GetWindowWMInfo(window, &wm) || !private_tv::place(wm.info.win.window)) break;
			}
			wasRunning = playing;
			if (playing) continue;
			if (remote && !SDL_GameControllerGetAttached(remote)) {
				ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_AutoAll);
				SDL_GameControllerClose(remote);
				remote = nullptr;
				io.ConfigFlags &= ~ImGuiConfigFlags_NavEnableGamepad;
				io.ClearInputKeys();
			}
			if (!remote) {
				for (int i=0; i<SDL_NumJoysticks(); ++i) {
					if (!SDL_IsGameController(i) || !tv_pad::virtual_pad(i)) continue;
					if ((remote = SDL_GameControllerOpen(i))) {
						ImGui_ImplSDL2_SetGamepadMode(ImGui_ImplSDL2_GamepadMode_Manual, &remote, 1);
						io.ConfigFlags |= ImGuiConfigFlags_NavEnableGamepad;
						break;
					}
				}
			}
		}
#endif
		if (playing != wasRunning)
		{
			wasRunning = playing;
			if (wasRunning)
				SDL_MinimizeWindow(window);
			else
			{
				SDL_RestoreWindow(window);
				SDL_RaiseWindow(window);
			}
		}
		if (playing && (SDL_GetWindowFlags(window) & SDL_WINDOW_MINIMIZED))
			continue;

		ImGui_ImplOpenGL3_NewFrame();
		ImGui_ImplSDL2_NewFrame();
		desk::adaptToWidth(io.DisplaySize.x);
		ImGui::NewFrame();
		if (app.introPending() || intro.active())
			intro.draw(app, window);
		else if (app.editingEmulator())
			settingsHost.draw(app, window);
		else
			drawUi(app, returnedToLibrary);
		ImGui::Render();
		// The native cover is already black. Swapping the obscured launcher
		// while the child changes display modes can stall window processing.
		if (intro.starting())
			continue;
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

	streaming::shutdown(window);
	intro.stop();
	ImGui_ImplOpenGL3_Shutdown();
	ImGui_ImplSDL2_Shutdown();
	if (remote) SDL_GameControllerClose(remote);
	desk::shutdown();
	ImGui::DestroyContext();
	SDL_GL_DeleteContext(gl);
	SDL_DestroyWindow(window);
	SDL_Quit();
	return 0;
}
