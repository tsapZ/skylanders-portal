#pragma once

// The picture presets of the games' F4 > Graphics (Fastest, Performance, Full HD, Quality, Best, As on the console): what each
// one sets, and which one the settings are now. A preset is named only when the settings are exactly its own, else the
// row says "Custom": until December 2026 "Performance" was shown for 1x with any scene size, also for the 1280x720 a
// new setup started with, which draws up to one and a half times the pixels the preset does. The setups write the same
// values (installer/weak_gpu.iss, installer/linux-setup.sh).

#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace skylanders {

struct Picture {
  std::string scale;   // resolution_scale
  std::string effect;  // present_effect
  std::string scene;   // scene_size, empty: the size the game has on the console
};

// What an option stands for; an empty scale for a name that isn't a preset. small_scene: the game's own size for
// "Fastest", a little under the console's ("960x544", in Spyro's Adventure "1024x576").
inline Picture PictureOfPreset(std::string_view name, std::string_view small_scene) {
  if (name == "fastest") return {"1", "bilinear", std::string(small_scene)};
  if (name == "performance") return {"1", "fsr", ""};
  // About 1080p: the small scene at 2x is 1920x1088 (Spyro's Adventure 2048x1152), text and menus stay at 2x. Measured on an RX
  // 6800 XT (2026-12-24, hub, uncapped): 65 % of Quality's graphics time in Swap Force, 69 % in Trap Team.
  if (name == "fullhd") return {"2", "fsr", std::string(small_scene)};
  if (name == "quality") return {"2", "fsr", "1280x720"};
  if (name == "best") return {"3", "fsr", "1280x720"};
  if (name == "console") return {"1", "bilinear", ""};
  return {};
}

// The same as settings to store (the game adds what else its "As on the console" sets).
inline std::vector<std::pair<std::string, std::string>> SettingsOfPreset(std::string_view name,
                                                                         std::string_view small_scene) {
  const Picture p = PictureOfPreset(name, small_scene);
  if (p.scale.empty()) return {};
  return {{"resolution_scale", p.scale}, {"present_effect", p.effect}, {"scene_size", p.scene}};
}

// The preset the settings are now, or empty (the menu then says "Custom"). The frame rate limit belongs to "As on the
// console" only: any other preset stays itself at 30 FPS.
inline std::string PresetOfPicture(const Picture& now, std::string_view frame_rate_limit,
                                   std::string_view small_scene) {
  for (const char* name : {"fastest", "performance", "fullhd", "quality", "best", "console"}) {
    const Picture p = PictureOfPreset(name, small_scene);
    if (now.scale != p.scale || now.effect != p.effect || now.scene != p.scene) continue;
    if (std::string_view(name) == "console" && frame_rate_limit != "30") continue;
    return name;
  }
  return {};
}

}  // namespace skylanders
