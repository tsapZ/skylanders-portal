// Which renderer runs, and what depends on it (portal/renderer_choice.h).
#include "portal/renderer_choice.h"

#include "test_util.h"

using skylanders::portal::LeftOut;
using skylanders::portal::LeftOutNote;
using skylanders::portal::NativeChosen;
using skylanders::portal::PatchesTextures;
using skylanders::portal::PlainName;
using skylanders::portal::RendererChoice;
using skylanders::portal::RunsNative;
using skylanders::portal::RunsVulkan;
using skylanders::portal::StandardBackend;
using skylanders::portal::WantsNative;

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

  // Its last start showed no picture: Direct3D 12 this time, so everything that is Direct3D 12's works.
  RendererChoice no_vulkan = vulkan;
  no_vulkan.vulkan_left_out = true;
  CHECK(!RunsNative(no_vulkan));
  CHECK(!RunsVulkan(no_vulkan));
  CHECK(PatchesTextures(no_vulkan));
  CHECK(StandardBackend(no_vulkan) == "any");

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

  // Automatic takes native: only when nothing was chosen by hand.
  RendererChoice automatic{"any", ""};
  automatic.automatic_native = true;
  CHECK(WantsNative(automatic));
  CHECK(!NativeChosen(automatic));
  CHECK(RunsNative(automatic));
  CHECK(RunsVulkan(automatic));
  CHECK(PatchesTextures(automatic));
  CHECK(StandardBackend(automatic) == "any");
  for (const RendererChoice c : {RendererChoice{"d3d12", ""}, RendererChoice{"vulkan", ""}, RendererChoice{"any", "xenos"}}) {
    RendererChoice by_hand = c;
    by_hand.automatic_native = true;
    CHECK(!WantsNative(by_hand));
    CHECK(StandardBackend(by_hand) == c.backend);
  }
  RendererChoice no_setting{"", ""};
  no_setting.automatic_native = true;
  CHECK(RunsNative(no_setting));
  RendererChoice failed = automatic;
  failed.native_left_out = true;
  CHECK(!RunsNative(failed));
  CHECK(!RunsVulkan(failed));
  failed.has_d3d12 = false;
  CHECK(RunsVulkan(failed));
  // A card picked for Direct3D 12 keeps Direct3D 12; on Linux that setting means nothing, and a renderer chosen by hand stays.
  RendererChoice card = automatic;
  card.card_chosen = true;
  CHECK(!RunsNative(card));
  card.has_d3d12 = false;
  CHECK(RunsNative(card));
  RendererChoice native_card{"native", ""};
  native_card.card_chosen = true;
  CHECK(RunsNative(native_card));

  // What the player is told.
  const std::string where = "F4 > Graphics > DirectX or Vulkan";
  CHECK(LeftOutNote(LeftOut::kNoVulkan, false, false, "New Vulkan", "DirectX 12", where).empty());
  CHECK(LeftOutNote(LeftOut::kNoVulkan, true, false, "New Vulkan", "DirectX 12", where) ==
        "New Vulkan can't run on this PC, so the game uses DirectX 12");
  for (const bool german : {false, true}) {
    for (const bool by_hand : {false, true}) {
      const std::string unable = LeftOutNote(LeftOut::kUnable, by_hand, german, "New Vulkan", "DirectX 12", where);
      const std::string note = LeftOutNote(LeftOut::kFailed, by_hand, german, "New Vulkan", "DirectX 12", where);
      for (const std::string& text : {unable, note}) {
        CHECK(text.starts_with("New Vulkan "));
        CHECK(text.find("DirectX 12") != std::string::npos);
        CHECK(text.size() < 130);  // one line on the screen
      }
      CHECK(note.find(where) != std::string::npos);
    }
  }
  // The standard renderer's Vulkan uses the same sentence.
  CHECK(LeftOutNote(LeftOut::kFailed, true, false, "Vulkan", "DirectX 12", where) ==
        "Vulkan did not start, so this time the game uses DirectX 12 (F4 > Graphics > DirectX or Vulkan)");
  CHECK(PlainName("New Vulkan (experimental)") == "New Vulkan");
  CHECK(PlainName("DirectX 12") == "DirectX 12");
  return Finish("renderer_choice");
}
