#include "portal_rex/sharper_pictures.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <span>
#include <vector>

#include <rex/cvar.h>
#include <rex/graphics/texture_patch.h>
#include <rex/logging.h>

#include "portal/ui_pictures.h"
#include "portal_rex/settings_schema.h"

REXCVAR_DEFINE_BOOL(sharper_pictures, true, "GPU",
                    "The game's small 2D pictures (faces in the dialogue box, element signs, icons) are made larger with "
                    "smooth edges when they load; not with the standard Vulkan renderer; read at start");

namespace skylanders {
namespace {

std::atomic<uint32_t> g_made{0};
std::atomic<bool> g_on{false};

// Runs on a replacement worker of the SDK.
bool PatchPicture(uint64_t, uint32_t width, uint32_t height, const uint8_t* data, size_t size, std::vector<uint8_t>& dds,
                  void* user) {
  const portal::UiPicture& picture = *static_cast<const portal::UiPicture*>(user);
  return width == picture.width && height == picture.height && MakeSharper(width, height, data, size, dds);
}

}  // namespace

bool MakeSharper(uint32_t width, uint32_t height, const uint8_t* data, size_t size, std::vector<uint8_t>& dds) {
  if (!g_on.load()) return false;
  const auto start = std::chrono::steady_clock::now();
  dds = portal::SharperDds(data, size, int(width), int(height));
  if (dds.empty()) return false;
  // The first few in the log: that it works, and what one costs.
  if (g_made.fetch_add(1) < 3) {
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - start).count();
    REXLOG_INFO("Sharper pictures: one of {}x{} made twice as large in {} ms", width, height, ms);
  }
  return true;
}

void UseSharperPictures(std::string_view game) {
  const std::span<const portal::UiPicture> pictures = portal::UiPicturesOf(game);
  if (pictures.empty()) return;
  if (!REXCVAR_GET(sharper_pictures)) {
    REXLOG_INFO("Sharper pictures: off (sharper_pictures = false)");
    return;
  }
  if (!TexturePatchesWork()) {
    REXLOG_INFO("Sharper pictures: the standard Vulkan renderer can't replace textures, the game's own stay");
    return;
  }
  g_on.store(true);
  for (const portal::UiPicture& picture : pictures) {
    rex::graphics::RegisterTexturePatch(picture.hash, picture.width, picture.height, &PatchPicture,
                                        const_cast<portal::UiPicture*>(&picture), /*refresh=*/false);
  }
  REXLOG_INFO("Sharper pictures: {} known, each made larger as it loads", pictures.size());
}

}  // namespace skylanders
