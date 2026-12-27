#include "portal_rex/closing.h"

#include <atomic>
#include <chrono>
#include <thread>

#include <rex/logging.h>

#include "dev/input_script.h"
#include "portal/finish_once.h"
#include "portal_rex/no_healing.h"
#include "portal_rex/photo_mode.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_rex.h"
#include "portal_rex/problem_note.h"
#include "portal_rex/run_rules.h"
#include "portal_rex/settings_menu.h"

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace skylanders {

namespace {

// The toy's save has its own limits in these (portal_rex.cpp kToySaveLimit, kToySaveLongest). Windows gives a program five
// seconds when it shuts down.
constexpr std::chrono::milliseconds kClosingLimit{8500}, kHurryLimit{4500};
constexpr std::chrono::milliseconds kPicturesLimit{2000}, kPhotosLimit{4000};  // a photo at 4x is packed for some seconds

// For tests: `close` in an input script closes the window as the player does; `quit` is a sudden end, like a crash.
struct CloseCommand {
  CloseCommand() {
    dev::RegisterScriptCommand("close", [](const std::string&) {
      REXLOG_INFO("Input script: close");
      CloseGameWindow();
    });
  }
} g_close_command;

#if defined(_WIN32)
LRESULT CALLBACK ShutdownWindowProc(HWND window, UINT message, WPARAM wparam, LPARAM lparam) {
  if (message == WM_QUERYENDSESSION) return TRUE;
  if (message == WM_ENDSESSION) {
    if (wparam) FinishBeforeClosing("Windows shuts down", true);
    return 0;
  }
  return DefWindowProcW(window, message, wparam, lparam);
}
#endif

}  // namespace

void FinishBeforeClosing(const char* why, bool hurry) {
  static portal::FinishOnce once;
  static std::atomic<bool> said{false};
  const auto begin = std::chrono::steady_clock::now();
  const bool through = once.Run(
      portal::ClosingWork{[hurry] { FinishRealToySaves(hurry); }, [hurry] {
                            FinishFigureSaves(hurry);
                            SaveFigureFilesNow();
                          },
                          // The Game mode page may still be open; first, as it can turn No healing on.
                          [] {
                            run::KeepModePage();
                            run::KeepRun();
                            run::KeepHealth();
                          },
                          &TurnRealPortalLightsOff},
      hurry ? kHurryLimit : kClosingLimit);
  // After the toys, and not when Windows shuts down: a report written just now keeps its pictures.
  if (!hurry && !FinishProblemPictures(kPicturesLimit)) {
    REXLOG_WARN("Closing ({}): a picture of the problem report was not finished in time", why);
  }
  if (!hurry && !FinishPhotos(kPhotosLimit)) {
    REXLOG_WARN("Closing ({}): a picture of the photo mode was not finished in time", why);
  }
  if (said.exchange(true)) return;
  const auto took = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - begin);
  if (through) {
    REXLOG_INFO("Closing ({}): the figures, the real portal and the health finished after {} ms", why, took.count());
  } else {
    REXLOG_WARN("Closing ({}): not finished after {} ms, closing all the same", why, took.count());
  }
}

void WatchForWindowsShutdown() {
#if defined(_WIN32)
  static std::atomic<bool> started{false};
  if (started.exchange(true)) return;
  // SDL answers neither message, so a hidden window of its own; on a thread of its own, as the game's may be busy.
  std::thread([] {
    WNDCLASSEXW window_class{sizeof(window_class)};
    window_class.lpfnWndProc = ShutdownWindowProc;
    window_class.hInstance = GetModuleHandleW(nullptr);
    window_class.lpszClassName = L"SkylandersShutdownWatch";
    if (!RegisterClassExW(&window_class) ||
        !CreateWindowExW(WS_EX_TOOLWINDOW, window_class.lpszClassName, L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr,
                         window_class.hInstance, nullptr)) {
      REXLOG_WARN("Closing: a shutdown of Windows can't be seen (error {})", GetLastError());
      return;
    }
    MSG message;
    while (GetMessageW(&message, nullptr, 0, 0) > 0) DispatchMessageW(&message);
  }).detach();
#endif
}

}  // namespace skylanders
