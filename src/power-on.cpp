// SPDX-License-Identifier: GPL-2.0-or-later
#include "power-on.h"
#include "tv_sound.h"
#include "streaming.h"
#include "app.h"
#include "emulator-settings.h"
#include <windows.h>
#include <shobjidl.h>
#include <dwmapi.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#include <SDL.h>
#include <SDL_syswm.h>
#include <imgui.h>
#include <algorithm>
#include <condition_variable>
#include <deque>
#include <fstream>
#include <thread>

using Microsoft::WRL::ComPtr;
static tv_pcm::sink privateIntro;

void PowerOn::trace(const char* message, unsigned long pid) const
{
	auto dir = paths::consoleRoot(consoleId_) / "logs";
	std::error_code ec;
	fs::create_directories(dir, ec);
	std::ofstream log(dir / "power-on.log", std::ios::app);
	log << GetTickCount64() << " " << message << " " << pid << "\n";
}

namespace {
// The packaged film is 120 frames of 720p30 with stereo 48 kHz audio.
constexpr int width = 1280, height = 720, rate = 48000, duration = 4000;
constexpr size_t pcmSize = rate * 4 * 4;
using Bytes = std::vector<unsigned char>;

// Resolve Media Foundation at runtime so a Windows edition without the media
// components can still launch games. The worker owns both modules and COM.
struct Decoder {
	HMODULE mf = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	HMODULE rw = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
	decltype(&MFStartup) startup = mf ? reinterpret_cast<decltype(startup)>(GetProcAddress(mf, "MFStartup")) : nullptr;
	decltype(&MFShutdown) shutdown = mf ? reinterpret_cast<decltype(shutdown)>(GetProcAddress(mf, "MFShutdown")) : nullptr;
	decltype(&MFCreateMediaType) type = mf ? reinterpret_cast<decltype(type)>(GetProcAddress(mf, "MFCreateMediaType")) : nullptr;
	decltype(&MFCreateSourceReaderFromURL) open = rw ? reinterpret_cast<decltype(open)>(GetProcAddress(rw, "MFCreateSourceReaderFromURL")) : nullptr;
	bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_MULTITHREADED));
	bool ready = com && startup && shutdown && type && open && SUCCEEDED(startup(MF_VERSION, MFSTARTUP_FULL));

	~Decoder()
	{
		if (ready) shutdown();
		if (com) CoUninitialize();
		if (rw) FreeLibrary(rw);
		if (mf) FreeLibrary(mf);
	}

	bool reader(const fs::path& file, bool video, IMFSourceReader** result)
	{
		ComPtr<IMFMediaType> format;
		DWORD id = video ? MF_SOURCE_READER_FIRST_VIDEO_STREAM : MF_SOURCE_READER_FIRST_AUDIO_STREAM;
		if (!ready || FAILED(open(file.c_str(), nullptr, result)) ||
			FAILED((*result)->SetStreamSelection(MF_SOURCE_READER_ALL_STREAMS, FALSE)) ||
			FAILED((*result)->SetStreamSelection(id, TRUE)) || FAILED(type(&format)) ||
			FAILED(format->SetGUID(MF_MT_MAJOR_TYPE, video ? MFMediaType_Video : MFMediaType_Audio)) ||
			FAILED(format->SetGUID(MF_MT_SUBTYPE, video ? MFVideoFormat_NV12 : MFAudioFormat_PCM)) ||
			FAILED((*result)->SetCurrentMediaType(id, nullptr, format.Get())))
			return false;
		return compatible(*result, id);
	}

	static bool compatible(IMFSourceReader* reader, DWORD id)
	{
		ComPtr<IMFMediaType> actual;
		const bool video = id == DWORD(MF_SOURCE_READER_FIRST_VIDEO_STREAM);
		GUID subtype{};
		if (FAILED(reader->GetCurrentMediaType(id, &actual)) ||
			FAILED(actual->GetGUID(MF_MT_SUBTYPE, &subtype)) ||
			subtype != (video ? MFVideoFormat_NV12 : MFAudioFormat_PCM))
			return false;
		UINT32 a, b, c;
		if (video) {
			UINT64 dimensions;
			return SUCCEEDED(actual->GetUINT64(MF_MT_FRAME_SIZE, &dimensions)) &&
				dimensions == (UINT64(width) << 32 | height) &&
				(FAILED(actual->GetUINT32(MF_MT_DEFAULT_STRIDE, &a)) || a == width);
		}
		return SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS, &a)) && a == 2 &&
			SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND, &b)) && b == rate &&
			SUCCEEDED(actual->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE, &c)) && c == 16;
	}
};

