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
// How long a second copy keeps looking for the first one's window, or for the folder to come free, before it says
// so. Long on purpose (code review 2026-12-13): a first copy claims the folder well before the SDK opens its window
// (a first start, a cold disk, a busy PC), and a copy that is closing has no window any more but still its claim
// for a few seconds (saves, the portal); a player who quits and starts again at once meets that one. Linux has no
// window to look for, only a closing copy to wait out.
#if defined(_WIN32)
constexpr int kOtherCopyWaitMs = 30000;
#else
constexpr int kOtherCopyWaitMs = 10000;
#endif
// A holder run as administrator: its window can't be found (no process id), only its end waited for, which a closing
// copy reaches in a few seconds; then the message says why (code review 2026-12-14: 30 s and "it may hang" before).
constexpr int kDeniedWaitMs = 8000;
constexpr int kPollMs = 250;
// A copy that is closing still shows its window for a moment after the player closed it (2026-12-13 test: 0.4 s): its
// window counts as "the game is running" only when it is still there this long after it was first seen, with the
// folder still held. A double-clicked running game comes to the front that much later.
#if defined(_WIN32)
constexpr int kWindowGraceMs = 1500;
#endif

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

// The game's own window: visible, top level, not owned by another window, not a dialog (an error box made with no
// owner window is top level and unowned too, code review 2026-12-14: it must not count as the running game).
BOOL CALLBACK FindGameWindow(HWND window, LPARAM param) {
  auto* search = reinterpret_cast<WindowSearch*>(param);
  DWORD owner = 0;
  GetWindowThreadProcessId(window, &owner);
  if (owner != search->pid || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) return TRUE;
  wchar_t window_class[16] = L"";
  GetClassNameW(window, window_class, 16);
  if (wcscmp(window_class, L"#32770") == 0) return TRUE;  // the dialog class (message boxes)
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

enum class OtherCopy { kEnded, kInFront, kNotSeen };

// Waits for the copy that holds the folder: its window in front (Windows), or the folder free again because that copy
// ended (then this process holds it). `pid`: the holder's process id, 0 while unknown (it may not be written yet when
// two starts meet, and an elevated copy's claim can't be read at all).
OtherCopy WaitForOtherCopy(const std::filesystem::path& data_folder, uint32_t pid, int wait_ms) {
  (void)pid;  // Linux: no window to look for
  int window_seen = -1;  // when the holder's window was first seen, in ms into the wait (-1: not now)
  for (int waited = 0; waited < wait_ms; waited += kPollMs) {
#if defined(_WIN32)
    if (pid) {
      WindowSearch search;
      search.pid = pid;
      EnumWindows(FindGameWindow, reinterpret_cast<LPARAM>(&search));
      if (!search.window) {
        window_seen = -1;
      } else if (window_seen < 0) {
        window_seen = waited;
      } else if (waited - window_seen >= kWindowGraceMs) {
        // The folder may have come free since the last poll (the holder ended meanwhile): then this copy runs, and
        // no window of the ending one comes to the front (code review 2026-12-14).
        if (ClaimDataFolder(data_folder).ours) return OtherCopy::kEnded;
        if (IsIconic(search.window)) ShowWindow(search.window, SW_RESTORE);
        SetForegroundWindow(search.window);
        return OtherCopy::kInFront;
      }
    }
#else
    (void)window_seen;
#endif
    std::this_thread::sleep_for(std::chrono::milliseconds(kPollMs));
    const OneCopyClaim claim = ClaimDataFolder(data_folder);
    if (claim.ours) return OtherCopy::kEnded;
    if (claim.other_pid) pid = claim.other_pid;
  }
  return OtherCopy::kNotSeen;
}

// Said when the holder neither showed a window nor ended in time. `denied`: it runs as administrator.
void SayAlreadyRunning(std::string_view game, bool denied) {
#if defined(_WIN32)
  const std::wstring name = Widen(game);
  const std::wstring text =
      denied ? name + L" is already running as administrator. Close it first, or start this one as administrator "
                      L"too.\n\n" +
                   name + L" läuft schon als Administrator. Beende es zuerst, oder starte dieses auch als "
                          L"Administrator."
             :
      name + L" is already running. If its window doesn't show up, it may be frozen: end it in Task Manager, then start "
             L"the game again.\n\n" +
      name + L" l\u00e4uft schon. Zeigt sich sein Fenster nicht, h\u00e4ngt es vielleicht: beende es im Task-Manager und "
             L"starte das Spiel dann noch einmal.";
  MessageBoxW(nullptr, text.c_str(), name.c_str(), MB_OK | MB_ICONINFORMATION);
#else
  (void)denied;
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
    claim = ClaimDataFolder(data_folder);
    if (claim.ours) return;
    if (!claim.other_pid || claim.other_pid == old) {
      // The old game still holds the folder after the wait: this one runs anyway, as a restart always did, and takes
      // the folder the moment it is free, so a later start still finds it held (code review 2026-12-13).
      std::thread([folder = data_folder] {
        while (!ClaimDataFolder(folder).ours) std::this_thread::sleep_for(std::chrono::seconds(1));
      }).detach();
      return;
    }
    // Another copy took the folder while the old one closed (the player started the game by hand meanwhile, code
    // review 2026-12-14): this restart is the second copy now, as below, not a second game on the same saves.
  }
  switch (WaitForOtherCopy(data_folder, claim.other_pid, claim.denied ? kDeniedWaitMs : kOtherCopyWaitMs)) {
    case OtherCopy::kEnded:
      return;
    case OtherCopy::kInFront:
      break;
    case OtherCopy::kNotSeen:
      SayAlreadyRunning(game, claim.denied);
      break;
  }
#if defined(_WIN32)
  ExitProcess(0);
#else
  _exit(0);
#endif
}

}  // namespace skylanders
