// picture_size: what the Resolution row says the game draws, and a report's line about the graphics memory.

#include "portal/picture_size.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  CHECK((SizeIn("1280x720") == PixelSize{1280, 720}));
  CHECK((SizeIn("Original (1040x620)") == PixelSize{1040, 620}));
  CHECK((SizeIn("4x (5120x2880)") == PixelSize{5120, 2880}));
  CHECK(!SizeIn(""));
  CHECK(!SizeIn("2x (1440p)"));
  CHECK(!SizeIn("x720"));
  CHECK(!SizeIn("0x720"));
  CHECK(!SizeIn("99999999999x99999999999"));

  const PixelSize full{1280, 720}, console{1040, 620}, small{960, 544};
  // The report behind it: 4x with the full base resolution.
  CHECK((DrawnSize(full, console, true, 4) == PixelSize{5120, 2880}));
  // An empty scene_size is the console's.
  CHECK((DrawnSize({}, console, true, 2) == PixelSize{2080, 1240}));
  // The standard Vulkan renderer: a larger scene stays the console's, a smaller one is drawn.
  CHECK((DrawnSize(full, console, false, 2) == PixelSize{2080, 1240}));
  CHECK((DrawnSize(small, console, false, 2) == PixelSize{1920, 1088}));
  // Without the console's size there is still the chosen one; without both, nothing.
  CHECK((DrawnSize(full, {}, false, 1) == full));
  CHECK(!DrawnSize({}, {}, true, 3));
  // A value that is no number counts as 1x.
  CHECK((DrawnSize(full, console, true, 0) == full));

  constexpr uint64_t kMb = 1024 * 1024;
  CHECK(GraphicsMemoryText({4096 * kMb, 3900 * kMb, 3300 * kMb, 1200 * kMb}, "1280x720", "4", {5120, 2880}, {1366, 768}) ==
        "4096 MB on the card, 3900 MB used by the game (3300 MB allowed) and 1200 MB of the PC's; "
        "3D scene 1280x720 at 4x, picture 5120x2880, window 1366x768");
  // Not Windows: the sizes alone.
  CHECK(GraphicsMemoryText({}, "", "2", {}, {1280, 800}) == "3D scene of the console at 2x, window 1280x800");

  return Finish("picture_size");
}