bool sample(IMFSourceReader* reader, DWORD id, Bytes& out, bool& end)
{
	ComPtr<IMFSample> data;
	ComPtr<IMFMediaBuffer> buffer;
	DWORD flags = 0;
	if (FAILED(reader->ReadSample(id, 0, nullptr, &flags, nullptr, &data)) ||
		(flags & MF_SOURCE_READERF_ERROR) ||
		((flags & MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED) && !Decoder::compatible(reader, id)))
		return false;
	end = (flags & MF_SOURCE_READERF_ENDOFSTREAM) != 0;
	if (!data) return true;
	BYTE* raw = nullptr;
	DWORD bytes = 0;
	if (FAILED(data->ConvertToContiguousBuffer(&buffer)) ||
		FAILED(buffer->Lock(&raw, nullptr, &bytes))) return false;
	const bool valid = bytes <= width * height * 3 / 2;
	if (valid) out.insert(out.end(), raw, raw + bytes);
	buffer->Unlock();
	return valid;
}

struct WindowSearch { DWORD pid = 0; HWND window = nullptr; };

bool fillsMonitor(HWND window)
{
	MONITORINFO info{sizeof(MONITORINFO)};
	RECT client{};
	if (!GetMonitorInfoW(MonitorFromWindow(window, MONITOR_DEFAULTTONEAREST), &info) ||
		!GetClientRect(window, &client)) return false;
	MapWindowPoints(window, nullptr, reinterpret_cast<POINT*>(&client), 2);
	const RECT& r = info.rcMonitor;
	return client.left <= r.left && client.top <= r.top &&
		client.right >= r.right && client.bottom >= r.bottom;
}

BOOL CALLBACK findGameWindow(HWND hwnd, LPARAM data)
{
	auto& search = *reinterpret_cast<WindowSearch*>(data);
	DWORD pid;
	GetWindowThreadProcessId(hwnd, &pid);
	RECT area{};
	if (pid == search.pid && IsWindowVisible(hwnd) && !IsIconic(hwnd) &&
		!GetWindow(hwnd, GW_OWNER) && !(GetWindowLongPtrW(hwnd, GWL_EXSTYLE) & WS_EX_TOOLWINDOW) &&
		GetClientRect(hwnd, &area) && area.right >= 160 && area.bottom >= 120) {
		search.window = hwnd;
		return FALSE;
	}
	return TRUE;
}
}

// During a mode switch Explorer may temporarily put its taskbar between
// the launch cover and the new fullscreen client.
bool taskbarAbove(HWND game)
{
	HWND bar = FindWindowW(L"Shell_TrayWnd", nullptr);
	if (!bar || !IsWindowVisible(bar) ||
		MonitorFromWindow(bar, MONITOR_DEFAULTTONULL) != MonitorFromWindow(game, MONITOR_DEFAULTTONULL))
		return false;
	for (HWND w = GetTopWindow(nullptr); w; w = GetWindow(w, GW_HWNDNEXT)) {
		if (w == game) return false;
		if (w == bar) return true;
	}
	return false;
}

