#include "portal/ui_pictures.h"

#include "alchemy/xenos_dxt.h"
#include "portal/enlarge_picture.h"
#include "portal/prompt_icons.h"

namespace skylanders::portal {
namespace {

#include "portal/ui_pictures_giants.inc"
#include "portal/ui_pictures_spyros_adventure.inc"
#include "portal/ui_pictures_trap_team.inc"

// 4: a side that isn't a multiple of 4 (Giants' faces are 201 texels wide) becomes one, which a DXT5 texture needs.
constexpr int kFactor = 4;
constexpr int kLargest = 256;

}  // namespace

std::span<const UiPicture> UiPicturesOf(std::string_view game) {
  if (game == "Spyro's Adventure") return kSpyrosAdventure;
  if (game == "Giants") return kGiants;
  if (game == "Trap Team") return kTrapTeam;
  return {};
}

std::vector<uint8_t> SharperDds(const uint8_t* blocks, size_t size, int width, int height) {
  if (width < 1 || height < 1 || width > kLargest || height > kLargest) return {};
  const auto picture = alchemy::DecodeDxt(blocks, size, width, height, alchemy::Dxt::kDxt5);
  if (!picture) return {};
  const std::vector<uint8_t> large = EnlargePicture(picture->pixels, width, height, kFactor);
  if (large.empty()) return {};
  return EncodeDdsDxt5(large, width * kFactor, height * kFactor);
}

}  // namespace skylanders::portal
