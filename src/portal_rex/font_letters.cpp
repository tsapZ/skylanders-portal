#include "portal_rex/font_letters.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <optional>
#include <utility>
#include <vector>

namespace skylanders {
namespace {

constexpr uint8_t kInk = 64;  // the coverage from which a pixel counts as part of a letter

// A picture of coverage of its own.
struct Cells {
  int w = 0, h = 0;
  std::vector<uint8_t> a;
  Cells() = default;
  Cells(int width, int height) : w(width), h(height), a(size_t(width) * size_t(height)) {}
  uint8_t& at(int x, int y) { return a[size_t(y) * size_t(w) + size_t(x)]; }
  uint8_t at(int x, int y) const { return a[size_t(y) * size_t(w) + size_t(x)]; }
  bool RowHasInk(int y) const {
    for (int x = 0; x < w; ++x) {
      if (at(x, y) >= kInk) return true;
    }
    return false;
  }
};

struct Box {
  int x0, y0, x1, y1;  // the ink, x1 and y1 past it
};

std::optional<Box> InkOf(const Cells& c) {
  Box b{c.w, c.h, 0, 0};
  for (int y = 0; y < c.h; ++y) {
    for (int x = 0; x < c.w; ++x) {
      if (c.at(x, y) < kInk) continue;
      b = {std::min(b.x0, x), std::min(b.y0, y), std::max(b.x1, x + 1), std::max(b.y1, y + 1)};
    }
  }
  if (b.x1 <= b.x0) return std::nullopt;
  return b;
}

struct Letter {
  Cells cells;
  Box ink{};
  float left = 0, top = 0;  // the cell's top left from the pen and the line's top
  float advance = 0;
};

std::optional<Letter> Read(const GameFont& font, uint32_t codepoint) {
  for (const GameFontGlyph& g : font.glyphs) {
    if (g.codepoint != codepoint) continue;
    if (g.page < 0 || size_t(g.page) >= font.pages.size() || g.width <= 0 || g.height <= 0 || g.x < 0 || g.y < 0) return std::nullopt;
    const GameFontPage& page = font.pages[size_t(g.page)];
    if (g.x + g.width > page.width || g.y + g.height > page.height ||
        page.alpha.size() < size_t(page.width) * size_t(page.height)) {
      return std::nullopt;
    }
    Letter l;
    l.cells = Cells(g.width, g.height);
    for (int y = 0; y < g.height; ++y) {
      for (int x = 0; x < g.width; ++x) l.cells.at(x, y) = page.alpha[size_t(g.y + y) * size_t(page.width) + size_t(g.x + x)];
    }
    const auto ink = InkOf(l.cells);
    if (!ink) return std::nullopt;
    l.ink = *ink;
    l.left = g.x_offset;
    l.top = g.y_offset;
    l.advance = g.advance;
    return l;
  }
  return std::nullopt;
}

// The rows y0 to y1 of a letter, only as wide as their ink; `x0` gets where that starts.
std::optional<Cells> Rows(const Cells& from, int y0, int y1, int& x0) {
  if (y1 - y0 < 1 || y0 < 0 || y1 > from.h) return std::nullopt;
  Cells rows(from.w, y1 - y0);
  std::copy(from.a.begin() + ptrdiff_t(y0) * from.w, from.a.begin() + ptrdiff_t(y1) * from.w, rows.a.begin());
  const auto ink = InkOf(rows);
  if (!ink) return std::nullopt;
  x0 = ink->x0;
  Cells out(ink->x1 - ink->x0, rows.h);
  for (int y = 0; y < out.h; ++y) {
    for (int x = 0; x < out.w; ++x) out.at(x, y) = rows.at(ink->x0 + x, y);
  }
  return out;
}

// The first row from the ink's top on that has none.
int FirstGap(const Letter& l) {
  int y = l.ink.y0;
  while (y < l.ink.y1 && l.cells.RowHasInk(y)) ++y;
  return y;
}

struct Mark {
  Cells cells;
  float middle = 0;  // its middle right of the letter's middle
  int bottom = 0;    // its bottom below the letter's top (so mostly less than 0)
};

// The accent `marked` has over the letter `plain`.
std::optional<Mark> Accent(const GameFont& font, uint32_t marked, uint32_t plain) {
  const auto m = Read(font, marked), p = Read(font, plain);
  if (!m || !p) return std::nullopt;
  const int letter = p->ink.y0 + int(std::lround(p->top - m->top));  // the plain letter's top in the marked one's cell
  int end = FirstGap(*m);
  // An accent that touches its letter: cut at the letter's top.
  if (end >= m->ink.y1 || float(end - m->ink.y0) > float(m->ink.y1 - m->ink.y0) * 0.45f) end = letter;
  if (end - m->ink.y0 < 2) return std::nullopt;
  int x0 = 0;
  auto cells = Rows(m->cells, m->ink.y0, end, x0);
  if (!cells) return std::nullopt;
  const float middle = float(x0) + float(cells->w) * 0.5f + m->left - (float(p->ink.x0 + p->ink.x1) * 0.5f + p->left);
  return Mark{std::move(*cells), middle, end - letter};
}

// The dot of the i, as far over a letter as over the i's stem.
std::optional<Mark> Dot(const GameFont& font) {
  const auto i = Read(font, 'i');
  if (!i) return std::nullopt;
  const int end = FirstGap(*i);
  int stem = end;
  while (stem < i->ink.y1 && !i->cells.RowHasInk(stem)) ++stem;
  if (stem >= i->ink.y1) return std::nullopt;
  int x0 = 0;
  auto cells = Rows(i->cells, i->ink.y0, end, x0);
  if (!cells) return std::nullopt;
  return Mark{std::move(*cells), 0, end - stem};
}

// The cedilla under the c, turned round: the tail of a and e opens to the right.
std::optional<Cells> Tail(const GameFont& font) {
  const auto m = Read(font, 0xE7), p = Read(font, 'c');
  if (!m || !p) return std::nullopt;
  const int bottom = p->ink.y1 + int(std::lround(p->top - m->top));
  if (m->ink.y1 - bottom < 2) return std::nullopt;
  int x0 = 0;
  auto cells = Rows(m->cells, bottom, m->ink.y1, x0);
  if (!cells) return std::nullopt;
  for (int y = 0; y < cells->h; ++y) {
    const auto row = cells->a.begin() + ptrdiff_t(y) * cells->w;
    std::reverse(row, row + cells->w);
  }
  return cells;
}

// `part` onto the letter, its top left at x, y of the cell, which grows as needed.
void Put(Letter& l, const Cells& part, int x, int y) {
  const int left = std::max(0, -x), top = std::max(0, -y);
  const int right = std::max(0, x + part.w - l.cells.w), below = std::max(0, y + part.h - l.cells.h);
  Cells n(l.cells.w + left + right, l.cells.h + top + below);
  for (int cy = 0; cy < l.cells.h; ++cy) {
    for (int cx = 0; cx < l.cells.w; ++cx) n.at(cx + left, cy + top) = l.cells.at(cx, cy);
  }
  for (int cy = 0; cy < part.h; ++cy) {
    for (int cx = 0; cx < part.w; ++cx) {
      uint8_t& to = n.at(cx + x + left, cy + y + top);
      to = std::max(to, part.at(cx, cy));
    }
  }
  l.cells = std::move(n);
  l.left -= float(left);
  l.top -= float(top);
}

std::optional<Letter> WithMark(const GameFont& font, uint32_t base, const std::optional<Mark>& mark) {
  auto l = Read(font, base);
  if (!l || !mark) return std::nullopt;
  const float middle = float(l->ink.x0 + l->ink.x1) * 0.5f + mark->middle;
  Put(*l, mark->cells, int(std::lround(middle - float(mark->cells.w) * 0.5f)), l->ink.y0 + mark->bottom - mark->cells.h);
  return l;
}

// `end`: where the tail's right end is, as a share of the letter's width.
std::optional<Letter> WithTail(const GameFont& font, uint32_t base, const std::optional<Cells>& tail, float end) {
  auto l = Read(font, base);
  if (!l || !tail) return std::nullopt;
  const float right = float(l->ink.x0) + float(l->ink.x1 - l->ink.x0) * end;
  Put(*l, *tail, int(std::lround(right)) - tail->w, l->ink.y1);
  return l;
}

// l and L with the slanted stroke through the stem.
std::optional<Letter> WithStroke(const GameFont& font, uint32_t base) {
  auto l = Read(font, base);
  if (!l) return std::nullopt;
  const Box ink = l->ink;
  const float high = float(ink.y1 - ink.y0);
  const int row = ink.y0 + int(high * 0.45f);
  int stem0 = 0;
  while (stem0 < l->cells.w && l->cells.at(stem0, row) < kInk) ++stem0;
  int stem1 = l->cells.w;
  while (stem1 > stem0 && l->cells.at(stem1 - 1, row) < kInk) --stem1;
  if (stem1 <= stem0) return std::nullopt;
  const float stem = float(stem1 - stem0), reach = std::max(stem * 0.8f, high * 0.11f);  // past the stem on each side
  const float thick = std::max(2.0f, std::min(stem * 0.8f, high * 0.12f)), half = stem * 0.5f + reach;
  constexpr float kRise = 0.55f;
  Cells bar(int(std::ceil(half * 2)) + 2, int(std::ceil(half * 2 * kRise + thick * 1.2f)) + 2);
  for (int y = 0; y < bar.h; ++y) {
    for (int x = 0; x < bar.w; ++x) {
      const float dx = float(x) + 0.5f - float(bar.w) * 0.5f, dy = float(y) + 0.5f - float(bar.h) * 0.5f;
      const float off = std::abs(dy + dx * kRise) / std::sqrt(1 + kRise * kRise);
      const float cover = std::clamp(thick * 0.5f - off + 0.5f, 0.0f, 1.0f) * std::clamp(half - std::abs(dx) + 0.5f, 0.0f, 1.0f);
      bar.at(x, y) = uint8_t(255.0f * cover);
    }
  }
  const float cx = float(stem0 + stem1) * 0.5f, cy = float(ink.y0) + high * (base == 'l' ? 0.5f : 0.55f);
  // The small letter gets a bit of room for the stroke; the capital has it over its foot.
  const float room = base == 'l' ? std::round(reach * 0.5f) : 0.0f;
  const float behind = base == 'l' ? std::max(0.0f, reach - (l->advance - l->left - float(stem1)) * 0.6f) : 0.0f;
  Put(*l, bar, int(std::lround(cx - float(bar.w) * 0.5f)), int(std::lround(cy - float(bar.h) * 0.5f)));
  l->left += room;
  l->advance += room + std::round(behind * 0.6f);
  return l;
}

}  // namespace

std::shared_ptr<const GameFont> WithOwnLetters(std::shared_ptr<const GameFont> font) {
  if (!font) return font;
  const auto has = [&](uint32_t codepoint) {
    return std::any_of(font->glyphs.begin(), font->glyphs.end(), [&](const GameFontGlyph& g) { return g.codepoint == codepoint; });
  };
  std::vector<std::pair<uint32_t, Letter>> made;
  const auto add = [&](uint32_t codepoint, std::optional<Letter> letter) {
    if (letter && !has(codepoint)) made.emplace_back(codepoint, std::move(*letter));
  };
  auto low = Accent(*font, 0xF3, 'o');  // o with acute, else e
  if (!low) low = Accent(*font, 0xE9, 'e');
  auto high = Accent(*font, 0xD3, 'O');
  if (!high) high = Accent(*font, 0xC9, 'E');
  if (!high) high = low;
  const auto dot = Dot(*font);
  const auto tail = Tail(*font);
  add(0x0107, WithMark(*font, 'c', low));
  add(0x0144, WithMark(*font, 'n', low));
  add(0x015B, WithMark(*font, 's', low));
  add(0x017A, WithMark(*font, 'z', low));
  add(0x017C, WithMark(*font, 'z', dot));
  add(0x0106, WithMark(*font, 'C', high));
  add(0x0143, WithMark(*font, 'N', high));
  add(0x015A, WithMark(*font, 'S', high));
  add(0x0179, WithMark(*font, 'Z', high));
  add(0x017B, WithMark(*font, 'Z', dot));
  add(0x0105, WithTail(*font, 'a', tail, 1.0f));
  add(0x0119, WithTail(*font, 'e', tail, 0.8f));
  add(0x0104, WithTail(*font, 'A', tail, 1.0f));
  add(0x0118, WithTail(*font, 'E', tail, 0.95f));
  add(0x0142, WithStroke(*font, 'l'));
  add(0x0141, WithStroke(*font, 'L'));

  const auto space = std::find_if(font->glyphs.begin(), font->glyphs.end(), [](const GameFontGlyph& g) { return g.codepoint == ' '; });
  const bool hard_space = space != font->glyphs.end() && !has(0xA0);
  if (made.empty() && !hard_space) return font;

  auto out = std::make_shared<GameFont>(*font);
  if (hard_space) {
    GameFontGlyph g = out->glyphs[size_t(space - font->glyphs.begin())];
    g.codepoint = 0xA0;
    out->glyphs.push_back(g);
  }
  if (made.empty()) return out;
  GameFontPage page;
  for (const auto& [codepoint, letter] : made) {
    page.width += letter.cells.w + 1;  // a free column between two
    page.height = std::max(page.height, letter.cells.h);
  }
  page.alpha.resize(size_t(page.width) * size_t(page.height));
  int x = 0;
  for (const auto& [codepoint, letter] : made) {
    for (int y = 0; y < letter.cells.h; ++y) {
      std::copy_n(letter.cells.a.begin() + ptrdiff_t(y) * letter.cells.w, letter.cells.w,
                  page.alpha.begin() + ptrdiff_t(y) * page.width + x);
    }
    GameFontGlyph g;
    g.codepoint = codepoint;
    g.advance = letter.advance;
    g.x_offset = letter.left;
    g.y_offset = letter.top;
    g.page = int(out->pages.size());
    g.x = x;
    g.width = letter.cells.w;
    g.height = letter.cells.h;
    out->glyphs.push_back(g);
    x += letter.cells.w + 1;
  }
  out->pages.push_back(std::move(page));
  return out;
}

}  // namespace skylanders