// Leave the launcher's focus, GL context and window placement intact. A
// non-activating popup covers the taskbar while focus passes to the emulator.
struct PowerOn::Cover {
	HWND hwnd = nullptr;
	Bytes pixels;
	bool com = SUCCEEDED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED));
	ComPtr<ITaskbarList2> taskbar;
	HWND candidate = nullptr;
	bool fullscreen = false;
	bool modeChanged = false;
	std::wstring monitorName;

	static BOOL CALLBACK resizeOnDisplay(HMONITOR monitor, HDC, LPRECT, LPARAM data)
	{
		auto& cover = *reinterpret_cast<Cover*>(data);
		MONITORINFOEXW info{};
		info.cbSize = sizeof(info);
		if (!GetMonitorInfoW(monitor, &info) || cover.monitorName != info.szDevice)
			return TRUE;
		const RECT& r = info.rcMonitor;
		SetWindowPos(cover.hwnd, HWND_TOPMOST, r.left, r.top, r.right-r.left, r.bottom-r.top, SWP_NOACTIVATE);
		return FALSE;
	}

	const wchar_t* message = nullptr;

	static LRESULT CALLBACK proc(HWND hwnd, UINT msg, WPARAM wp, LPARAM lp)
	{
		auto* cover = reinterpret_cast<Cover*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));
		if (msg == WM_DISPLAYCHANGE && cover && IsWindowVisible(hwnd)) {
			// After a mode change the old rectangle may overlap the adjacent
			// monitor more than the original display. Follow the device name.
			cover->modeChanged = true;
			SetTimer(hwnd, 1, 10, nullptr);
			EnumDisplayMonitors(nullptr, nullptr, resizeOnDisplay, reinterpret_cast<LPARAM>(cover));
			if (cover->taskbar) cover->taskbar->MarkFullscreenWindow(hwnd, TRUE);
			return 0;
		}
		if (msg == WM_TIMER && cover && wp == 1) {
			if (IsWindowVisible(hwnd) && taskbarAbove(hwnd))
				SetWindowPos(hwnd, HWND_TOPMOST, 0, 0, 0, 0, SWP_NOSIZE | SWP_NOMOVE | SWP_NOACTIVATE);
			return 0;
		}
		if (msg == WM_SETCURSOR) { SetCursor(nullptr); return TRUE; }
		if (msg == WM_MOUSEACTIVATE) return MA_NOACTIVATEANDEAT;
		if (msg == WM_PAINT && cover) {
			PAINTSTRUCT ps{};
			HDC dc = BeginPaint(hwnd, &ps);
			RECT r{};
			GetClientRect(hwnd, &r);
			if (!cover->pixels.empty()) {
				BITMAPINFO info{};
				info.bmiHeader = {sizeof(BITMAPINFOHEADER), width, -height, 1, 32, BI_RGB};
				const float scale = std::min(float(r.right) / width, float(r.bottom) / height);
				int w = int(width * scale), h = int(height * scale);
				SetStretchBltMode(dc, HALFTONE);
				SetBrushOrgEx(dc, 0, 0, nullptr);
				StretchDIBits(dc, (r.right-w)/2, (r.bottom-h)/2, w, h, 0, 0, width, height,
					cover->pixels.data(), &info, DIB_RGB_COLORS, SRCCOPY);
			} else {
				FillRect(dc, &r, (HBRUSH)GetStockObject(BLACK_BRUSH));
				if (cover->message) {
					SetTextColor(dc, RGB(255,255,255));
					SetBkMode(dc, TRANSPARENT);
					DrawTextW(dc, cover->message, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
				}
			}
			EndPaint(hwnd, &ps);
			return 0;
		}
		return DefWindowProcW(hwnd, msg, wp, lp);
	}

	explicit Cover(SDL_Window* window)
	{
		SDL_SysWMinfo info{};
		SDL_VERSION(&info.version);
		if (!SDL_GetWindowWMInfo(window, &info)) return;
		HWND owner = info.info.win.window;
		MONITORINFOEXW screen{};
		screen.cbSize = sizeof(screen);
		if (!GetMonitorInfoW(MonitorFromWindow(owner, MONITOR_DEFAULTTONEAREST), &screen)) return;
		monitorName = screen.szDevice;
		const RECT r = screen.rcMonitor;
		WNDCLASSW wc{};
		wc.hInstance = GetModuleHandleW(nullptr);
		wc.lpfnWndProc = proc;
		wc.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH);
		wc.lpszClassName = L"Arcadia.PowerOn";
		if (!RegisterClassW(&wc) && GetLastError() != ERROR_CLASS_ALREADY_EXISTS) return;
		hwnd = CreateWindowExW(WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TOPMOST | WS_EX_LAYERED,
			wc.lpszClassName, L"", WS_POPUP, r.left, r.top, r.right-r.left, r.bottom-r.top,
			nullptr, nullptr, wc.hInstance, nullptr);
		if (hwnd) {
			SetLayeredWindowAttributes(hwnd, 0, 255, LWA_ALPHA);
			SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(this));
			if (SUCCEEDED(CoCreateInstance(CLSID_TaskbarList, nullptr, CLSCTX_INPROC_SERVER,
					IID_PPV_ARGS(&taskbar))) && SUCCEEDED(taskbar->HrInit()))
				taskbar->MarkFullscreenWindow(hwnd, TRUE);
			ShowWindow(hwnd, SW_SHOWNOACTIVATE);
			UpdateWindow(hwnd);
		}
	}

	void paint(const wchar_t* text = nullptr)
	{
		message = text;
		if (!hwnd) return;
		InvalidateRect(hwnd, nullptr, FALSE);
		UpdateWindow(hwnd);
	}

	~Cover()
	{
		if (hwnd) DestroyWindow(hwnd);
		taskbar.Reset();
		if (com) CoUninitialize();
	}
};

