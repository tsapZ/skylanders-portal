#include "portal_rex/font_letters.h"

#include <algorithm>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

#include "test_util.h"

using skylanders::GameFont;
using skylanders::GameFontGlyph;
using skylanders::GameFontPage;
using skylanders::WithOwnLetters;

namespace {

// A letter from rows of '#' (ink) and '.', each on a page of its own, 1 px left of the ink and the pen.
void Add(GameFont& font, uint32_t codepoint, const std::vector<std::string>& rows, float x_offset = 0, float y_offset = 0) {
  GameFontPage page;
  page.width = int(rows[0].size());
  page.height = int(rows.size());
  for (const std::string& row : rows) {
    for (const char c : row) page.alpha.push_back(c == '#' ? 255 : 0);
  }
  GameFontGlyph g;
  g.codepoint = codepoint;
  g.advance = float(page.width) + 1;
  g.x_offset = x_offset;
  g.y_offset = y_offset;
  g.page = int(font.pages.size());
  g.width = page.width;
  g.height = page.height;
  font.pages.push_back(page);
  font.glyphs.push_back(g);
}

const GameFontGlyph* Find(const GameFont& font, uint32_t codepoint) {
  for (const GameFontGlyph& g : font.glyphs) {
    if (g.codepoint == codepoint) return &g;
  }
  return nullptr;
}

std::vector<std::string> Drawn(const GameFont& font, uint32_t codepoint) {
  std::vector<std::string> out;
  const GameFontGlyph* g = Find(font, codepoint);
  if (!g) return out;
  const GameFontPage& page = font.pages[size_t(g->page)];
  for (int y = 0; y < g->height; ++y) {
    std::string row;
    for (int x = 0; x < g->width; ++x) row += page.alpha[size_t(g->y + y) * size_t(page.width) + size_t(g->x + x)] >= 128 ? '#' : '.';
    out.push_back(row);
  }
  return out;
}

std::shared_ptr<GameFont> Small() {
  auto font = std::make_shared<GameFont>();
  font->size = 12;
  font->ascent = 9;
  GameFontGlyph space;
  space.codepoint = ' ';
  space.advance = 4;
  font->glyphs.push_back(space);
  Add(*font, 'o', {".....", ".....", ".....", ".....", "####.", "#..#.", "#..#.", "####.", "....."});
  Add(*font, 0xF3, {".....", "..##.", ".##..", ".....", "####.", "#..#.", "#..#.", "####.", "....."});
  Add(*font, 'n', {"......", "......", "......", "......", "#####.", "#...#.", "#...#.", "#...#.", "......"});
  Add(*font, 'c', {"....", "....", "....", "....", "###.", "#...", "#...", "###.", "....", "....", "...."});
  Add(*font, 0xE7, {"....", "....", "....", "....", "###.", "#...", "#...", "###.", ".#..", "#...", "...."});
  Add(*font, 'e', {".....", ".....", ".....", ".....", "####.", "####.", "#....", "####.", "....."});
  Add(*font, 'i', {"##", "##", "..", "..", "##", "##", "##", "##"});
  Add(*font, 'z', {"....", "....", "....", "....", "####", "..#.", ".#..", "####", "...."});
  return font;
}

}  // namespace

int main() {
  const auto font = Small();
  const size_t pages = font->pages.size();
  const auto more = WithOwnLetters(font);
  CHECK(more != font);
  CHECK(font->pages.size() == pages);            // the given one stays as it is
  CHECK(more->pages.size() == pages + 1);        // one page for all the new ones
  CHECK(Drawn(*more, 'n') == Drawn(*font, 'n'));  // the font's own letters too

  // The accent stands over n as over o: as high, and half a pixel right of the middle there and here.
  const auto accented = Drawn(*more, 0x144);
  CHECK(accented.size() == 9);
  if (accented.size() == 9) {
    CHECK(accented[1] != "......" && accented[2] != "......" && accented[3] == "......");
    CHECK(accented[4] == "#####." && accented[7] == "#...#.");
  }
  CHECK(Find(*more, 0x144) && Find(*more, 0x144)->advance == Find(*font, 'n')->advance);

  // The dot of the i over z, with the i's gap of two rows.
  const auto dotted = Drawn(*more, 0x17C);
  CHECK(dotted.size() == 9 && dotted[0] == ".##." && dotted[1] == ".##." && dotted[2] == "...." && dotted[3] == "...." && dotted[4] == "####");

  // The cedilla turned round: it starts left and ends right.
  const auto tailed = Drawn(*more, 0x119);
  CHECK(tailed.size() == 10);
  if (tailed.size() == 10) {
    const size_t upper = tailed[8].find('#'), lower = tailed[9].find('#');
    CHECK(upper != std::string::npos && lower == upper + 1);
  }

  // No l, no s, no capitals: nothing for them, and the non-breaking space is as wide as the space.
  CHECK(!Find(*more, 0x142) && !Find(*more, 0x15B) && !Find(*more, 0x143));
  CHECK(Find(*more, 0xA0) && Find(*more, 0xA0)->advance == 4);
  // A second time there is nothing to add.
  CHECK(WithOwnLetters(more) == more);

  // The stroke crosses the l and gets room; a cell that grows to the left starts further left.
  {
    auto one = std::make_shared<GameFont>();
    one->size = 24;
    Add(*one, 'l', std::vector<std::string>(20, ".###."), 1, 2);
    const auto with = WithOwnLetters(one);
    const auto drawn = Drawn(*with, 0x142);
    CHECK(drawn.size() == 20);
    const GameFontGlyph *plain = Find(*one, 'l'), *stroked = Find(*with, 0x142);
    CHECK(stroked && stroked->width > plain->width && stroked->advance > plain->advance && stroked->y_offset == plain->y_offset);
    if (drawn.size() == 20 && stroked) {
      const auto ink = [](const std::string& row) { return row.rfind('#') - row.find('#') + 1; };
      size_t widest = 0;
      for (const std::string& row : drawn) widest = std::max(widest, ink(row));
      CHECK(ink(drawn[0]) == 3 && ink(drawn[19]) == 3 && widest > 3);
    }
  }

  // A font without anything to build from, a damaged one and none at all.
  auto bare = std::make_shared<GameFont>();
  Add(*bare, 'n', {"##", "##"});
  CHECK(WithOwnLetters(bare) == bare);
  auto damaged = Small();
  damaged->glyphs[1].x = 1000;
  damaged->glyphs[2].page = 99;
  damaged->pages[4].alpha.clear();
  CHECK(WithOwnLetters(damaged) != nullptr);
  CHECK(WithOwnLetters(nullptr) == nullptr);
  return Finish("font letters");
}
