#include "portal_rex/portal_look.h"

#include <algorithm>
#include <cmath>

#include "portal/setting_look.h"
#include "portal/tab_row.h"
#include "portal_rex/menu_draw.h"

namespace skylanders::menu_draw {
int DrawPlainTabs(ImDrawList* dl, ImVec2 a, float right, float size, const std::vector<std::string>& titles, size_t active,
                  size_t& first, bool clickable, float* end) {
  if (titles.empty()) return -1;
  const float h = size * 1.7f, gap = size * 1.35f, arrow = size;
  std::vector<float> text;
  text.reserve(titles.size());
  for (const std::string& title : titles) text.push_back(TextSize(BoldFont(), size, title).x);
  const portal::TabRowLayout row = portal::LayoutTabRow(text, 0, gap, right - a.x, active, 0.75f, arrow, first);
  first = row.first;
  const bool click = clickable && ImGui::IsMouseClicked(0);
  int clicked = -1;
  float x = a.x + (row.more_left ? arrow : 0.0f);
  for (size_t i = row.first; i < row.last; ++i) {
    const float w = text[i] * row.scale;
    const bool chosen = i == std::min(active, titles.size() - 1);
    const ImVec2 t0{x - gap * row.scale / 2, a.y}, t1{x + w + gap * row.scale / 2, a.y + h};
    const bool hover = clickable && ImGui::IsMouseHoveringRect(t0, t1);
    // Words on the game's picture: a dark edge keeps them readable.
    OutlinedLabel(dl, BoldFont(), size * row.scale, {x, CapCentredY(a.y + h / 2, size * row.scale)},
                  chosen ? kGold : hover ? kWhite : kDim, titles[i], S(1.5f));
    if (click && hover) clicked = int(i);
    x += w + gap * row.scale;
  }
  if (end) *end = x - gap * row.scale + (row.more_right ? arrow : 0.0f);
  auto draw_arrow = [&](float cx, bool left, size_t target) {
    const float cy = a.y + h / 2, w = S(6), half = S(9);
    const float tip = left ? cx - w : cx + w, back = left ? cx + w : cx - w;
    dl->AddTriangleFilled({back, cy - half}, {tip, cy}, {back, cy + half}, kDim);
    if (click && ImGui::IsMouseHoveringRect({cx - arrow / 2, a.y}, {cx + arrow / 2, a.y + h})) clicked = int(target);
  };
  if (row.more_left) draw_arrow(a.x + arrow / 4, true, row.first - 1);
  if (row.more_right) draw_arrow(x - gap * row.scale + arrow * 0.7f, false, row.last);
  return clicked;
}

MenuPage DrawMenuPage(ImDrawList* dl, float width, float height, const char* title, float max_width,
                      float classic_height) {
  MenuPage page;
  page.classic = !NewLook();
  if (page.classic) {
    dl->AddRectFilled({0, 0}, {width, height}, Rgba(6, 10, 30, 120));
    const float w = std::min(width * 0.88f, max_width);
    const ImVec2 p0{(width - w) / 2, height * (1 - classic_height) / 2};
    const ImVec2 p1{(width + w) / 2, height * (1 + classic_height) / 2};
    DrawPanel(dl, p0, p1);
    OutlinedLabel(dl, TitleFont(), S(46), {p0.x + S(38), p0.y + S(20)}, kGold, title, S(2.5f));
    page.a = {p0.x + S(38), p0.y + S(100)};
    page.b = {p1.x - S(38), p1.y - S(86)};
    page.hints = {p0.x + S(38), p1.y - S(54)};
    page.hints_right = p1.x - S(38);
    return page;
  }
  dl->AddRectFilled({0, 0}, {width, height}, kBackdrop);
  // The portal menu's margins, so the menus open in the same place.
  const float w = std::min({width * 0.92f, S(1900), max_width});
  const float x0 = (width - w) / 2, x1 = (width + w) / 2;
  const float outer = std::max(width * 0.04f, (width - S(1900)) / 2);
  OutlinedLabel(dl, TitleFont(), S(40), {x0, CapCentredY(S(68) + S(29) * 0.85f, S(40))}, kGold, title, S(2));
  const ImVec2 bar0{outer - S(16), S(956)}, bar1{width - outer + S(16), S(1044)};
  DrawMenuBar(dl, bar0, bar1);
  page.a = {x0, S(158)};
  page.b = {x1, S(934)};
  page.hints = {std::max(x0, bar0.x + S(58)), (bar0.y + bar1.y) / 2 - S(17)};
  page.hints_right = std::min(x1, bar1.x - S(58));
  return page;
}

void CentreHints(ImDrawList* dl, const MenuPage& page, int first_vertex, float end) {
  if (page.classic) return;
  // Whole pixels, so that the letters stay as sharp as they were drawn; a button's width holds the gap behind it.
  const float by = std::floor((page.hints_right - (end - S(28))) / 2);
  if (by <= 0) return;
  for (int i = first_vertex; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.x += by;
}

void DrawListRow(ImDrawList* dl, ImVec2 a, ImVec2 b, bool active) {
  if (!NewLook()) {
    dl->AddRectFilled(a, b, active ? Rgba(255, 255, 255, 52) : Rgba(255, 255, 255, 14), S(14));
    if (active) dl->AddRect(a, b, kGold, S(14), 0, S(3));
    return;
  }
  if (active) dl->AddRectFilled(a, b, Rgba(70, 112, 196, 150), std::min(S(26), (b.y - a.y) / 2));
}

void DrawSettingSymbol(ImDrawList* dl, const char* symbol, ImVec2 centre, float size, ImU32 colour) {
  const float k = size / 24.0f, thick = std::max(1.0f, 1.9f * k);
  const ImVec2 o{centre.x - size / 2, centre.y - size / 2};
  setting_look::Strokes(
      symbol,
      [&](const float* xy, int points) {
        for (int i = 0; i < points; ++i) dl->PathLineTo({o.x + xy[2 * i] * k, o.y + xy[2 * i + 1] * k});
        dl->PathStroke(colour, 0, thick);
      },
      [&](float x, float y, float r, bool filled) {
        const ImVec2 c{o.x + x * k, o.y + y * k};
        if (filled) dl->AddCircleFilled(c, r * k, colour);
        else dl->AddCircle(c, r * k, colour, 0, thick);
      });
}

// The inside of the bar's picture at `rim` (one of its pixels on the screen): within its stone, with the cut corners.
// `out` makes it bigger all round. The same numbers as Core of Light's (launcher_style.cpp).
static void StoneInside(ImVec2 a, ImVec2 b, float rim, float out, ImVec2 (&pts)[8]) {
  const float cut_x = 25 * rim, cut_y = 22 * rim;
  a = {a.x + 21 * rim - out, a.y + 18 * rim - out};
  b = {b.x - 21 * rim + out, b.y - 24 * rim + out};
  const ImVec2 all[8] = {{a.x, a.y + cut_y}, {a.x + cut_x, a.y}, {b.x - cut_x, a.y}, {b.x, a.y + cut_y},
                         {b.x, b.y - cut_y}, {b.x - cut_x, b.y}, {a.x + cut_x, b.y}, {a.x, b.y - cut_y}};
  std::copy(all, all + 8, pts);
}

// A light round the stone's outline that fades to nothing over `reach`: one mesh with the fade in its corners' colours.
// Shapes laid over each other showed their edges as steps (the owner, 2026-12-23).
static void DrawStoneGlow(ImDrawList* dl, ImVec2 a, ImVec2 b, float rim, float reach, ImU32 colour, float strength) {
  constexpr int kRings = 12, kPoints = 8 * 5;  // each of the 8 corners as an arc of 5 points: the light goes round them
  const ImU32 rgb = colour & ~IM_COL32_A_MASK;
  ImVec2 edge[8];
  StoneInside(a, b, rim, 5 * rim, edge);  // begins under the stone
  dl->PrimReserve(kRings * kPoints * 6, (kRings + 1) * kPoints);
  const ImVec2 white = ImGui::GetFontTexUvWhitePixel();
  const ImDrawIdx first = ImDrawIdx(dl->_VtxCurrentIdx);
  for (int ring = 0; ring <= kRings; ++ring) {
    const float t = float(ring) / kRings, out = reach * t;
    const float fade = strength * (1 - t) * (1 - t);
    const ImU32 col = rgb | (ImU32(std::lround(255 * fade)) << IM_COL32_A_SHIFT);
    for (int p = 0; p < kPoints; ++p) {
      const int corner = p / 5;
      // The directions the two edges at this corner face; between them the arc.
      const ImVec2 at = edge[corner], before = edge[(corner + 7) % 8], after = edge[(corner + 1) % 8];
      const float from = std::atan2(-(at.x - before.x), at.y - before.y), to0 = std::atan2(-(after.x - at.x), after.y - at.y);
      float turn = to0 - from;
      while (turn < 0) turn += 6.2831853f;
      const float angle = from + turn * float(p % 5) / 4.0f;
      dl->PrimWriteVtx({at.x + std::cos(angle) * out, at.y + std::sin(angle) * out}, white, col);
    }
  }
  for (int ring = 0; ring < kRings; ++ring) {
    for (int p = 0; p < kPoints; ++p) {
      const int q = (p + 1) % kPoints;
      const ImDrawIdx i0 = ImDrawIdx(first + ring * kPoints + p), i1 = ImDrawIdx(first + ring * kPoints + q);
      const ImDrawIdx o0 = ImDrawIdx(i0 + kPoints), o1 = ImDrawIdx(i1 + kPoints);
      dl->PrimWriteIdx(i0); dl->PrimWriteIdx(o0); dl->PrimWriteIdx(o1);
      dl->PrimWriteIdx(i0); dl->PrimWriteIdx(o1); dl->PrimWriteIdx(i1);
    }
  }
}

void DrawStoneRow(ImDrawList* dl, ImVec2 a, ImVec2 b) {
  // A soft gold light round the bar, then the bar itself (the one under the buttons), lit from inside. Both follow its
  // cut corners: as rectangles they stuck out behind them.
  const float rim = (b.y - a.y) / 110.0f;
  ImVec2 pts[8];
  DrawStoneGlow(dl, a, b, rim, S(15), Rgba(255, 184, 48), 0.5f);
  DrawMenuBar(dl, a, b);
  StoneInside(a, b, rim, 0, pts);
  dl->AddConvexPolyFilled(pts, 8, Rgba(60, 130, 230, 90));
}

void DrawWindow(ImDrawList* dl, ImVec2 a, ImVec2 b) {
  if (!NewLook()) {
    dl->AddRectFilled(a, b, Rgba(22, 30, 76, 250), S(20));
    dl->AddRect(a, b, kGold, S(20), 0, S(3));
    return;
  }
  // What it covers doesn't show through: its contents are mostly text.
  dl->AddRectFilled(a, b, Rgba(16, 26, 66, 235), S(40));
  DrawPanel(dl, a, b);
}

void DrawMenuBar(ImDrawList* dl, ImVec2 a, ImVec2 b, float edge_height) {
  ImVec2 size;
  const ImTextureID bar = MenuBarTexture(size);
  if (!bar || size.x < 200 || size.y < 1) {
    dl->AddRectFilled(a, b, Rgba(20, 38, 78, 235), (b.y - a.y) / 4);
    return;
  }
  if (edge_height > 0 && b.y - a.y > edge_height + 1) {
    // Higher than one line: the upper and lower 48 of 110 pixels (the cut corners are in them) keep their shape too.
    const float k = edge_height / size.y;
    const float x[4] = {a.x, a.x + 90 * k, b.x - 90 * k, b.x}, u[4] = {0, 90 / size.x, 1 - 90 / size.x, 1};
    const float y[4] = {a.y, a.y + 48 * k, b.y - 48 * k, b.y}, v[4] = {0, 48 / size.y, 1 - 48 / size.y, 1};
    for (int row = 0; row < 3; ++row) {
      for (int col = 0; col < 3; ++col) {
        dl->AddImage(bar, {x[col], y[row]}, {x[col + 1], y[row + 1]}, {u[col], v[row]}, {u[col + 1], v[row + 1]});
      }
    }
    return;
  }
  // The ends (90 of 1811 pixels) keep their shape, the middle stretches.
  const float end = 90.0f * (b.y - a.y) / size.y, u = 90.0f / size.x;
  dl->AddImage(bar, a, {a.x + end, b.y}, {0, 0}, {u, 1});
  dl->AddImage(bar, {a.x + end, a.y}, {b.x - end, b.y}, {u, 0}, {1 - u, 1});
  dl->AddImage(bar, {b.x - end, a.y}, b, {1 - u, 0}, {1, 1});
}

}  // namespace skylanders::menu_draw
