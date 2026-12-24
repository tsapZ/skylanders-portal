#include "portal_rex/button_prompts.h"

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/graphics/texture_patch.h>
#include <rex/logging.h>

#include "portal/prompt_icons.h"
#include "portal/prompt_tables.h"
#include "portal_rex/input_pictures.h"
#include "portal_rex/png_file.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/settings_schema.h"
#include "portal_rex/sharper_pictures.h"

REXCVAR_DEFINE_STRING(button_prompts, "auto", "Input",
                      "The button prompts the game shows: auto (those of the controller used last: "
                      "PlayStation or Nintendo, else the game's own), xbox (the game's own), playstation or "
                      "nintendo (our own icons in their place; Direct3D 12 only); read at start");

namespace skylanders {
namespace {

using portal::PromptAtlas;
using portal::PromptStyle;
using portal::PromptTexture;

// 256x256: the games' own are 128x128, and the menus show them at up to about twice that at 1440p.
constexpr int kIconSize = 256;
// The atlases at 4x their size: their buttons are 38-53 texels, about 20-40 pixels on a 1080p screen.
constexpr int kAtlasScale = 4;

std::atomic<bool> g_auto{false};
std::atomic<PromptStyle> g_style{PromptStyle::kPlayStation};

// assets/prompts_playstation/*.png as bytes (CMakeLists.txt makes the include from them): kArt_cross, kArt_circle, ...
#include "prompt_art_png.inc"

// The PlayStation buttons drawn by Laytonator2 (Core of Light #112, CC BY 4.0; assets/README.md) in place of the ones
// prompt_icons draws, before the first prompt loads; the d-pad stays ours (the set has none). A picture that doesn't
// decode keeps ours.
void UsePlayStationArt() {
  struct Art {
    portal::PromptButton button;
    const uint8_t* png;
    size_t size;
  };
  using portal::PromptButton;
  const Art arts[] = {
      {PromptButton::kA, kArt_cross, sizeof(kArt_cross)},
      {PromptButton::kB, kArt_circle, sizeof(kArt_circle)},
      {PromptButton::kX, kArt_square, sizeof(kArt_square)},
      {PromptButton::kY, kArt_triangle, sizeof(kArt_triangle)},
      {PromptButton::kStart, kArt_start, sizeof(kArt_start)},
      {PromptButton::kBack, kArt_select, sizeof(kArt_select)},
      {PromptButton::kLB, kArt_l1, sizeof(kArt_l1)},
      {PromptButton::kRB, kArt_r1, sizeof(kArt_r1)},
      {PromptButton::kLT, kArt_l2, sizeof(kArt_l2)},
      {PromptButton::kRT, kArt_r2, sizeof(kArt_r2)},
      {PromptButton::kLS, kArt_l3, sizeof(kArt_l3)},
      {PromptButton::kRS, kArt_r3, sizeof(kArt_r3)},
  };
  int used = 0;
  for (const Art& art : arts) {
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    if (!DecodePng(art.png, art.size, width, height, rgba)) continue;
    portal::SetPromptArt(PromptStyle::kPlayStation, art.button, std::move(rgba), width, height);
    ++used;
  }
  if (used != int(std::size(arts))) {
    REXLOG_WARN("Button prompts: {} of {} PlayStation pictures decoded", used, std::size(arts));
  }
}

// auto: the style shown now, as an int (a PromptStyle, or -1 for the game's own Xbox prompts).
std::atomic<int> g_auto_style{-1};

int StyleOfPad(const std::string& name) {
  switch (input_pictures::PadKindOf(name)) {
    case input_pictures::PadKind::kPlayStation:
      return int(PromptStyle::kPlayStation);
    case input_pictures::PadKind::kNintendo:
      return int(PromptStyle::kNintendo);
    default:  // an XInput pad (Xbox, Steam Input, DS4Windows) is named as one and keeps the game's own
      return -1;
  }
}

const char* StyleText(int style) {
  return style < 0 ? "the game's own" : style == int(PromptStyle::kPlayStation) ? "playstation" : "nintendo";
}

// FollowLastPad's thread, stopped at exit (StopFollowing): it reads menu_input's devices, which the static destructors
// take away (code review 2026-12-06).
std::mutex g_follow_mutex;
std::condition_variable g_follow_wake;
bool g_follow_stop = false;  // guarded by g_follow_mutex
std::thread g_follow;

// auto, after the first choice: the controller that pressed a button last decides (Core of Light #183: a DualShock 3
// in slot 1 kept PlayStation prompts for the whole session while another pad was played). Looked at four times a
// second on a thread of its own (menu_input::LastPadName takes a lock). Another kind takes over only once it was the
// last one pressed for 2 s, so two players with different controllers don't make the prompts flip back and forth
// (each change draws every prompt texture again: RefreshTexturePatches, they load anew at the SDK's next frame).
constexpr int kSteadySamples = 8;  // 2 s at 250 ms
void FollowLastPad() {
  int candidate = g_auto_style.load();
  int steady = 0;
  std::unique_lock lock(g_follow_mutex);
  while (!g_follow_wake.wait_for(lock, std::chrono::milliseconds(250), [] { return g_follow_stop; })) {
    lock.unlock();
    const std::string name = menu_input::LastPadName();
    const int style = name.empty() ? g_auto_style.load() : StyleOfPad(name);
    if (style == g_auto_style.load()) {
      steady = 0;
    } else if (style != candidate) {
      candidate = style;
      steady = 1;
    } else if (++steady >= kSteadySamples) {
      steady = 0;
      g_auto_style.store(style);
      REXLOG_INFO("Button prompts: automatic, {} pressed last for 2 s -> {}", name, StyleText(style));
      rex::graphics::RefreshTexturePatches();
    }
    lock.lock();
  }
}

void StopFollowing() {
  {
    std::lock_guard lock(g_follow_mutex);
    g_follow_stop = true;
  }
  g_follow_wake.notify_all();
  if (g_follow.joinable()) g_follow.join();
}

// The style to draw: the setting's, or with auto first the one of the controller that came first, chosen when the
// first prompt loads (the controllers are known by then), then the one of the controller that pressed a button last
// (FollowLastPad). None: the game's own Xbox prompts.
std::optional<PromptStyle> StyleNow() {
  if (!g_auto.load()) return g_style.load();
  static std::once_flag once;
  std::call_once(once, [] {
    // The first prompts load a few seconds after start, maybe before a pad has announced itself: up to 2 s for one,
    // on a replacement worker only (the game shows its own texture meanwhile), never on the GPU thread.
    const std::string async = rex::cvar::GetFlagByName("texture_replace_async");
    const bool may_wait = async != "false" && async != "0";
    std::string name;
    for (int tries = 0;; ++tries) {
      uint32_t first = UINT32_MAX;
      for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
        if (device.keyboard || device.guest || device.slot >= first) continue;  // the host's own pads name the prompts
        first = device.slot;
        name = device.name;
      }
      if (!name.empty() || !may_wait || tries >= 20) break;
      std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    const int style = StyleOfPad(name);
    g_auto_style.store(style);
    REXLOG_INFO("Button prompts: automatic, {} -> {}", name.empty() ? std::string("no controller") : name,
                StyleText(style));
    // Registered after g_follow was made, so it runs before g_follow's destructor (which would end the program on a
    // thread still running).
    g_follow = std::thread(FollowLastPad);
    std::atexit(StopFollowing);
  });
  const int style = g_auto_style.load();
  if (style < 0) return std::nullopt;
  return PromptStyle(style);
}

// The SDK's texture patches (rex/graphics/texture_patch.h): `user` is the table entry. They run on a replacement
// worker.
bool PatchTexture(uint64_t, uint32_t width, uint32_t height, const uint8_t* data, size_t size, std::vector<uint8_t>& dds,
                  void* user) {
  const PromptTexture& t = *static_cast<const PromptTexture*>(user);
  if (width != t.width || height != t.height) return false;
  const std::optional<PromptStyle> style = StyleNow();
  if (!style) return MakeSharper(width, height, data, size, dds);  // the game's own, with smooth edges
  dds = portal::EncodeDdsDxt5(portal::DrawPromptIcon(*style, t.button, kIconSize, t.flipped), kIconSize);
  return !dds.empty();
}

bool PatchAtlas(uint64_t, uint32_t width, uint32_t height, const uint8_t* data, size_t size, std::vector<uint8_t>& dds,
                void* user) {
  const PromptAtlas& atlas = *static_cast<const PromptAtlas*>(user);
  if (width != atlas.width || height != atlas.height || size != size_t(width) * height * 4) return false;
  const std::optional<PromptStyle> style = StyleNow();
  if (!style) return false;
  dds = portal::PatchButtonAtlas(data, int(width), int(height), atlas.cells, *style, kAtlasScale);
  return !dds.empty();
}

}  // namespace

bool HasButtonPrompts(std::string_view game) {
  return !portal::PromptTexturesOf(game).empty() || !portal::PromptAtlasesOf(game).empty();
}

void UseButtonPrompts(std::string_view game) {
  // The Nintendo layout (pad_layout, Core of Light #95) swaps A/B and X/Y on Nintendo pads, so their prompts go by label.
  portal::SetNintendoLettersByLabel(rex::cvar::GetFlagByName("pad_layout") == "nintendo");
  const std::string setting = REXCVAR_GET(button_prompts);
  if (setting == "playstation") {
    g_style.store(PromptStyle::kPlayStation);
  } else if (setting == "nintendo") {
    g_style.store(PromptStyle::kNintendo);
  } else if (setting == "auto") {
    g_auto.store(true);
  } else {
    return;  // xbox: the game's own
  }
  if (!HasButtonPrompts(game)) {
    if (!g_auto.load()) REXLOG_INFO("Button prompts: none known for {}, the game's own stay", game);
    return;
  }
  // The games' own setting (gpu_backend: any = Direct3D 12 where there is one, d3d12, vulkan, native): the SDK
  // replaces textures in its Direct3D 12 texture cache only; the native renderer (settings_schema.h) is Vulkan,
  // and so is its fallback.
  if (VulkanRenderer()) {
    REXLOG_INFO("Button prompts: the Vulkan renderer can't replace textures, the game's own stay");
    return;
  }
  if (g_auto.load() || g_style.load() == PromptStyle::kPlayStation) UsePlayStationArt();
  const std::span<const PromptTexture> textures = portal::PromptTexturesOf(game);
  for (const PromptTexture& t : textures) {
    rex::graphics::RegisterTexturePatch(t.hash, t.width, t.height, &PatchTexture, const_cast<PromptTexture*>(&t));
  }
  const std::span<const PromptAtlas> atlases = portal::PromptAtlasesOf(game);
  for (const PromptAtlas& atlas : atlases) {
    rex::graphics::RegisterTexturePatch(atlas.hash, atlas.width, atlas.height, &PatchAtlas,
                                        const_cast<PromptAtlas*>(&atlas));
  }
  REXLOG_INFO("Button prompts: {} ({} prompt textures, {} button atlases, redrawn as they load)", setting,
              textures.size(), atlases.size());
}

void AddButtonPromptsSetting(SettingsPage& page, std::string_view game) {
  if (!HasButtonPrompts(game)) return;
  Setting s{"button_prompts", "Button prompts", "Tastensymbole",
            "Which buttons the game's prompts show. Automatic: those of the controller that pressed a button "
            "last (a PlayStation or Nintendo one; others, and pads through Steam Input, show Xbox). Nintendo's "
            "go by position: the bottom button is B. The PlayStation icons are by Laytonator2, the others this "
            "project's own. Takes effect when the game "
            "starts again; with the Vulkan renderer the game keeps its own.",
            "Welche Tasten die Hinweise des Spiels zeigen. Automatisch: die des Controllers, der zuletzt eine "
            "Taste gedr\xC3\xBC" "ckt hat (PlayStation oder Nintendo; andere und Controller \xC3\xBC" "ber Steam Input zeigen "
            "Xbox). Nintendo nach Lage: die untere Taste ist B. Die PlayStation-Symbole sind von Laytonator2, die "
            "anderen eigene dieses Projekts. Wirkt beim "
            "n\xC3\xA4" "chsten Spielstart; mit dem Vulkan-Renderer bleiben die des Spiels.",
            {{"auto", "Automatic", "Automatisch"},
             {"xbox", "Xbox", "Xbox"},
             {"playstation", "PlayStation", "PlayStation"},
             {"nintendo", "Nintendo", "Nintendo"}}};
  s.restart = true;
  page.settings.push_back(std::move(s));
}

}  // namespace skylanders
