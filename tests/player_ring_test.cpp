// player_ring: player 3's and 4's ring made from player 1's (Spyro's Adventure). The picture here is made up: a
// white arc open at the bottom, a red glow in the middle and two white blocks as letters, as the game's ring is laid
// out; none of the game's pixels.

#include <cmath>
#include <cstdint>

#include "portal/player_ring.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

constexpr int kSize = 128;

uint8_t* At(RingImage& img, int x, int y) { return &img.rgba[(size_t(y) * img.width + x) * 4]; }
const uint8_t* At(const RingImage& img, int x, int y) { return &img.rgba[(size_t(y) * img.width + x) * 4]; }

void Set(RingImage& img, int x, int y, uint8_t r, uint8_t g, uint8_t b, uint8_t a) {
  uint8_t* p = At(img, x, y);
  p[0] = r, p[1] = g, p[2] = b, p[3] = a;
}

bool White(const uint8_t* p) { return p[3] > 100 && p[0] > 200 && p[1] > 200 && p[2] > 200; }

RingImage MadeUpRing(bool letters) {
  RingImage img;
  img.width = img.height = kSize;
  img.rgba.assign(size_t(kSize) * kSize * 4, 0);
  const float c = (kSize - 1) / 2.0f;
  for (int y = 0; y < kSize; ++y) {
    for (int x = 0; x < kSize; ++x) {
      const float r = std::hypot(x - c, y - c);
      const float angle = std::atan2(y - c, x - c) * 180.0f / 3.14159265f;  // y down: the bottom is +90
      Set(img, x, y, 132, 0, 0, 0);
      if (r < 44) Set(img, x, y, 180, 0, 0, uint8_t(120 * (1 - r / 44)));
      if (r >= 52 && r <= 55 && std::abs(angle - 90) > 40) Set(img, x, y, 255, 255, 255, 153);
    }
  }
  if (letters) {
    for (int y = 103; y <= 121; ++y) {
      for (int x = 53; x <= 61; ++x) Set(img, x, y, 255, 255, 255, 153);  // "P"
      for (int x = 67; x <= 73; ++x) Set(img, x, y, 255, 255, 255, 153);  // "1"
    }
  }
  return img;
}

}  // namespace

int main() {
  const RingImage p1 = MadeUpRing(true);

  const auto p3 = MakePlayerRing(p1, 3);
  CHECK(p3.has_value());
  if (p3) {
    CHECK(p3->width == kSize && p3->height == kSize);
    // No red glow left anywhere it shows.
    int red = 0;
    for (int y = 0; y < kSize; ++y) {
      for (int x = 0; x < kSize; ++x) {
        const uint8_t* p = At(*p3, x, y);
        if (p[3] > 30 && p[0] > p[1] + 40 && p[0] > p[2] + 40) ++red;
      }
    }
    CHECK(red == 0);
    // The middle glows blue, as much as before.
    const uint8_t* mid = At(*p3, 64, 64);
    CHECK(mid[2] > mid[0] + 50);
    CHECK(mid[3] == At(p1, 64, 64)[3]);
    // The arc stays white with its alpha (top and sides, far from the letters).
    CHECK(White(At(*p3, 64, 10)) && At(*p3, 64, 10)[3] == 153);
    CHECK(White(At(*p3, 10, 64)) && At(*p3, 10, 64)[3] == 153);
    // New letters in the old ones' box, not the old blocks.
    int white_in_box = 0, same = 0, old_white = 0;
    for (int y = 103; y <= 121; ++y) {
      for (int x = 53; x <= 73; ++x) {
        const bool now = White(At(*p3, x, y)), before = White(At(p1, x, y));
        white_in_box += now;
        old_white += before;
        same += now == before;
      }
    }
    CHECK(white_in_box > 20);
    CHECK(same < 21 * 19);  // something changed in the box
    CHECK(white_in_box != old_white);
    // Beside the letters, in the gap's glow ring: no leftover white from the old blocks' edges.
    CHECK(!White(At(*p3, 50, 112)));
  }

  // Player 4: yellow.
  const auto p4 = MakePlayerRing(p1, 4);
  CHECK(p4.has_value());
  if (p4) {
    const uint8_t* mid = At(*p4, 64, 64);
    CHECK(mid[0] > mid[2] + 50 && mid[1] > mid[2] + 50);
  }

  // Not for players 1, 2 or 5; not for a picture without letters or with the wrong size.
  CHECK(!MakePlayerRing(p1, 1).has_value());
  CHECK(!MakePlayerRing(p1, 2).has_value());
  CHECK(!MakePlayerRing(p1, 5).has_value());
  CHECK(!MakePlayerRing(MadeUpRing(false), 3).has_value());
  RingImage broken = p1;
  broken.rgba.resize(10);
  CHECK(!MakePlayerRing(broken, 3).has_value());
  CHECK(!MakePlayerRing(RingImage{}, 3).has_value());

  // White off the arc that isn't in its gap: no ring (the letters' box would reach over the arc).
  RingImage stray = p1;
  for (int y = 20; y <= 24; ++y) {
    for (int x = 20; x <= 24; ++x) Set(stray, x, y, 255, 255, 255, 153);
  }
  CHECK(!MakePlayerRing(stray, 3).has_value());
  // Letters too small for the new ones (two pixels high): no ring rather than mirrored ones.
  RingImage tiny = MadeUpRing(false);
  for (int x = 58; x <= 68; ++x) {
    Set(tiny, x, 110, 255, 255, 255, 153);
    Set(tiny, x, 111, 255, 255, 255, 153);
  }
  CHECK(!MakePlayerRing(tiny, 3).has_value());
  // Letters off the middle (inside the arc, clear of it, left of the gap): no ring.
  RingImage aside = MadeUpRing(false);
  for (int y = 80; y <= 98; ++y) {
    for (int x = 40; x <= 46; ++x) Set(aside, x, y, 255, 255, 255, 153);
  }
  CHECK(!MakePlayerRing(aside, 3).has_value());

  // Colours.
  CHECK(PlayerRingColour(3).b > PlayerRingColour(3).r);
  CHECK(PlayerRingColour(4).r > PlayerRingColour(4).b);

  return Finish("player_ring");
}
