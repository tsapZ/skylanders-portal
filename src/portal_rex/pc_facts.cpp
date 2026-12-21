#include "portal_rex/pc_facts.h"

#include <cmath>
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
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

}  // namespace skylanders
