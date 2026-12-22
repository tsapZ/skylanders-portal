#include "portal_rex/stone_portal.h"

#include "portal_rex/element_shape.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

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

// A symbol cut into the wall's stone: its shadow, a light lower edge, narrower the more the stone turns away (`turn`, 1
// facing us). `glow` above 0: lit from inside.
void Etch(ImDrawList* dl, ImVec2 c, float r, float turn, portal::Element element, Rgb stone, Rgb light, float glow) {
  const int first = dl->VtxBuffer.Size;
  if (glow > 0) {
    for (int i = 4; i >= 1; --i) dl->AddCircleFilled(c, r * (0.9f + 0.32f * float(i)), Colour(light, 0.10f * glow), 24);
  }
  const ImU32 cut = glow > 0 ? Colour(Mix(light, {255, 255, 255}, 0.35f), 0.55f + 0.40f * glow) : Colour({14, 20, 38}, 0.62f);
  const ImU32 rest = glow > 0 ? Colour(Mix(stone, light, 0.35f)) : Colour(stone);
  const ImVec2 edge{c.x + r * 0.05f, c.y + r * 0.11f};
  DrawElementShape(dl, edge, r, element, IM_COL32(210, 224, 250, 60), IM_COL32(0, 0, 0, 0), IM_COL32(0, 0, 0, 0));
  DrawElementShape(dl, c, r, element, cut, rest, IM_COL32(0, 0, 0, 0));
  for (int i = first; i < dl->VtxBuffer.Size; ++i) {
    float& x = dl->VtxBuffer[i].pos.x;
    x = c.x + (x - c.x) * turn;
  }
}

constexpr int kStones = 22;
constexpr int kRunes = int(portal::Element::kKaos);  // Magic to Kaos, twice around
static_assert(kStones == 2 * kRunes);

// The symbol on stone `i`, counted from the right: from the left Magic to Kaos on the near half, the same behind.
int RuneOf(int i) { return kRunes - i % kRunes; }

// How far the portal at `c` is turned: `element`'s stone comes to the front, the short way (the symbols repeat after half
// a turn). kNone: it stays as it is. Kept in the window's storage by its place, so two portals don't share it.
float Turned(ImVec2 c, portal::Element element, bool still) {
  constexpr float kHalf = kTurn / 2;
  const ImGuiID id = ImGui::GetID("stone portal") ^ (ImGuiID(int(c.x / 16)) * 7919u) ^ (ImGuiID(int(c.y / 16)) * 104729u);
  ImGuiStorage* storage = ImGui::GetStateStorage();
  const float now = storage->GetFloat(id, -1000.0f);
  const bool fresh = now < -999.0f;
  if (element == portal::Element::kNone) return fresh ? 0.0f : now;
  const float front = kTurn / 4 - (float(kRunes - int(element)) + 0.5f) / kStones * kTurn;
  float way = std::fmod(front - now, kHalf);
  if (way > kHalf / 2) way -= kHalf;
  if (way < -kHalf / 2) way += kHalf;
  const float turned = fresh || still ? front : now + way * std::min(1.0f, ImGui::GetIO().DeltaTime * 7.0f);
  storage->SetFloat(id, std::fmod(turned, kTurn));
  return turned;
}

}  // namespace

void DrawStonePortal(ImDrawList* dl, ImVec2 c, float r, ImU32 light_colour, bool front, portal::Element element,
                     bool still) {
  const Rgb light{float(light_colour & 0xFF), float((light_colour >> 8) & 0xFF), float((light_colour >> 16) & 0xFF)};
  const Rgb dark{34, 42, 62}, mid{92, 106, 136}, bright{186, 200, 226}, white{255, 255, 255};
  const float u = r / 280.0f, wall = r * 0.30f, lip = r * 0.10f, inner = r * 0.76f;
  const float t = still ? 0.5f : float(ImGui::GetTime());
  auto at = [&](float radius, float a, float z) {
    return ImVec2{c.x + std::cos(a) * radius, c.y + std::sin(a) * radius * kFlat - z};
  };
  // Turned on once a frame, with the far half: both halves stand the same way.
  const float turned = Turned(c, front ? portal::Element::kNone : element, still);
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
  auto depth = [&](int i) { return std::sin((float(i) + 0.5f) / kStones * kTurn + turned); };
  std::sort(order.begin(), order.end(), [&](int a, int b) { return depth(a) < depth(b); });
  for (const int i : order) {
    if ((depth(i) >= 0.02f) != front) continue;
    Chance chance(uint32_t(977 + i * 131));
    const float a0 = turned + float(i) / kStones * kTurn + 0.012f, a1 = turned + float(i + 1) / kStones * kTurn - 0.012f;
    const float am = (a0 + a1) / 2;
    const float tone = chance() * 0.16f, z = lip * (0.86f + chance() * 0.22f);
    const int rune = RuneOf(i);
    if (std::sin(am) > -0.12f) {
      // The wall outside, two courses.
      const float side = std::max(0.0f, std::cos(am - kTurn * 0.40f));
      for (int row = 0; row < 2; ++row) {
        const float top = z - float(row) * (wall + z) / 2, bottom = top - (wall + z) / 2 + 2 * u;
        const float wide = r * (1 + float(row) * 0.035f);
        dl->AddQuadFilled(at(wide, a0, top), at(wide, a1, top), at(wide * 1.02f, a1, bottom), at(wide * 1.02f, a0, bottom),
                          Colour(Mix(dark, mid, 0.18f + 0.55f * side + tone - float(row) * 0.10f)));
        dl->AddLine(at(wide, a0, top - 2 * u), at(wide, a1, top - 2 * u), IM_COL32(200, 216, 244, 56), 2 * u);
        if (row == 0 && front) {
          const Rgb stone = Mix(dark, mid, 0.18f + 0.55f * side + tone);
          const bool chosen = rune == int(element);
          Etch(dl, at(wide * 1.01f, am, (top + bottom) / 2 - 1 * u), r * 0.062f, std::max(0.25f, std::sin(am)),
               portal::Element(rune), stone, light, chosen ? 0.75f + 0.25f * std::sin(t * 1.6f) : 0.0f);
        }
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

}  // namespace skylanders::menu_draw