struct PowerOn::Stream {
	std::mutex mutex;
	std::condition_variable space;
	std::atomic<bool> cancel{false}, failed{false};
	Bytes audio;
	std::deque<Bytes> frames;
	unsigned next = 0;

	bool decode(const fs::path& file)
	{
		Decoder decoder;
		ComPtr<IMFSourceReader> sound, video;
		if (!decoder.reader(file, false, &sound) || !decoder.reader(file, true, &video))
			return false;
		bool end = false;
		while (!end && !cancel && audio.size() < pcmSize)
			if (!sample(sound.Get(), MF_SOURCE_READER_FIRST_AUDIO_STREAM, audio, end))
				return false;
		if (audio.size() < pcmSize) return false;
		audio.resize(pcmSize);
		sound.Reset();
		end = false;
		for (int count = 0; count < 120 && !cancel;) {
			if (end) return false;
			Bytes frame;
			if (!sample(video.Get(), MF_SOURCE_READER_FIRST_VIDEO_STREAM, frame, end))
				return false;
			if (frame.empty()) continue;
			if (frame.size() != width * height * 3 / 2) return false;
			std::unique_lock<std::mutex> lock(mutex);
			space.wait(lock, [this] { return cancel || frames.size() < 5; });
			if (cancel) return true;
			frames.push_back(std::move(frame));
			++count;
		}
		return true;
	}
};

void PowerOn::closeMedia()
{
	if (tv_pcm::enabled()) {
		if (cover_ && cover_->hwnd) RemovePropW(cover_->hwnd,L"Arcadia.TV.Intro.v1");
		privateIntro.stop();
	}
	if (stream_) {
		{
			std::lock_guard<std::mutex> lock(stream_->mutex);
			stream_->cancel = true;
		}
		stream_->space.notify_one();
		stream_.reset();
	}
	if (audio_) {
		SDL_ClearQueuedAudio(audio_);
		SDL_CloseAudioDevice(audio_);
		SDL_QuitSubSystem(SDL_INIT_AUDIO);
		audio_ = 0;
		trace("audio-closed");
	}
	if (cover_) {
		cover_->pixels.clear();
		cover_->paint();
	}
}

