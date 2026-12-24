// Which renderer runs, and what depends on it (portal/renderer_choice.h).
#include "portal/renderer_choice.h"

#include "test_util.h"

using skylanders::portal::PatchesTextures;
using skylanders::portal::RendererChoice;
using skylanders::portal::RunsNative;
using skylanders::portal::RunsVulkan;
using skylanders::portal::StandardBackend;

int main() {
  // Windows, the standard renderer.
  for (const char* backend : {"any", "d3d12", ""}) {
    const RendererChoice c{backend, ""};
    CHECK(!RunsNative(c));
    CHECK(!RunsVulkan(c));
    CHECK(PatchesTextures(c));
    CHECK(StandardBackend(c) == backend);
  }
  const RendererChoice vulkan{"vulkan", "xenos"};
  CHECK(!RunsNative(vulkan));
  CHECK(RunsVulkan(vulkan));
  CHECK(!PatchesTextures(vulkan));
  CHECK(StandardBackend(vulkan) == "vulkan");

  // Native, chosen in the menu or by hand: Vulkan, but it patches textures.
  for (const RendererChoice c : {RendererChoice{"native", ""}, RendererChoice{"any", "native"},
                                 RendererChoice{"d3d12", "native"}, RendererChoice{"vulkan", "native"}}) {
    CHECK(RunsNative(c));
    CHECK(RunsVulkan(c));
    CHECK(PatchesTextures(c));

    // Left out: Direct3D 12 in its place, so nothing may take it for Vulkan any more.
    RendererChoice left_out = c;
    left_out.native_left_out = true;
    CHECK(!RunsNative(left_out));
    CHECK(!RunsVulkan(left_out));
    CHECK(PatchesTextures(left_out));
    CHECK(StandardBackend(left_out) == "any");

    // Linux: the standard renderer has only Vulkan.
    left_out.has_d3d12 = false;
    CHECK(!RunsNative(left_out));
    CHECK(RunsVulkan(left_out));
    CHECK(!PatchesTextures(left_out));
  }
  CHECK(RunsVulkan({"any", "", false, false}));
  CHECK(!PatchesTextures({"any", "", false, false}));
  CHECK(PatchesTextures({"native", "", false, false}));
  return Finish("renderer_choice");
}
