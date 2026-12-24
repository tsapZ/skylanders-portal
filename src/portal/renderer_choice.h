#pragma once
// Which renderer a start of the game really uses, from the player's choice and what could be loaded
// (portal_rex/settings_schema.h asks it with the settings' values). No SDK here, for the unit test.

#include <string_view>

namespace skylanders::portal {

struct RendererChoice {
  std::string_view backend;       // gpu_backend: any, d3d12, vulkan or native
  std::string_view plugin;        // gpu_plugin: empty, xenos or native (by hand)
  bool native_left_out = false;   // native was chosen but couldn't be loaded: the standard renderer runs
  bool has_d3d12 = true;          // Windows
};

constexpr bool NativeChosen(const RendererChoice& c) { return c.backend == "native" || c.plugin == "native"; }

constexpr bool RunsNative(const RendererChoice& c) { return NativeChosen(c) && !c.native_left_out; }

// The backend for the standard renderer. In native's place "any" (Direct3D 12 where there is one), not Vulkan: native
// is left out because Vulkan didn't work.
constexpr std::string_view StandardBackend(const RendererChoice& c) {
  return NativeChosen(c) ? std::string_view("any") : c.backend;
}

constexpr bool RunsVulkan(const RendererChoice& c) {
  return !c.has_d3d12 || RunsNative(c) || StandardBackend(c) == "vulkan";
}

// Whether the SDK's texture patches (button prompts, sharper pictures) work: in the standard renderer with Direct3D 12
// and in the native one, not in the standard one with Vulkan.
constexpr bool PatchesTextures(const RendererChoice& c) { return RunsNative(c) || !RunsVulkan(c); }

}  // namespace skylanders::portal