void PowerOn::stop()
{
	closeMedia();
	cover_.reset();
	state_ = State::Idle;
}

bool PowerOn::updateVideo(uint64_t now)
{
	auto& stream = *stream_;
	if (stream.failed || (state_ == State::Loading && now - since_ > 2000)) {
		trace("decode-failed-or-timed-out");
		return false;
	}
	Bytes image;
	{
		std::lock_guard<std::mutex> lock(stream.mutex);
		if (state_ == State::Loading && stream.frames.size() < 2) return true;
		const unsigned wanted = state_ == State::Loading ? 0 : unsigned((now - since_) * 30 / 1000);
		while (stream.next <= wanted && !stream.frames.empty()) {
			image = std::move(stream.frames.front());
			stream.frames.pop_front();
			++stream.next;
		}
	}
	if (!image.empty()) {
		stream.space.notify_one();
		cover_->pixels.resize(width * height * 4);
		if (SDL_ConvertPixels(width, height, SDL_PIXELFORMAT_NV12, image.data(), width,
				SDL_PIXELFORMAT_BGRA32, cover_->pixels.data(), width * 4) < 0) return false;
		cover_->paint();
	}
	if (state_ == State::Loading) {
		if (tv_pcm::enabled()) {
			if (!privateIntro.start(rate) || !privateIntro.put(stream.audio.data(),int(stream.audio.size()))) return false;
			since_ = SDL_GetTicks64();
			state_ = State::Playing;
			trace("film-start");
			return true;
		}
		SDL_AudioSpec spec{};
		spec.freq = rate;
		spec.format = AUDIO_S16LSB;
		spec.channels = 2;
		spec.samples = 512;
		if (SDL_InitSubSystem(SDL_INIT_AUDIO) == 0) {
			audio_ = SDL_OpenAudioDevice(nullptr, 0, &spec, nullptr, 0);
			if (!audio_) SDL_QuitSubSystem(SDL_INIT_AUDIO);
		}
		if (!audio_ || SDL_QueueAudio(audio_, stream.audio.data(), Uint32(stream.audio.size())) < 0) {
			trace("audio-unavailable");
			return false;
		}
		SDL_PauseAudioDevice(audio_, 0);
		since_ = SDL_GetTicks64();
		state_ = State::Playing;
		trace("film-start");
		return true;
	}
	return now - since_ < duration ||
		(now - since_ < duration + 250 && (tv_pcm::enabled() ? privateIntro.queued() : SDL_GetQueuedAudioSize(audio_)) != 0);
}

