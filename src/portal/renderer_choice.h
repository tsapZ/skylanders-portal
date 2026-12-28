#pragma once
// Which renderer a start of the game really uses, from the player's choice and what could be loaded
// (portal_rex/settings_schema.h asks it with the settings' values). No SDK here, for the unit test.

#include <string>
#include <string_view>

#include "portal/texts.h"

namespace skylanders::portal {

struct RendererChoice {
  std::string_view backend;       // gpu_backend: any, d3d12, vulkan or native
  std::string_view plugin;        // gpu_plugin: empty, xenos or native (by hand)
  bool native_left_out = false;   // native was chosen but couldn't be loaded: the standard renderer runs
  bool has_d3d12 = true;          // Windows
  bool automatic_native = false;  // automatic_renderer: Automatic takes the native renderer
  bool card_chosen = false;       // the player picked a graphics card for Direct3D 12 (d3d12_adapter)
  bool vulkan_left_out = false;   // vulkan was chosen, but its last start showed no picture: Direct3D 12 runs this time
};

constexpr bool NativeChosen(const RendererChoice& c) { return c.backend == "native" || c.plugin == "native"; }

// Automatic takes the native renderer here. Not when the player picked a card: Vulkan counts them in another order, and the
// setting is Direct3D 12's only.
constexpr bool AutomaticTakesNative(const RendererChoice& c) {
  return c.automatic_native && (c.backend.empty() || c.backend == "any") && c.plugin.empty() &&
         !(c.has_d3d12 && c.card_chosen);
}

// The native renderer is asked for, by the player or by Automatic.
constexpr bool WantsNative(const RendererChoice& c) { return NativeChosen(c) || AutomaticTakesNative(c); }

constexpr bool RunsNative(const RendererChoice& c) { return WantsNative(c) && !c.native_left_out; }

// The backend for the standard renderer. In native's place "any" (Direct3D 12 where there is one), not Vulkan: native
// is left out because Vulkan didn't work. The same when the standard renderer's Vulkan is left out itself.
constexpr std::string_view StandardBackend(const RendererChoice& c) {
  return WantsNative(c) || c.vulkan_left_out ? std::string_view("any") : c.backend;
}

constexpr bool RunsVulkan(const RendererChoice& c) {
  return !c.has_d3d12 || RunsNative(c) || StandardBackend(c) == "vulkan";
}

// Whether the SDK's texture patches (button prompts, sharper pictures) work: in the standard renderer with Direct3D 12
// and in the native one, not in the standard one with Vulkan.
constexpr bool PatchesTextures(const RendererChoice& c) { return RunsNative(c) || !RunsVulkan(c); }

// Why the standard renderer runs in the native one's place, or Direct3D 12 in Vulkan's.
enum class LeftOut {
  kNoVulkan,  // the PC has no Vulkan at all
  kUnable,    // it has no graphics card or driver that can do it
  kFailed,    // it failed in a start or a session before
};

// The one line on the screen that tells the player, in his language. `native` (the one left out, also the standard Vulkan)
// and `standard` are the renderers' names in the menu, `where` the place of the setting ("F4 > Graphics > DirectX or Vulkan"). Empty when there is nothing to
// tell: he never asked for Vulkan, and this PC has none.
inline std::string LeftOutNote(LeftOut why, bool by_hand, bool german, const std::string& native,
                               const std::string& standard, const std::string& where) {
  if (why == LeftOut::kNoVulkan && !by_hand) return {};
  if (why != LeftOut::kFailed) {
    return texts::Fill(texts::Pick(german, "%s can't run on this PC, so the game uses %s",
                                   "%s geht auf diesem PC nicht, das Spiel nutzt %s"),
                       {native, standard});
  }
  if (by_hand) {  // only this start: the next one tries it again
    return texts::Fill(texts::Pick(german, "%s did not start, so this time the game uses %s (%s)",
                                   "%s ist nicht gestartet, diesmal l\xC3\xA4uft %s (%s)"),
                       {native, standard, where});
  }
  return texts::Fill(texts::Pick(german, "%s stopped working last time, so the game uses %s now (%s)",
                                 "%s ist beim letzten Mal ausgefallen, das Spiel nutzt jetzt %s (%s)"),
                     {native, standard, where});
}

// A renderer's name without what stands behind it in brackets in the menu ("New Vulkan (experimental)").
inline std::string PlainName(const std::string& name) { return name.substr(0, name.find(" (")); }

}  // namespace skylanders::portal
