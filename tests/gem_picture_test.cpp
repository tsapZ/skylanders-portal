// portal/gem_picture.h: the question mark for Soul Gems and the fetch constant that shows it.
#include "portal/gem_picture.h"

#include "test_util.h"

int main() {
  using namespace skylanders::portal;

  // Rows upside down, each row as it was.
  {
    std::vector<uint8_t> rgba(2 * 3 * 4);
    for (size_t i = 0; i < rgba.size(); ++i) rgba[i] = uint8_t(i);
    const std::vector<uint8_t> before = rgba;
    FlipRows(rgba, 2);
    CHECK(rgba[0] == 16 && rgba[7] == 23 && rgba[8] == 8 && rgba[16] == 0);
    FlipRows(rgba, 2);
    CHECK(rgba == before);
    FlipColumns(rgba, 2);
    CHECK(rgba[0] == 4 && rgba[3] == 7 && rgba[4] == 0 && rgba[8] == 12 && rgba[20] == 16);
    FlipColumns(rgba, 2);
    CHECK(rgba == before);
  }

  // A shape twice as high as wide on a page with something else beside it: in the middle, its proportions kept.
  {
    std::vector<uint8_t> page(100 * 60, 0);
    for (int y = 10; y < 50; ++y) {
      for (int x = 30; x < 50; ++x) page[size_t(y) * 100 + x] = 255;
      page[size_t(y) * 100 + 60] = 255;  // the next letter
    }
    const std::vector<uint8_t> out = ShapePicture(page, 100, 30, 10, 20, 40, 64, 0.5f, {200, 100, 50}, {1, 2, 3});
    const auto at = [&](int x, int y) { return &out[(size_t(y) * 64 + x) * 4]; };
    CHECK(out.size() == 64 * 64 * 4);
    CHECK(at(32, 32)[0] == 200 && at(32, 32)[1] == 100 && at(32, 32)[2] == 50 && at(32, 32)[3] == 255);
    CHECK(at(32, 17)[0] == 200 && at(32, 46)[0] == 200);  // 32 of 64 high
    CHECK(at(32, 14)[0] == 1 && at(32, 49)[0] == 1);
    CHECK(at(25, 32)[0] == 200 && at(38, 32)[0] == 200);  // 16 wide
    CHECK(at(22, 32)[0] == 1 && at(41, 32)[0] == 1 && at(0, 0)[2] == 3 && at(0, 0)[3] == 255);
    // Room around the letter in its cell changes nothing, an empty cell draws nothing.
    CHECK(ShapePicture(page, 100, 25, 2, 30, 58, 64, 0.5f, {200, 100, 50}, {1, 2, 3}) == out);
    CHECK(ShapePicture(page, 100, 0, 0, 20, 40, 64, 0.5f, {200, 100, 50}, {1, 2, 3})[(32 * 64 + 32) * 4] == 1);
    // A cell that isn't on the page draws nothing.
    CHECK(ShapePicture(page, 100, 90, 10, 20, 40, 64, 0.5f, {200, 100, 50}, {1, 2, 3})[(32 * 64 + 32) * 4] == 1);
    CHECK(ShapePicture(page, 100, 30, 30, 20, 40, 64, 0.5f, {200, 100, 50}, {1, 2, 3})[(32 * 64 + 32) * 4] == 1);
  }

  // The same letter cut out: its colour everywhere, only the letter covers.
  {
    std::vector<uint8_t> page(100 * 60, 0);
    for (int y = 10; y < 50; ++y) std::fill_n(page.begin() + y * 100 + 40, 20, uint8_t(255));
    std::vector<uint8_t> out = ShapePicture(page, 100, 40, 10, 20, 40, 64, 0.5f, {255, 255, 255}, {0, 0, 0});
    CutOut(out, {200, 100, 50});
    const auto at = [&](int x, int y) { return &out[(size_t(y) * 64 + size_t(x)) * 4]; };
    CHECK(at(32, 32)[0] == 200 && at(32, 32)[2] == 50 && at(32, 32)[3] == 255);
    CHECK(at(0, 0)[0] == 200 && at(0, 0)[3] == 0);
  }

  // An edge around a cut-out picture: the picture keeps its colour, two pixels beside it are the edge's, the rest stays clear.
  {
    std::vector<uint8_t> out(16 * 16 * 4, 0);
    for (size_t p = 0; p < out.size(); p += 4) out[p] = 255;
    out[(8 * 16 + 8) * 4 + 3] = 255;
    Edged(out, 16, 2, {10, 20, 30});
    const auto at = [&](int x, int y) { return &out[(size_t(y) * 16 + size_t(x)) * 4]; };
    CHECK(at(8, 8)[0] == 255 && at(8, 8)[1] == 0 && at(8, 8)[3] == 255);
    CHECK(at(10, 8)[0] == 10 && at(10, 8)[2] == 30 && at(10, 8)[3] == 255);
    CHECK(at(10, 10)[3] == 0 && at(11, 8)[3] == 0);
  }

  // A picture on a round plate: a 20 x 40 bar in a see-through 100 x 60 picture, half the side high.
  {
    std::vector<uint8_t> mark(100 * 60 * 4, 0);
    for (int y = 5; y < 45; ++y) {
      for (int x = 70; x < 90; ++x) {
        uint8_t* p = &mark[(size_t(y) * 100 + size_t(x)) * 4];
        p[0] = 200, p[1] = 100, p[2] = 50, p[3] = 255;
      }
    }
    const std::vector<uint8_t> out = PlatePicture(mark, 100, 60, 64, 0.5f, {1, 2, 3});
    const auto at = [&](int x, int y) { return &out[(size_t(y) * 64 + size_t(x)) * 4]; };
    CHECK(out.size() == 64 * 64 * 4);
    CHECK(at(32, 17)[0] == 200 && at(32, 46)[0] == 200 && at(32, 14)[0] == 1 && at(32, 49)[0] == 1);
    CHECK(at(25, 32)[1] == 100 && at(38, 32)[1] == 100 && at(22, 32)[1] == 2 && at(41, 32)[1] == 2);
    CHECK(at(32, 32)[3] == 255 && at(2, 32)[3] == 255 && at(32, 61)[3] == 255);  // the plate reaches the sides
    CHECK(at(0, 0)[3] == 0 && at(63, 63)[3] == 0 && at(5, 5)[3] == 0);           // but not the corners
    // Nothing visible, or fewer bytes than the size says: the empty plate.
    CHECK(PlatePicture(std::vector<uint8_t>(100 * 60 * 4, 0), 100, 60, 64, 0.5f, {1, 2, 3})[(32 * 64 + 32) * 4] == 1);
    CHECK(PlatePicture({1, 2, 3}, 100, 60, 64, 0.5f, {1, 2, 3})[(32 * 64 + 32) * 4 + 3] == 255);
  }

  // A tiled 128 x 128 DXT5 texture with smaller levels, as Giants' gems have them, made to show a 256 x 256 picture.
  {
    const FetchWords was = {0x80000002u | (4u << 22) | (2u << 10) | (2u << 13), 0x0829F054u, 127u | (127u << 13),
                            0x14u << 13 | (0x688u << 1), (4u << 6) | (3u << 13), 0x0A2A3A00u};
    CHECK(IsPicture(was, 128, 128) && !IsPicture(was, 128, 64));
    CHECK(FetchAddress(was) == 0x0829F000u);
    const FetchWords now = WithPicture(was, 0x01234000u, 256, 256);
    CHECK(IsPicture(now, 256, 256) && FetchAddress(now) == 0x01234000u);
    CHECK((now[0] >> 31) == 0 && ((now[0] >> 22) & 0x1FF) == 8);
    CHECK((now[0] & 0x3FFFFFu) == (was[0] & 0x3FFFFFu));      // clamping and signs
    CHECK((now[1] & 0x3F) == 6 && ((now[1] >> 6) & 3) == 0);  // 8-8-8-8, no byte swap
    CHECK((now[3] & ~(0xFFFu << 1)) == (was[3] & ~(0xFFFu << 1)) && ((now[3] >> 1) & 0xFFF) == 0x688);
    CHECK(((now[4] >> 2) & 0xFF) == 0 && (now[4] >> 10) == (was[4] >> 10));
    CHECK((now[5] >> 11) == 0 && ((now[5] >> 9) & 3) == 1);
  }

  return Finish("gem_picture");
}