void PowerOn::draw(App& app, SDL_Window* window)
{
	const uint64_t now = SDL_GetTicks64();
	const auto size = ImGui::GetIO().DisplaySize;
	auto* draw = ImGui::GetBackgroundDrawList();
	draw->AddRectFilled({0,0}, size, IM_COL32_BLACK);
	ImGui::SetMouseCursor(ImGuiMouseCursor_None);
	const bool held = ImGui::IsKeyDown(ImGuiKey_GamepadStart) || ImGui::IsKeyDown(ImGuiKey_GamepadFaceDown) ||
	                  ImGui::IsKeyDown(ImGuiKey_Escape);
	if (state_ == State::Idle) {
		since_ = now;
		armed_ = false;
		visible_ = 0;
		consoleId_ = app.introConsole().id;
		cover_ = std::make_shared<Cover>(window);
		cover_->fullscreen = streaming::tvActive() || emulatorStartsFullscreen(app.introConsole());
		// Delegated launches still wait for neutral input and protect the
		// desktop until the emulator owns a stable window. No local decoder.
		if (!cover_->hwnd || app.opening() != App::Opening::Launcher) {
			trace(app.opening() == App::Opening::Emulator ? "intro-delegated" : "cover-unavailable");
			state_ = State::Release;
			neutral_ = 0;
			return;
		}
		if (tv_pcm::enabled()) SetPropW(cover_->hwnd,L"Arcadia.TV.Intro.v1",reinterpret_cast<HANDLE>(1));
		state_ = State::Loading;
		stream_ = std::make_shared<Stream>();
		auto file = paths::exeDir() / "assets" / "branding" / "power-on.mp4";
		trace("intro-pending");
		// A stalled reader must not block the UI on skip or shutdown.
		std::thread([stream = stream_, file] {
			try { stream->failed = !stream->decode(file); }
			catch (...) { stream->failed = true; }
		}).detach();
	}
	DWORD front = 0;
	GetWindowThreadProcessId(GetForegroundWindow(), &front);
	if (cover_->hwnd && front) {
		bool show = (tv_pcm::enabled() && !app.emulatorRunning()) || front == GetCurrentProcessId() || (app.emulatorRunning() && front == app.emulatorPid());
		if (show != bool(IsWindowVisible(cover_->hwnd)))
			ShowWindow(cover_->hwnd, show ? SW_SHOWNOACTIVATE : SW_HIDE);
	}
	if (state_ == State::Loading || state_ == State::Playing) {
		const bool skip = armed_ && held && (tv_pcm::enabled() || (SDL_GetWindowFlags(window) & SDL_WINDOW_INPUT_FOCUS));
		if (!held) armed_ = true;
		if (skip || !updateVideo(now)) {
			trace(skip ? "skip-pressed" : "film-ended");
			closeMedia();
			state_ = State::Release;
			neutral_ = 0;
			since_ = SDL_GetTicks64();
			return;
		}

		return;
	}
	if (state_ == State::Release) {
		if (ImGui::IsKeyPressed(ImGuiKey_GamepadFaceRight, false)) {
			app.cancelIntro();
			stop();
			return;
		}
		if (held || ImGui::IsKeyDown(ImGuiKey_Enter))
			neutral_ = 0;
		else if (!neutral_)
			neutral_ = now;
		if (neutral_ && now - neutral_ >= 50) {
			trace("controls-released");
			// Keep the cover text-free until the emulator owns a stable window.
			if (cover_->message) cover_->paint();
			app.finishIntro(reinterpret_cast<uintptr_t>(cover_->hwnd));
			if (!app.emulatorRunning()) {
				trace("launch-failed");
				stop();
				return;
			}
			state_ = State::Starting;
			since_ = SDL_GetTicks64();
			trace("emulator-start", app.emulatorPid());
		} else if (now - since_ > 500)
			cover_->paint(L"Release buttons to continue     B  Cancel");
		return;
	}
	if (!app.emulatorRunning()) {
		stop();
		return;
	}
	WindowSearch search{app.emulatorPid()};
	EnumWindows(findGameWindow, reinterpret_cast<LPARAM>(&search));
	// An emulator can replace its startup window when the renderer starts.
	// Only uncover a stable window belonging to this launch.
	if (now - since_ > 10000) {
		trace("window-timeout", search.pid);
		stop();
		return;
	}
	// Coppermine shows a temporary window before entering fullscreen.
	// A saved fullscreen preference can fail, so bound the wait for a resize.
	if (search.window && (!cover_->fullscreen || fillsMonitor(search.window) || now - since_ > 3500)) {
		if (cover_->candidate != search.window) {
			cover_->candidate = search.window;
			if (cover_->modeChanged && cover_->taskbar && fillsMonitor(search.window))
				cover_->taskbar->MarkFullscreenWindow(search.window, TRUE);
			visible_ = now;
			if (!tv_pcm::enabled() && front == GetCurrentProcessId()) SetForegroundWindow(search.window);
			trace("emulator-visible", search.pid);
		}
		if (cover_->modeChanged && now - since_ < 3500 && taskbarAbove(search.window)) {
			visible_ = now;
			return;
		}
		if (now - visible_ < 150) return;
		DwmFlush();
		trace("cover-down", search.pid);
		stop();
	} else {
		cover_->candidate = nullptr;
	}
}
