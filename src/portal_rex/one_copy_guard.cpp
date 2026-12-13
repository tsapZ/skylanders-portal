#include "portal_rex/one_copy_guard.h"

#include <chrono>
#include <cstdint>
#include <cstdio>
#include <string>
#include <thread>

#include <rex/cvar.h>

#include "portal/one_copy.h"
#include "portal_rex/settings_schema.h"

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#endif

REXCVAR_DECLARE(std::string, export_pictures);
REXCVAR_DECLARE(std::string, export_title_music);
REXCVAR_DECLARE(uint32_t, restart_wait_pid);

namespace skylanders {
namespace {

// The 20 s WaitForRestartedInstance gives the old game to close its saves and figure files.
constexpr int kRestartWaitMs = 20000;

void WaitForProcessToEnd(uint32_t pid) {
#if defined(_WIN32)
  if (HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
    WaitForSingleObject(old, kRestartWaitMs);
    CloseHandle(old);
  }
#else
  for (int waited = 0; waited < kRestartWaitMs; waited += 50) {
    if (kill(static_cast<pid_t>(pid), 0) != 0 && errno == ESRCH) return;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
#endif
}

#if defined(_WIN32)
struct WindowSearch {
  DWORD pid = 0;
  HWND window = nullptr;
};

// The game's own window: visible, top level, not owned by another window (a message box of the first copy is).
BOOL CALLBACK FindGameWindow(HWND window, LPARAM param) {
  auto* search = reinterpret_cast<WindowSearch*>(param);
  DWORD owner = 0;
  GetWindowThreadProcessId(window, &owner);
  if (owner != search->pid || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
  search->window = window;
  return FALSE;
}

std::wstring Widen(std::string_view utf8) {
  if (utf8.empty()) return {};
  const int size = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
  std::wstring wide(size > 0 ? size : 0, L'\0');
  if (size > 0) MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), wide.data(), size);
  return wide;
}
#endif

// The copy that holds the folder, in front; a message box when its window doesn't show.
void ShowOtherCopy(uint32_t pid, std::string_view game) {
#if defined(_WIN32)
  WindowSearch search;
  search.pid = pid;
  // The first copy may still be opening its window (two starts a second apart, as in the report).
  for (int i = 0; pid && i < 50 && !search.window; ++i) {
    EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
    if (!search.window) Sleep(100);
  }
  if (search.window) {
    if (IsIconic(search.window)) ShowWindow(search.window, SW_RESTORE);
    SetForegroundWindow(search.window);
    return;
  }
  const std::wstring name = Widen(game);
  const std::wstring text =
      name + L" is already running, but its window doesn't show. If it hangs, end it in Task Manager and start the "
             L"game again.\n\n" +
      name + L" läuft schon, aber sein Fenster zeigt sich nicht. Hängt es, beende es im Task-Manager und "
             L"starte das Spiel noch einmal.";
  MessageBoxW(nullptr, text.c_str(), name.c_str(), MB_OK | MB_ICONINFORMATION);
#else
  (void)pid;
  std::fprintf(stderr, "%.*s is already running on this data folder; this copy ends.\n",
               static_cast<int>(game.size()), game.data());
#endif
}

}  // namespace

void KeepOneCopy(const std::filesystem::path& data_folder, std::string_view game) {
  if (data_folder.empty() || SettingsSchemaRequested() || !REXCVAR_GET(export_pictures).empty() ||
      !REXCVAR_GET(export_title_music).empty()) {
    return;
  }
  OneCopyClaim claim = ClaimDataFolder(data_folder);
  if (claim.ours) return;
  if (const uint32_t old = REXCVAR_GET(restart_wait_pid)) {
    WaitForProcessToEnd(old);
    // Taken again or not: a restart always ends in a running game, as it did before the claim existed.
    ClaimDataFolder(data_folder);
    return;
  }
  // Two starts at the same moment: the first copy may not have written its process id yet.
  if (!claim.other_pid) {
    std::this_thread::sleep_for(std::chrono::milliseconds(200));
    claim = ClaimDataFolder(data_folder);
    if (claim.ours) return;
  }
  ShowOtherCopy(claim.other_pid, game);
#if defined(_WIN32)
  ExitProcess(0);
#else
  _exit(0);
#endif
}

}  // namespace skylanders
