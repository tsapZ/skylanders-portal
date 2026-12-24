#include "portal/ui_pictures.h"

#include <algorithm>

#include "alchemy/xenos_dxt.h"
#include "portal/enlarge_picture.h"
#include "portal/prompt_icons.h"

namespace skylanders::portal {
namespace {

#include "portal/ui_pictures_giants.inc"
#include "portal/ui_pictures_imaginators.inc"
#include "portal/ui_pictures_spyros_adventure.inc"
#include "portal/ui_pictures_superchargers.inc"
#include "portal/ui_pictures_swap_force.inc"
#include "portal/ui_pictures_trap_team.inc"

// Twice as large. The games draw these pictures at 0.9 to 1.8 times their size (1080p to 4K) and sample only the largest level,
// so a picture four times as large would be made smaller again without smoothing, and its edges had stairs in Giants.
constexpr int kFactor = 2;
constexpr int kLargest = 256;

// `from` made smaller to `width` x `height` (at least half its size), bilinear, by its opacity.
std::vector<uint8_t> Smaller(const std::vector<uint8_t>& from, int from_width, int from_height, int width, int height) {
  std::vector<uint8_t> to(size_t(width) * height * 4);
  for (int y = 0; y < height; ++y) {
    const float at_y = std::clamp((float(y) + 0.5f) * float(from_height) / float(height) - 0.5f, 0.0f, float(from_height - 1));
    const int y0 = int(at_y), y1 = std::min(y0 + 1, from_height - 1);
    const float fy = at_y - float(y0);
    for (int x = 0; x < width; ++x) {
      const float at_x = std::clamp((float(x) + 0.5f) * float(from_width) / float(width) - 0.5f, 0.0f, float(from_width - 1));
      const int x0 = int(at_x), x1 = std::min(x0 + 1, from_width - 1);
      const float fx = at_x - float(x0);
      const struct {
        int x, y;
        float share;
      } texels[4] = {{x0, y0, (1 - fx) * (1 - fy)}, {x1, y0, fx * (1 - fy)}, {x0, y1, (1 - fx) * fy}, {x1, y1, fx * fy}};
      float sum[3] = {}, plain[3] = {}, alpha = 0;
      for (const auto& t : texels) {
        const uint8_t* p = &from[(size_t(t.y) * from_width + t.x) * 4];
        const float a = t.share * float(p[3]);
        alpha += a;
        for (int c = 0; c < 3; ++c) {
          sum[c] += a * float(p[c]);
          plain[c] += t.share * float(p[c]);
        }
      }
      uint8_t* out = &to[(size_t(y) * width + x) * 4];
      for (int c = 0; c < 3; ++c) {
        out[c] = uint8_t(std::clamp((alpha > 0 ? sum[c] / alpha : plain[c]) + 0.5f, 0.0f, 255.0f));
      }
      out[3] = uint8_t(std::clamp(alpha + 0.5f, 0.0f, 255.0f));
    }
  }
  return to;
}

}  // namespace

std::span<const UiPicture> UiPicturesOf(std::string_view game) {
  if (game == "Spyro's Adventure") return kSpyrosAdventure;
  if (game == "Giants") return kGiants;
  if (game == "Swap Force") return kSwapForce;
  if (game == "Trap Team") return kTrapTeam;
  if (game == "SuperChargers") return kSuperChargers;
  if (game == "Imaginators") return kImaginators;
  return {};
}

std::vector<uint8_t> SharperDds(const uint8_t* blocks, size_t size, int width, int height) {
  if (width < 1 || height < 1 || width > kLargest || height > kLargest) return {};
  const auto picture = alchemy::DecodeDxt(blocks, size, width, height, alchemy::Dxt::kDxt5);
  if (!picture) return {};
  // A DXT5 texture's sides are multiples of 4: Giants' faces, 201 texels wide, become 404.
  const int to_width = (width * kFactor + 3) / 4 * 4, to_height = (height * kFactor + 3) / 4 * 4;
  const bool fits = to_width == width * kFactor && to_height == height * kFactor;
  const int factor = fits ? kFactor : kFactor * 2;
  std::vector<uint8_t> large = EnlargePicture(picture->pixels, width, height, factor);
  if (large.empty()) return {};
  if (!fits) large = Smaller(large, width * factor, height * factor, to_width, to_height);
  return EncodeDdsDxt5(large, to_width, to_height);
}

}  // namespace skylanders::portal
