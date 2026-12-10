#include "portal_rex/title_icon.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <cstring>
#include <cwchar>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

#include <fmt/format.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/kernel_state.h>
#include <rex/system/user_module.h>
#include <rex/system/util/xdbf_utils.h>
#include <rex/system/xmemory.h>
#include <rex/system/xtypes.h>
#include <rex/ui/windowed_app_context.h>

#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <SDL3/SDL.h>
#endif

// Core of Light #211 (2026-12-10): the games showed the build's own icon. The 360 icon is Activision's artwork, so
// the downloads can't carry it, but the player's own default.xex has it: its XDBF title image, a PNG (the SDK's init
// command writes the same block as title.png).
//
// The game's window is the SDK's SDL window, but the SDK's SDL is built into rexruntime.dll and this library links
// its own copy into the game's exe: that copy has no windows (SDL_GetWindows finds none, 2026-12-10 test). So on
// Windows the icon goes straight to the window: CreateIconFromResourceEx takes PNG data, WM_SETICON sets it. On other
// platforms SDL's calls are tried, which only finds the window where both share one SDL; else the log says so.

namespace skylanders {
namespace {

// Heap, never freed: the waiting thread is detached and may still be in its wait when the process ends, so its
// mutex and condition variable must outlive static destruction.
struct TitleIconState {
  std::mutex mutex;
  std::condition_variable wake;
  bool stop = false;  // under mutex; once true, nothing more is posted to the UI thread or logged by the thread
  std::atomic<bool> stopped{false};  // the same for the UI thread's tries, read without the mutex
  std::atomic<bool> done{false};     // set on the UI thread: the icon is set, or it can't be
  // What the last try waited for, for the waiting thread's log line (set on the UI thread; string literals only).
  std::atomic<const char*> waiting_for{"the first try"};
  rex::Runtime* runtime = nullptr;
  rex::ui::WindowedAppContext* app_context = nullptr;
  bool started = false;  // UI thread only
};
TitleIconState& State() {
  static TitleIconState* state = new TitleIconState;
  return *state;
}

// The PNG file signature: the title image is checked before anything reads it (an odd dump's block could be
// anything).
constexpr uint8_t kPngSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
// Far above a 360 title image (64 x 64, a few KB); a block this big isn't one.
constexpr size_t kMaxTitleImage = size_t(1) << 20;

// Sets the PNG as the icon of the game's windows. Returns how many took it; `windows` is how many were found, and
// `error` says why none took it.
#if defined(_WIN32)
int SetWindowIcons(const uint8_t* png, size_t size, int& windows, std::string& error) {
  // The game's windows: SDL's window class ("SDL_app", SDL_RegisterApp's default; the SDK doesn't name its own) in
  // this process, without an owner (dialogs have one).
  std::vector<HWND> found;
  EnumWindows(
      [](HWND window, LPARAM out) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        wchar_t window_class[16] = {};
        if (pid == GetCurrentProcessId() && !GetWindow(window, GW_OWNER) &&
            GetClassNameW(window, window_class, 16) > 0 && std::wcscmp(window_class, L"SDL_app") == 0) {
          reinterpret_cast<std::vector<HWND>*>(out)->push_back(window);
        }
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&found));
  windows = int(found.size());
  if (found.empty()) return 0;
  // Windows builds an icon straight from PNG data. The big one at the picture's own size (0 x 0; Windows scales it
  // for the taskbar and Alt+Tab), the small one (title bar) at the system's small icon size. They stay for the
  // window's lifetime, so they are never destroyed.
  PBYTE bits = const_cast<PBYTE>(png);
  const HICON large_icon = CreateIconFromResourceEx(bits, DWORD(size), TRUE, 0x00030000, 0, 0, LR_DEFAULTCOLOR);
  const HICON small_icon = CreateIconFromResourceEx(bits, DWORD(size), TRUE, 0x00030000, GetSystemMetrics(SM_CXSMICON),
                                                    GetSystemMetrics(SM_CYSMICON), LR_DEFAULTCOLOR);
  if (!large_icon && !small_icon) {
    error = fmt::format("Windows made no icon of it, error {}", GetLastError());
    return 0;
  }
  int set = 0;
  for (HWND window : found) {
    // On the UI thread, which owns the window, so this runs at once; the time limit only guards the unexpected.
    // (WM_SETICON's own result is the old icon, often none; only a failed send counts.)
    DWORD_PTR ignored = 0;
    bool sent = false;
    if (large_icon) {
      sent |= SendMessageTimeoutW(window, WM_SETICON, ICON_BIG, LPARAM(large_icon), SMTO_ABORTIFHUNG, 1000,
                                  &ignored) != 0;
    }
    if (small_icon) {
      sent |= SendMessageTimeoutW(window, WM_SETICON, ICON_SMALL, LPARAM(small_icon), SMTO_ABORTIFHUNG, 1000,
                                  &ignored) != 0;
    }
    if (sent) {
      ++set;
    } else {
      error = fmt::format("the window took no message, error {}", GetLastError());
    }
  }
  return set;
}
#else
int SetWindowIcons(const uint8_t* png, size_t size, int& windows, std::string& error) {
  int count = 0, set = 0;
  windows = 0;
  SDL_Window** all = SDL_GetWindows(&count);
  SDL_Surface* icon = nullptr;
  for (int i = 0; all && i < count; ++i) {
    if (SDL_GetWindowParent(all[i])) continue;  // popups keep theirs
    ++windows;
    if (!icon) {
      SDL_IOStream* io = SDL_IOFromConstMem(png, size);
      icon = io ? SDL_LoadPNG_IO(io, true) : nullptr;
      if (!icon) {
        error = fmt::format("it doesn't read as a picture: {}", SDL_GetError());
        break;
      }
    }
    // SDL keeps its own copy.
    if (SDL_SetWindowIcon(all[i], icon)) {
      ++set;
    } else {
      error = SDL_GetError();
    }
  }
  SDL_free(all);
  if (icon) SDL_DestroySurface(icon);
  return set;
}
#endif

// On the UI thread: the game's module is loaded there (ReXApp::LaunchModule, KernelState::SetExecutableModule), so
// reading it races with nothing, and the window belongs to that thread.
void TryTitleIcon() {
  TitleIconState& state = State();
  if (state.stopped || state.done) return;
  rex::system::KernelState* kernel = state.runtime ? state.runtime->kernel_state() : nullptr;
  if (!kernel) {
    state.waiting_for = "the kernel";
    return;
  }
  const auto module = kernel->GetExecutableModule();
  if (!module) {
    state.waiting_for = "the game's module";
    return;
  }
  // From here on one go: the SDK opens its window before it loads the module.
  state.done = true;
  // The title data, read as KernelState::module_xdbf reads it, but with the section's bounds at hand: the SDK's XDBF
  // reader takes an entry's offset as it stands, so the image's block is checked to lie inside the section.
  uint32_t section = 0, section_size = 0;
  if (XFAILED(module->GetSection(fmt::format("{:08X}", module->title_id()), &section, &section_size)) || !section ||
      !section_size) {
    REXLOG_INFO("Title icon: the exe has no title data; the window keeps its icon");
    return;
  }
  const uint8_t* begin = kernel->memory()->TranslateVirtual(section);
  const rex::system::util::XdbfGameData db(begin, section_size);
  const rex::system::util::XdbfBlock png = db.is_valid() ? db.icon() : rex::system::util::XdbfBlock{nullptr, 0};
  const uintptr_t at = reinterpret_cast<uintptr_t>(png.buffer), first = reinterpret_cast<uintptr_t>(begin);
  const char* refused = nullptr;
  if (!png) {
    refused = "the exe's title data has no title image";
  } else if (at < first || png.size > section_size || at - first > section_size - png.size) {
    refused = "the title image's entry points outside the title data";
  } else if (png.size > kMaxTitleImage) {
    refused = "the title image is far too big for an icon";
  } else if (png.size < sizeof(kPngSignature) || std::memcmp(png.buffer, kPngSignature, sizeof(kPngSignature)) != 0) {
    refused = "the title image isn't a PNG";
  }
  if (refused) {
    REXLOG_INFO("Title icon: {} ({} bytes); the window keeps its icon", refused, png ? png.size : 0);
    return;
  }
  int windows = 0;
  std::string error;
  if (SetWindowIcons(png.buffer, png.size, windows, error) > 0) {
    REXLOG_INFO("Title icon: the window shows the game's icon from its exe");
  } else if (windows == 0) {
    REXLOG_INFO("Title icon: no game window found to set it on; the window keeps its icon");
  } else {
    REXLOG_WARN("Title icon: the window didn't take the icon ({})", error);
  }
}

}  // namespace

