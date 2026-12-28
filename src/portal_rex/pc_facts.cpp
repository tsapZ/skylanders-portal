#include "portal_rex/pc_facts.h"

#include <cmath>
#include <cstdio>

#if defined(_WIN32)
#include <cwchar>

#include <windows.h>

#include <dxgi1_4.h>
#include <wrl/client.h>
#else
#include <SDL3/SDL.h>
#endif

namespace skylanders {
namespace {

void AddScreen(std::string& text, int width, int height, double hz, bool main) {
  if (width <= 0 || height <= 0) return;
  char line[96];
  if (hz > 1.0) {  // 0 and 1 are Windows' "the hardware's default"
    std::snprintf(line, sizeof(line), "%dx%d at %d Hz%s", width, height, int(std::lround(hz)), main ? " (main)" : "");
  } else {
    std::snprintf(line, sizeof(line), "%dx%d%s", width, height, main ? " (main)" : "");
  }
  text += (text.empty() ? "" : ", ") + std::string(line);
}

}  // namespace

std::string ScreensText() {
  std::string text;
#if defined(_WIN32)
  EnumDisplayMonitors(
      nullptr, nullptr,
      [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
        MONITORINFOEXW info = {};
        info.cbSize = sizeof(info);
        DEVMODEW mode = {};
        mode.dmSize = sizeof(mode);
        if (GetMonitorInfoW(monitor, &info) && EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) {
          AddScreen(*reinterpret_cast<std::string*>(data), int(mode.dmPelsWidth), int(mode.dmPelsHeight),
                    double(mode.dmDisplayFrequency), (info.dwFlags & MONITORINFOF_PRIMARY) != 0);
        }
        return TRUE;
      },
      reinterpret_cast<LPARAM>(&text));
#else
  int count = 0;
  if (SDL_DisplayID* displays = SDL_GetDisplays(&count)) {
    const SDL_DisplayID main = SDL_GetPrimaryDisplay();
    for (int i = 0; i < count; ++i) {
      if (const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(displays[i])) {
        AddScreen(text, mode->w, mode->h, double(mode->refresh_rate), displays[i] == main);
      }
    }
    SDL_free(displays);
  }
#endif
  return text;
}

std::string HelpersText() {
#if defined(_WIN32)
  // Only these names are looked for, so the report never lists what else runs on the PC.
  static constexpr struct {
    const wchar_t* module;
    const char* name;
  } kHelpers[] = {
      {L"RTSSHooks64.dll", "RivaTuner"},
      {L"GameOverlayRenderer64.dll", "Steam overlay"},
      {L"DiscordHook64.dll", "Discord overlay"},
      {L"nvspcap64.dll", "NVIDIA overlay"},
      {L"graphics-hook64.dll", "OBS game capture"},
      {L"ReShade64.dll", "ReShade"},
      {L"SpecialK64.dll", "Special K"},
      {L"renderdoc.dll", "RenderDoc"},
  };
  std::string text;
  for (const auto& helper : kHelpers) {
    if (GetModuleHandleW(helper.module)) text += (text.empty() ? "" : ", ") + std::string(helper.name);
  }
  return text.empty() ? "none" : text;
#else
  return {};
#endif
}

portal::CardMemory GraphicsCardMemory() {
  portal::CardMemory most;
#if defined(_WIN32)
  // Windows counts for each process and card, whichever renderer asked for the memory, so the SDK isn't needed: the card
  // this game uses the most memory of is the one it draws with (a laptop's other one only shows the picture).
  using Microsoft::WRL::ComPtr;
  const HMODULE dxgi = LoadLibraryExW(L"dxgi.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);  // stays loaded
  const auto create =
      dxgi ? reinterpret_cast<decltype(&CreateDXGIFactory1)>(GetProcAddress(dxgi, "CreateDXGIFactory1")) : nullptr;
  ComPtr<IDXGIFactory1> factory;
  if (!create || FAILED(create(IID_PPV_ARGS(&factory)))) return most;
  ComPtr<IDXGIAdapter1> adapter;
  for (UINT i = 0; SUCCEEDED(factory->EnumAdapters1(i, adapter.ReleaseAndGetAddressOf())); ++i) {
    DXGI_ADAPTER_DESC1 desc = {};
    DXGI_QUERY_VIDEO_MEMORY_INFO own = {}, shared = {};
    ComPtr<IDXGIAdapter3> counted;
    if (FAILED(adapter->GetDesc1(&desc)) || FAILED(adapter.As(&counted)) ||
        FAILED(counted->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_LOCAL, &own)) || own.CurrentUsage <= most.used) {
      continue;
    }
    counted->QueryVideoMemoryInfo(0, DXGI_MEMORY_SEGMENT_GROUP_NON_LOCAL, &shared);
    most = {desc.DedicatedVideoMemory, own.CurrentUsage, own.Budget, shared.CurrentUsage};
  }
#endif
  return most;
}

portal::PixelSize GameWindowSize() {
  portal::PixelSize size;
#if defined(_WIN32)
  // The window is SDL's, found as in title_icon.cpp.
  EnumWindows(
      [](HWND window, LPARAM out) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        wchar_t window_class[16] = {};
        RECT inside = {};
        if (pid != GetCurrentProcessId() || GetWindow(window, GW_OWNER) || !GetClassNameW(window, window_class, 16) ||
            std::wcscmp(window_class, L"SDL_app") != 0 || !GetClientRect(window, &inside)) {
          return TRUE;
        }
        *reinterpret_cast<portal::PixelSize*>(out) = {int(inside.right), int(inside.bottom)};
        return FALSE;
      },
      reinterpret_cast<LPARAM>(&size));
#else
  int count = 0;
  if (SDL_Window** windows = SDL_GetWindows(&count)) {
    for (int i = 0; i < count && !size; ++i) {
      if (!SDL_GetWindowParent(windows[i])) SDL_GetWindowSizeInPixels(windows[i], &size.width, &size.height);
    }
    SDL_free(windows);
  }
#endif
  return size;
}

}  // namespace skylanders
