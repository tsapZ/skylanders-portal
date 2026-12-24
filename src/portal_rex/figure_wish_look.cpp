#include "portal_rex/figure_wish_look.h"

#include <algorithm>

#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_look.h"

namespace skylanders::menu_draw {

namespace {
constexpr float kBarHeight = 88, kBarGap = 8;
}  // namespace

float WishBarsTop() { return S(60); }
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

}  // namespace skylanders::menu_draw
