#include "portal_rex/portal_look.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

#include "portal/tab_row.h"
#include "portal_rex/menu_draw.h"

namespace skylanders::menu_draw {
namespace {

constexpr float kTurn = 6.2831853f;
constexpr float kFlat = 0.30f;  // how flat the portal's circles look

struct Rgb {
  float r, g, b;
};

Rgb Mix(Rgb a, Rgb b, float t) {
  t = std::clamp(t, 0.0f, 1.0f);
  return {a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t};
}

ImU32 Colour(Rgb c, float alpha = 1.0f) {
  return IM_COL32(int(c.r), int(c.g), int(c.b), int(255.0f * std::clamp(alpha, 0.0f, 1.0f)));
}

// The same stones in every frame: a small generator started from the stone's number.
class Chance {
 public:
  explicit Chance(uint32_t seed) : state_(seed) {}
  float operator()() {
    state_ = uint32_t((uint64_t(state_) * 16807) % 2147483647u);
    return float(state_) / 2147483647.0f;
  }

 private:
  uint32_t state_;
};

// A four-sided piece with a colour at each corner.
void GradientQuad(ImDrawList* dl, const std::array<ImVec2, 4>& p, const std::array<ImU32, 4>& col) {
  const ImVec2 uv = ImGui::GetFontTexUvWhitePixel();
  dl->PrimReserve(6, 4);
  const auto first = ImDrawIdx(dl->_VtxCurrentIdx);
  for (const int i : {0, 1, 2, 0, 2, 3}) dl->PrimWriteIdx(ImDrawIdx(first + i));
  for (int i = 0; i < 4; ++i) dl->PrimWriteVtx(p[i], uv, col[i]);
}

}  // namespace

void DrawStonePortal(ImDrawList* dl, ImVec2 c, float r, ImU32 light_colour, bool front) {
  constexpr int kStones = 22;
  const Rgb light{float(light_colour & 0xFF), float((light_colour >> 8) & 0xFF), float((light_colour >> 16) & 0xFF)};
  const Rgb dark{34, 42, 62}, mid{92, 106, 136}, bright{186, 200, 226}, white{255, 255, 255};
  const float u = r / 280.0f, wall = r * 0.30f, lip = r * 0.10f, inner = r * 0.76f;
  const float t = float(ImGui::GetTime());
  auto at = [&](float radius, float a, float z) {
    return ImVec2{c.x + std::cos(a) * radius, c.y + std::sin(a) * radius * kFlat - z};
  };
  if (!front) {
    // Its shadow on the ground, then the opening with the light in it.
    for (int i = 0; i < 9; ++i) {
      const float k = 1.35f - 0.08f * float(i);
      dl->AddEllipseFilled({c.x, c.y + wall}, {r * k, r * k * kFlat}, IM_COL32(3, 6, 18, 26));
    }
    constexpr int kSteps = 22;
    const float pulse = 0.5f + 0.5f * std::sin(t * 1.6f);
    for (int i = 0; i < kSteps; ++i) {
      const float k = 1.0f - float(i) / kSteps, glow = 0.42f + 0.05f * pulse;
      const Rgb col = k > 0.72f ? Mix(light, Mix(light, dark, 0.62f), (k - 0.72f) / 0.28f)
                                : Mix(white, light, (k - glow) / (0.72f - glow));
      dl->AddEllipseFilled(c, {inner * k, inner * k * kFlat}, Colour(col), 0, 56);
    }
  }
  // The stones, the far ones first.
  std::array<int, kStones> order;
  for (int i = 0; i < kStones; ++i) order[i] = i;
  auto depth = [](int i) { return std::sin((float(i) + 0.5f) / kStones * kTurn); };
  std::sort(order.begin(), order.end(), [&](int a, int b) { return depth(a) < depth(b); });
  for (const int i : order) {
    if ((depth(i) >= 0.02f) != front) continue;
    Chance chance(uint32_t(977 + i * 131));
    const float a0 = float(i) / kStones * kTurn + 0.012f, a1 = float(i + 1) / kStones * kTurn - 0.012f;
    const float am = (a0 + a1) / 2;
    const float tone = chance() * 0.16f, z = lip * (0.86f + chance() * 0.22f);
    if (std::sin(am) > -0.12f) {
      // The wall outside, two courses.
      const float side = std::max(0.0f, std::cos(am - kTurn * 0.40f));
      for (int row = 0; row < 2; ++row) {
        const float top = z - float(row) * (wall + z) / 2, bottom = top - (wall + z) / 2 + 2 * u;
        const float wide = r * (1 + float(row) * 0.035f);
        dl->AddQuadFilled(at(wide, a0, top), at(wide, a1, top), at(wide * 1.02f, a1, bottom), at(wide * 1.02f, a0, bottom),
                          Colour(Mix(dark, mid, 0.18f + 0.55f * side + tone - float(row) * 0.10f)));
        dl->AddLine(at(wide, a0, top - 2 * u), at(wide, a1, top - 2 * u), IM_COL32(200, 216, 244, 56), 2 * u);
      }
    }
    if (std::sin(am) < 0.12f) {
      dl->AddQuadFilled(at(inner, a0, z), at(inner, a1, z), at(inner * 0.97f, a1, 0), at(inner * 0.97f, a0, 0),
                        Colour(Mix(dark, light, 0.30f + tone)));
    }
    auto uneven = [&] { return (chance() - 0.5f) * r * 0.012f; };
    const ImVec2 p0 = at(inner + uneven(), a0, z), p1 = at(inner + uneven(), a1, z);
    const ImVec2 p2 = at(r + uneven(), a1, z), p3 = at(r + uneven(), a0, z);
    const float lit = std::max(0.0f, std::cos(am + kTurn * 0.35f));
    dl->AddQuadFilled(p0, p1, p2, p3, Colour(Mix(mid, bright, 0.10f + 0.55f * lit + tone)));
    dl->AddQuad(p0, p1, p2, p3, IM_COL32(14, 20, 38, 190), 2.5f * u);
    dl->AddLine(p0, p1, Colour(light, 0.55f), 3 * u);
    if (chance() > 0.55f) {
      const ImVec2 x = at((inner + r) / 2, am, z);
      const ImVec2 crack[] = {x, {x.x + 9 * u, x.y + 4 * u}, {x.x + 13 * u, x.y + 10 * u}};
      dl->AddPolyline(crack, 3, IM_COL32(20, 28, 50, 150), 0, 2 * u);
    }
  }
  if (front) return;
  // The light rising out of it, each ray slowly on its own.
  Chance chance(4242);
  for (int i = 0; i < 13; ++i) {
    const float a = -1 + 2 * (float(i) + chance() * 0.7f) / 13;
    const float x = c.x + a * inner * 0.86f, w = r * (0.03f + chance() * 0.07f), h = r * (0.9f + chance() * 0.8f);
    const float lean = a * r * 0.34f, own = 0.26f + 0.10f * std::sin(t * (0.5f + 0.08f * float(i)) + float(i) * 1.7f);
    const ImU32 none = Colour(light, 0), full = Colour(Mix(light, white, 0.25f), own);
    auto across = [&](float k) {
      const float cx = x + lean * k, half = w * (1 + 0.8f * k);
      return std::array<ImVec2, 2>{ImVec2{cx - half, c.y - h * k}, ImVec2{cx + half, c.y - h * k}};
    };
    const auto low = across(0), bend = across(0.16f), high = across(1);
    GradientQuad(dl, {low[0], low[1], bend[1], bend[0]}, {none, none, full, full});
    GradientQuad(dl, {bend[0], bend[1], high[1], high[0]}, {full, full, none, none});
  }
}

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

MenuPage DrawMenuPage(ImDrawList* dl, float width, float height, const char* title, float max_width) {
  MenuPage page;
  page.classic = !NewLook();
  if (page.classic) {
    dl->AddRectFilled({0, 0}, {width, height}, Rgba(6, 10, 30, 120));
    const float w = std::min(width * 0.88f, max_width);
    const ImVec2 p0{(width - w) / 2, height * 0.07f}, p1{(width + w) / 2, height * 0.93f};
    DrawPanel(dl, p0, p1);
    OutlinedLabel(dl, TitleFont(), S(46), {p0.x + S(38), p0.y + S(20)}, kGold, title, S(2.5f));
    page.a = {p0.x + S(38), p0.y + S(100)};
    page.b = {p1.x - S(38), p1.y - S(86)};
    page.hints = {p0.x + S(38), p1.y - S(54)};
    page.hints_right = p1.x - S(38);
    return page;
  }
  dl->AddRectFilled({0, 0}, {width, height}, Rgba(12, 20, 54, 205));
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

void DrawListRow(ImDrawList* dl, ImVec2 a, ImVec2 b, bool active) {
  if (!NewLook()) {
    dl->AddRectFilled(a, b, active ? Rgba(255, 255, 255, 52) : Rgba(255, 255, 255, 14), S(14));
    if (active) dl->AddRect(a, b, kGold, S(14), 0, S(3));
    return;
  }
  if (active) dl->AddRectFilled(a, b, Rgba(70, 112, 196, 150), std::min(S(26), (b.y - a.y) / 2));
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

void DrawMenuBar(ImDrawList* dl, ImVec2 a, ImVec2 b) {
  ImVec2 size;
  const ImTextureID bar = MenuBarTexture(size);
  if (!bar || size.x < 200 || size.y < 1) {
    dl->AddRectFilled(a, b, Rgba(20, 38, 78, 235), (b.y - a.y) / 4);
    return;
  }
  // The ends (90 of 1811 pixels) keep their shape, the middle stretches.
  const float end = 90.0f * (b.y - a.y) / size.y, u = 90.0f / size.x;
  dl->AddImage(bar, a, {a.x + end, b.y}, {0, 0}, {u, 1});
  dl->AddImage(bar, {a.x + end, a.y}, {b.x - end, b.y}, {u, 0}, {1 - u, 1});
  dl->AddImage(bar, {b.x - end, a.y}, b, {1 - u, 0}, {1, 1});
}

}  // namespace skylanders::menu_draw