void StartTitleIcon(rex::Runtime* runtime, rex::ui::WindowedAppContext* app_context) {
  TitleIconState& state = State();
  if (!runtime || !app_context || state.started) return;
  state.started = true;
  state.runtime = runtime;
  state.app_context = app_context;
  // A try a second on the UI thread until it is done: the module loads within seconds of this call (the SDK
  // launches it right after the game's setup, which calls this). After five minutes, nothing will come.
  std::thread([] {
    TitleIconState& state = State();
    constexpr int kTries = 300;
    for (int tries = 1; tries <= kTries && !state.done; ++tries) {
      std::unique_lock lock(state.mutex);
      if (state.wake.wait_for(lock, std::chrono::seconds(1), [&] { return state.stop; })) return;
      if (state.done) return;
      if (tries == 20) REXLOG_INFO("Title icon: still waiting for {}", state.waiting_for.load());
      // Posted under the mutex, so StopTitleIcon can't come between the check and the post. Fire and forget: this
      // only queues the call (the SDK runs queued calls with its queue's lock released) and never waits for the UI
      // thread.
      state.app_context->CallInUIThread([] { TryTitleIcon(); });
    }
    std::lock_guard lock(state.mutex);
    if (!state.stop && !state.done) {
      REXLOG_WARN("Title icon: gave up waiting for {}; the window keeps its icon", state.waiting_for.load());
    }
  }).detach();
}

void StopTitleIcon() {
  TitleIconState& state = State();
  {
    std::lock_guard lock(state.mutex);
    state.stop = true;
  }
  state.stopped = true;
  state.wake.notify_all();
}

}  // namespace skylanders
