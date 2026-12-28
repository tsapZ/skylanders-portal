#include "portal_rex/figure_wish_look.h"

#include <algorithm>
#include <atomic>

#include "portal/figure_wish.h"
#include "portal/toast_text.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_look.h"

namespace skylanders::menu_draw {

namespace {
constexpr float kBarHeight = 88, kBarGap = 8;
}  // namespace

namespace {
std::atomic<bool (*)()> g_prompt_up{nullptr};
std::atomic<float> g_prompt_bottom{0.0f};
}  // namespace

void SetWishBarsBelow(bool (*up)(), float bottom) {
  g_prompt_bottom = bottom;
  g_prompt_up = up;
}

float WishBarsTop() {
  const auto up = g_prompt_up.load();
  return S(up && up() ? g_prompt_bottom.load() + 12 : 60);
}
float WishBarsHeight(size_t count) { return float(count) * S(kBarHeight + kBarGap); }

void DrawWishBars(ImDrawList* dl, float width, const std::vector<WishLook>& wishes) {
  float y = WishBarsTop();
  for (const WishLook& wish : wishes) {
    // A long name in a narrow window: smaller letters, so that the bar stays in it.
    const float r = S(22), pad = S(50), gap = S(18), edge = S(20);
    float size = S(26);
    const float room = width - 2 * (edge + pad) - 2 * r - gap;
    if (const float w = TextSize(BoldFont(), size, wish.text).x; w > room) size = std::max(size * room / w, S(12));
    const ImVec2 ts = TextSize(BoldFont(), size, wish.text);
    const float w = 2 * (pad + r) + gap + ts.x;
    const ImVec2 a{(width - w) / 2, y}, b{a.x + w, y + S(kBarHeight)};
    if (NewLook()) {
      DrawMenuBar(dl, a, b);
    } else {
      dl->AddRectFilled(a, b, Rgba(16, 22, 60, 230), S(22));
      dl->AddRect(a, b, kGold, S(22), 0, S(3));
    }
    // The stone's lower edge is thicker than its upper one (portal_look.cpp StoneInside), so the middle is a little higher.
    const ImVec2 c{a.x + pad + r, (a.y + b.y) / 2 - (NewLook() ? S(kBarHeight) * 3 / 110 : 0)};
    dl->AddCircleFilled(c, r + S(4), PlayerColor(wish.player), 48);
    if (wish.picture) wish.picture(dl, c, r);

    // The name in gold within the sentence, which has it at another place in each language.
    const ImVec2 at{c.x + r + gap, CapCentredY(c.y, size)};
    const size_t from = wish.name.empty() ? std::string::npos : wish.text.rfind(wish.name);
    if (from == std::string::npos) {
      Label(dl, BoldFont(), size, at, kWhite, wish.text);
    } else {
      const std::string before = wish.text.substr(0, from), after = wish.text.substr(from + wish.name.size());
      const float x1 = at.x + TextSize(BoldFont(), size, before).x, x2 = x1 + TextSize(BoldFont(), size, wish.name).x;
      Label(dl, BoldFont(), size, at, kWhite, before);
      Label(dl, BoldFont(), size, {x1, at.y}, kGold, wish.name);
      Label(dl, BoldFont(), size, {x2, at.y}, kWhite, after);
    }
    y += S(kBarHeight + kBarGap);
  }
}

void DrawWishAtBar(ImDrawList* dl, ImVec2 at, const WishLook& wish) {
  const float r = S(22), pad = S(36), gap = S(16), size = S(22);
  ImFont* const font = BoldFont();
  const auto width_of = [&](std::string_view text) { return TextSize(font, size, std::string(text)).x; };
  const std::vector<std::string> lines =
      toast_text::Lines(wish.text, S(portal::kWishBesideBar) - 2 * (pad + r) - gap, width_of);
  float widest = 0;
  for (const std::string& line : lines) widest = std::max(widest, width_of(line));
  const float line_height = TextSize(font, size, "A").y, step = line_height * 1.15f;
  const float text_height = line_height + step * float(lines.size() - 1);
  const float w = 2 * (pad + r) + gap + widest, h = std::max(text_height, 2 * r) + S(32);
  const ImVec2 a{at.x - w / 2, at.y - h}, b{at.x + w / 2, at.y};
  if (NewLook()) {
    DrawMenuBar(dl, a, b, line_height + S(32));
  } else {
    dl->AddRectFilled(a, b, Rgba(16, 22, 60, 230), S(18));
    dl->AddRect(a, b, kGold, S(18), 0, S(3));
  }
  const ImVec2 c{a.x + pad + r, (a.y + b.y) / 2};
  dl->AddCircleFilled(c, r + S(4), PlayerColor(wish.player), 48);
  if (wish.picture) wish.picture(dl, c, r);

  // The name in gold, also where it goes on in the next line: each line is a piece of the sentence.
  const size_t from = wish.name.empty() ? std::string::npos : wish.text.rfind(wish.name);
  size_t begin = 0;
  float y = c.y - text_height / 2;
  for (const std::string& line : lines) {
    if (const size_t found = wish.text.find(line, begin); found != std::string::npos) begin = found;
    const auto in_line = [&](size_t i) { return std::clamp(i, begin, begin + line.size()) - begin; };
    const size_t gold = from == std::string::npos ? line.size() : in_line(from);
    const size_t after = from == std::string::npos ? line.size() : in_line(from + wish.name.size());
    float x = c.x + r + gap;
    const auto part = [&](const std::string& piece, ImU32 colour) {
      if (piece.empty()) return;
      Label(dl, font, size, {x, y}, colour, piece);
      x += width_of(piece);
    };
    part(line.substr(0, gold), kWhite);
    part(line.substr(gold, after - gold), kGold);
    part(line.substr(after), kWhite);
    begin += line.size();
    y += step;
  }
}

}  // namespace skylanders::menu_draw
