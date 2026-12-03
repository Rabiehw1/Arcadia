// SPDX-License-Identifier: GPL-2.0-or-later
#include "settings-host.h"
#include "app.h"
#include "desk.h"
#include <SDL.h>
#include <imgui.h>
#ifdef _WIN32
#include <SDL_syswm.h>
#include <windows.h>

struct WindowSearch {
  DWORD pid;
  HWND found;
};

static BOOL CALLBACK findEmulator(HWND window, LPARAM parameter) {
  auto &search = *reinterpret_cast<WindowSearch *>(parameter);
  DWORD pid = 0;
  GetWindowThreadProcessId(window, &pid);
  if (pid == search.pid && IsWindowVisible(window) &&
      !GetWindow(window, GW_OWNER) &&
      !(GetWindowLongPtrW(window, GWL_EXSTYLE) & WS_EX_TOOLWINDOW)) {
    search.found = window;
    return FALSE;
  }
  return TRUE;
}
#endif

void SettingsHost::reset() { *this = SettingsHost{}; }

void SettingsHost::close() {
  closing_ = true;
#ifdef _WIN32
  DWORD owner = 0;
  HWND child = static_cast<HWND>(child_);
  if (child && GetWindowThreadProcessId(child, &owner) && owner == pid_ &&
      IsWindowEnabled(child)) {
    PostMessageW(child, WM_CLOSE, 0, 0);
    closing_ = false;
  }
#endif
}

void SettingsHost::draw(App &app, SDL_Window *window) {
#ifdef _WIN32
  if (pid_ != app.emulatorPid()) {
    reset();
    pid_ = app.emulatorPid();
  }
  auto *vp = ImGui::GetMainViewport();
  ImGui::SetNextWindowPos(vp->WorkPos);
  ImGui::SetNextWindowSize(vp->WorkSize);
  ImGui::Begin("Emulator settings", nullptr,
               ImGuiWindowFlags_NoDecoration |
                   ImGuiWindowFlags_NoSavedSettings);
  if (ImGui::Button("Return to Arcadia"))
    close();
  ImGui::SameLine();
  desk::text(desk::Face::Strong, app.runningName() + " settings");
  ImGui::TextWrapped("Open Settings below. Apply changes in the emulator "
                     "before returning to Arcadia.");
  ImGui::Separator();
  const ImVec2 pos = ImGui::GetCursorScreenPos();
  const ImVec2 size = ImGui::GetContentRegionAvail();
  SDL_SysWMinfo wm{};
  SDL_VERSION(&wm.version);
  HWND parent = SDL_GetWindowWMInfo(window, &wm) ? wm.info.win.window : nullptr;
  HWND child = static_cast<HWND>(child_);
  DWORD owner = 0;
  if (!child || !GetWindowThreadProcessId(child, &owner) || owner != pid_) {
    WindowSearch search{pid_, nullptr};
    EnumWindows(findEmulator, reinterpret_cast<LPARAM>(&search));
    child_ = child = search.found;
    detached_ = false;
    if (child && parent) {
      const auto style = GetWindowLongPtrW(child, GWL_STYLE);
      SetWindowLongPtrW(child, GWL_STYLE,
                        (style & ~(WS_POPUP | WS_OVERLAPPEDWINDOW)) | WS_CHILD);
      SetLastError(0);
      if (!SetParent(child, parent) && GetLastError() != 0) {
        SetWindowLongPtrW(child, GWL_STYLE, style);
        detached_ = true;
      } else {
        SetWindowLongPtrW(parent, GWL_STYLE,
                          GetWindowLongPtrW(parent, GWL_STYLE) |
                              WS_CLIPCHILDREN);
        SetWindowPos(child, nullptr, 0, 0, 0, 0,
                     SWP_NOSIZE | SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE |
                         SWP_FRAMECHANGED | SWP_ASYNCWINDOWPOS);
      }
    } else if (child)
      detached_ = true;
  }
  if (closing_ && child)
    close();
  if (!child)
    ImGui::TextUnformatted("Waiting for the emulator window...");
  else if (detached_)
    ImGui::TextUnformatted(
        "Windows opened the emulator settings in a separate window.");
  else if (parent) {
    RECT client{}, actual{};
    GetClientRect(parent, &client);
    const float sx = client.right / vp->Size.x, sy = client.bottom / vp->Size.y;
    const int x = int((pos.x - vp->Pos.x) * sx),
              y = int((pos.y - vp->Pos.y) * sy);
    const int w = int(size.x * sx), h = int(size.y * sy);
    GetWindowRect(child, &actual);
    MapWindowPoints(HWND_DESKTOP, parent, reinterpret_cast<POINT *>(&actual),
                    2);
    if (w > 0 && h > 0 &&
        (actual.left != x || actual.top != y || actual.right - x != w ||
         actual.bottom - y != h))
      SetWindowPos(child, nullptr, x, y, w, h,
                   SWP_NOACTIVATE | SWP_NOZORDER | SWP_ASYNCWINDOWPOS);
  }
  ImGui::End();
#endif
}
