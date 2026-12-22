#include "portal_rex/element_shape.h"

#include <cmath>
#include <vector>

namespace skylanders::menu_draw {

using portal::Element;

void DrawElementShape(ImDrawList* dl, ImVec2 c, float r, Element element, ImU32 fill,
                      ImU32 detail, ImU32 glow) {
  constexpr float kPi = 3.14159265f;
  auto P = [&](float x, float y) { return ImVec2{c.x + x * r, c.y + y * r}; };
  auto sparkle = [&](float x, float y, float s, ImU32 col) {
    const ImVec2 pts[] = {P(x, y - s),          P(x + s * 0.24f, y - s * 0.24f), P(x + s, y),
                          P(x + s * 0.24f, y + s * 0.24f), P(x, y + s),
                          P(x - s * 0.24f, y + s * 0.24f), P(x - s, y),
                          P(x - s * 0.24f, y - s * 0.24f)};
    dl->AddConcavePolyFilled(pts, 8, col);
  };
  std::vector<ImVec2> pts;
  switch (element) {
    case Element::kMagic: {
      // Eight points, the upright ones the longest.
      for (int i = 0; i < 16; ++i) {
        const float a = -kPi / 2 + float(i) * kPi / 8.0f;
        const float reach = i % 2 ? 0.30f : i % 4 ? 0.62f : 1.0f;
        pts.push_back(P(std::cos(a) * reach, std::sin(a) * reach));
      }
      dl->AddConcavePolyFilled(pts.data(), int(pts.size()), fill);
      dl->AddCircleFilled(c, r * 0.17f, glow);
      break;
    }
    case Element::kEarth: {
      pts = {P(-1.0f, 0.78f),  P(-0.42f, -0.42f), P(-0.16f, 0.02f),
             P(0.28f, -0.88f), P(1.0f, 0.78f)};
      dl->AddConcavePolyFilled(pts.data(), int(pts.size()), fill);
      // Snow caps and a ridge line.
      const ImVec2 cap[] = {P(0.28f, -0.88f), P(0.47f, -0.50f), P(0.32f, -0.58f),
                            P(0.20f, -0.46f), P(0.10f, -0.52f)};
      dl->AddConcavePolyFilled(cap, 5, glow);
      const ImVec2 cap2[] = {P(-0.42f, -0.42f), P(-0.28f, -0.16f), P(-0.40f, -0.22f),
                             P(-0.54f, -0.18f)};
      dl->AddConcavePolyFilled(cap2, 4, glow);
      const ImVec2 ridge[] = {P(0.28f, -0.60f), P(0.10f, 0.05f), P(0.30f, 0.55f)};
      dl->AddPolyline(ridge, 3, detail, 0, r * 0.08f);
      break;
    }
    case Element::kWater: {
      pts.push_back(P(0.0f, -1.0f));
      for (int i = 0; i <= 20; ++i) {
        const float a = -0.52f + i * (kPi + 1.04f) / 20.0f;
        pts.push_back(P(std::cos(a) * 0.68f, 0.28f + std::sin(a) * 0.68f));
      }
      dl->AddConvexPolyFilled(pts.data(), int(pts.size()), fill);
      std::vector<ImVec2> wave;
      for (int i = 0; i <= 12; ++i) {
        const float t = float(i) / 12.0f;
        wave.push_back(P(-0.52f + 1.04f * t, 0.42f + std::sin(t * 2.0f * kPi) * 0.10f));
      }
      dl->AddPolyline(wave.data(), int(wave.size()), detail, 0, r * 0.09f);
      dl->AddCircleFilled(P(-0.24f, 0.02f), r * 0.13f, glow);
      break;
    }
    case Element::kFire: {
      pts = {P(0.05f, -1.0f),  P(0.30f, -0.52f), P(0.58f, -0.74f), P(0.56f, -0.24f),
             P(0.80f, 0.12f),  P(0.70f, 0.62f),  P(0.34f, 0.94f),  P(-0.10f, 0.98f),
             P(-0.56f, 0.82f), P(-0.80f, 0.40f), P(-0.72f, -0.10f), P(-0.50f, -0.40f),
             P(-0.42f, -0.04f), P(-0.22f, -0.48f)};
      dl->AddConcavePolyFilled(pts.data(), int(pts.size()), fill);
      const ImVec2 inner[] = {P(0.02f, -0.16f), P(0.22f, 0.20f), P(0.38f, 0.06f),
                              P(0.40f, 0.48f),  P(0.12f, 0.80f), P(-0.22f, 0.76f),
                              P(-0.40f, 0.46f), P(-0.20f, 0.12f)};
      dl->AddConcavePolyFilled(inner, 8, glow);
      break;
    }
    case Element::kTech: {
      const int teeth = 10;
      const float step = 2.0f * kPi / teeth;
      for (int i = 0; i < teeth; ++i) {
        const float a = i * step;
        pts.push_back(P(std::cos(a - step * 0.20f), std::sin(a - step * 0.20f)));
        pts.push_back(P(std::cos(a + step * 0.20f), std::sin(a + step * 0.20f)));
        pts.push_back(P(std::cos(a + step * 0.30f) * 0.76f, std::sin(a + step * 0.30f) * 0.76f));
        pts.push_back(P(std::cos(a + step * 0.70f) * 0.76f, std::sin(a + step * 0.70f) * 0.76f));
      }
      dl->AddConcavePolyFilled(pts.data(), int(pts.size()), fill);
      dl->AddCircle(c, r * 0.52f, glow, 0, r * 0.08f);
      dl->AddCircleFilled(c, r * 0.28f, detail);
      break;
    }
    case Element::kUndead: {
      dl->AddCircleFilled(P(0.0f, -0.16f), r * 0.78f, fill);
      dl->AddRectFilled(P(-0.42f, 0.30f), P(0.42f, 0.90f), fill, r * 0.16f);
      // Eye sockets, nose, teeth.
      const ImVec2 eye_l[] = {P(-0.52f, -0.24f), P(-0.10f, -0.14f), P(-0.20f, 0.18f),
                              P(-0.46f, 0.12f)};
      const ImVec2 eye_r[] = {P(0.52f, -0.24f), P(0.46f, 0.12f), P(0.20f, 0.18f),
                              P(0.10f, -0.14f)};
      dl->AddConvexPolyFilled(eye_l, 4, detail);
      dl->AddConvexPolyFilled(eye_r, 4, detail);
      const ImVec2 nose[] = {P(0.0f, 0.22f), P(0.10f, 0.42f), P(-0.10f, 0.42f)};
      dl->AddConvexPolyFilled(nose, 3, detail);
      for (float x : {-0.21f, 0.0f, 0.21f}) {
        dl->AddLine(P(x, 0.62f), P(x, 0.90f), detail, r * 0.07f);
      }
      dl->AddCircleFilled(P(-0.34f, -0.56f), r * 0.10f, glow);
      break;
    }
    case Element::kLife: {
      // Three leaves from one stem.
      auto leaf = [&](ImVec2 from, ImVec2 tip, float half) {
        const float dx = tip.x - from.x, dy = tip.y - from.y;
        ImVec2 points[24];
        for (int i = 0; i < 24; ++i) {
          const float t = i <= 12 ? float(i) / 12.0f : float(24 - i) / 12.0f;
          const float side = (i <= 12 ? 1.0f : -1.0f) * half * std::sin(kPi * std::pow(t, 0.8f));
          points[i] = P(from.x + dx * t - dy * side, from.y + dy * t + dx * side);
        }
        dl->AddConvexPolyFilled(points, 24, fill);
        dl->AddLine(P(from.x + dx * 0.12f, from.y + dy * 0.12f), P(from.x + dx * 0.72f, from.y + dy * 0.72f), detail, r * 0.07f);
      };
      leaf({0.0f, 0.34f}, {0.0f, -1.0f}, 0.26f);
      leaf({-0.10f, 0.78f}, {-0.98f, -0.14f}, 0.24f);
      leaf({0.10f, 0.78f}, {0.98f, -0.14f}, 0.24f);
      break;
    }
    case Element::kAir: {
      // A swirl that gets wider outwards.
      constexpr int kSteps = 48;
      ImVec2 outside[kSteps + 1], inside[kSteps + 1];
      for (int i = 0; i <= kSteps; ++i) {
        const float t = float(i) / kSteps, a = 0.5f * kPi + t * 3.7f * kPi;
        const float mid = 0.10f + 0.72f * t, half = 0.07f + 0.09f * std::sin(kPi * std::min(1.0f, 0.12f + t * 0.80f));
        outside[i] = P(std::cos(a) * (mid + half), std::sin(a) * (mid + half));
        inside[i] = P(std::cos(a) * (mid - half), std::sin(a) * (mid - half));
      }
      for (int i = 0; i < kSteps; ++i) {
        const ImVec2 piece[] = {outside[i], outside[i + 1], inside[i + 1], inside[i]};
        const ImDrawListFlags flags = dl->Flags;
        dl->Flags &= ~ImDrawListFlags_AntiAliasedFill;  // soft edges between the pieces would show as lines
        dl->AddConvexPolyFilled(piece, 4, fill);
        dl->Flags = flags;
      }
      break;
    }
    case Element::kLight: {
      for (int i = 0; i < 12; ++i) {
        const float a = i * kPi / 6.0f;
        const float len = (i % 2) ? 0.78f : 1.0f;
        const ImVec2 ray[] = {P(std::cos(a) * len, std::sin(a) * len),
                              P(std::cos(a + 0.20f) * 0.56f, std::sin(a + 0.20f) * 0.56f),
                              P(std::cos(a - 0.20f) * 0.56f, std::sin(a - 0.20f) * 0.56f)};
        dl->AddConvexPolyFilled(ray, 3, fill);
      }
      dl->AddCircleFilled(c, r * 0.50f, fill);
      dl->AddCircleFilled(c, r * 0.30f, glow);
      break;
    }
    case Element::kDark: {
      for (int i = 0; i <= 24; ++i) {
        const float a = 0.55f + i * (2.0f * kPi - 1.1f) / 24.0f;
        pts.push_back(P(std::cos(a) * 0.95f, std::sin(a) * 0.95f));
      }
      for (int i = 24; i >= 0; --i) {
        const float a = 1.05f + i * (2.0f * kPi - 2.1f) / 24.0f;
        pts.push_back(P(0.40f + std::cos(a) * 0.68f, -0.20f + std::sin(a) * 0.68f));
      }
      dl->AddConcavePolyFilled(pts.data(), int(pts.size()), fill);
      sparkle(0.62f, 0.42f, 0.22f, fill);
      break;
    }
    case Element::kKaos: {
      // The mark on his forehead: six petals around nothing, the upper one the longest.
      struct Petal { float degrees, from, to, half; };
      static constexpr Petal kPetals[] = {{-90, 0.26f, 0.98f, 0.24f}, {-12, 0.34f, 0.86f, 0.19f}, {33, 0.34f, 0.84f, 0.17f},
                                          {90, 0.34f, 0.92f, 0.16f},  {147, 0.34f, 0.84f, 0.17f}, {192, 0.34f, 0.86f, 0.19f}};
      for (const Petal& petal : kPetals) {
        const float a = petal.degrees * kPi / 180.0f, ca = std::cos(a), sa = std::sin(a);
        ImVec2 points[16];
        for (int i = 0; i < 16; ++i) {
          const float t = float(i) * kPi / 8.0f;
          const float along = (petal.from + petal.to) * 0.5f + std::cos(t) * (petal.to - petal.from) * 0.5f;
          const float across = std::sin(t) * petal.half * (1.0f - 0.45f * std::cos(t));  // wider inside, narrow at its tip
          points[i] = P(ca * along - sa * across, sa * along + ca * across);
        }
        dl->AddConvexPolyFilled(points, 16, fill);
      }
      break;
    }
    case Element::kNone: {
      // A magic item: a cut gem.
      const ImVec2 gem[] = {P(-0.62f, -0.50f), P(0.62f, -0.50f), P(0.95f, -0.12f),
                            P(0.0f, 0.92f),    P(-0.95f, -0.12f)};
      dl->AddConvexPolyFilled(gem, 5, fill);
      dl->AddLine(P(-0.95f, -0.12f), P(0.95f, -0.12f), detail, r * 0.07f);
      dl->AddLine(P(-0.30f, -0.50f), P(-0.40f, -0.12f), detail, r * 0.06f);
      dl->AddLine(P(0.30f, -0.50f), P(0.40f, -0.12f), detail, r * 0.06f);
      dl->AddLine(P(-0.40f, -0.12f), P(0.0f, 0.92f), detail, r * 0.06f);
      dl->AddLine(P(0.40f, -0.12f), P(0.0f, 0.92f), detail, r * 0.06f);
      const ImVec2 shine[] = {P(-0.55f, -0.42f), P(-0.30f, -0.42f), P(-0.36f, -0.20f),
                              P(-0.70f, -0.20f)};
      dl->AddConvexPolyFilled(shine, 4, glow);
      break;
    }
  }
}

void DrawToyKindMark(ImDrawList* dl, ImVec2 c, float r, portal::ToyKind kind, int alpha, ImTextureID art) {
  using portal::ToyKind;
  if (kind == ToyKind::kNone) return;
  constexpr float kPi = 3.14159265f;
  const ImU32 disc = IM_COL32(14, 20, 46, alpha), gold = IM_COL32(250, 204, 74, alpha), dark = IM_COL32(206, 146, 34, alpha);
  if (art && kind == ToyKind::kSwapper) {
    // The game's symbol is a finished sign with a dark ground of its own.
    const float q = r * 1.18f;
    dl->AddImage(art, {c.x - q, c.y - q}, {c.x + q, c.y + q}, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, alpha));
    return;
  }
  dl->AddCircleFilled(c, r, dark, 32);
  dl->AddCircleFilled(c, r * 0.90f, disc, 32);
  if (art) {
    const float q = r * 0.86f;
    dl->AddImage(art, {c.x - q, c.y - q}, {c.x + q, c.y + q}, {0, 0}, {1, 1}, IM_COL32(255, 255, 255, alpha));
    return;
  }
  const float s = r * 0.66f;
  auto P = [&](float x, float y) { return ImVec2{c.x + x * s, c.y + y * s}; };
  switch (kind) {
    case ToyKind::kGiant: {
      // A broad head with two horns.
      for (const float side : {-1.0f, 1.0f}) {
        ImVec2 horn[14];
        for (int i = 0; i < 7; ++i) {
          const float t = float(i) / 6.0f, a = 0.15f * kPi - t * 0.62f * kPi, thick = 0.24f * (1.0f - t);
          const float x = 0.42f + std::cos(a) * 0.46f, y = -0.34f + std::sin(a) * 0.54f;
          horn[i] = P(side * (x + std::cos(a) * thick), y + std::sin(a) * thick);
          horn[13 - i] = P(side * (x - std::cos(a) * thick), y - std::sin(a) * thick);
        }
        dl->AddConcavePolyFilled(horn, 14, gold);
      }
      const ImVec2 head[] = {P(-0.62f, -0.22f), P(-0.30f, -0.40f), P(0.30f, -0.40f), P(0.62f, -0.22f), P(0.44f, 0.72f),
                             P(0.16f, 0.94f),   P(-0.16f, 0.94f),  P(-0.44f, 0.72f)};
      dl->AddConvexPolyFilled(head, 8, gold);
      for (const float side : {-1.0f, 1.0f}) {
        const ImVec2 eye[] = {P(side * 0.10f, 0.14f), P(side * 0.42f, -0.02f), P(side * 0.36f, 0.24f)};
        dl->AddTriangleFilled(eye[0], eye[1], eye[2], disc);
      }
      break;
    }
    case ToyKind::kSwapper: {
      // One arrow up, one down: the halves change places.
      for (const float way : {-1.0f, 1.0f}) {
        dl->AddTriangleFilled(P(way * 0.42f - 0.46f, way * 0.18f), P(way * 0.42f + 0.46f, way * 0.18f), P(way * 0.42f, way * 0.98f), gold);
        dl->AddRectFilled(P(way * 0.42f - 0.19f, way > 0 ? -0.72f : -0.20f), P(way * 0.42f + 0.19f, way > 0 ? 0.20f : 0.72f), gold);
      }
      break;
    }
    case ToyKind::kTrapMaster: {
      // A cut crystal.
      const ImVec2 left[] = {P(-0.05f, -1.08f), P(-0.05f, 1.08f), P(-0.62f, 0.40f), P(-0.62f, -0.46f)};
      const ImVec2 right[] = {P(0.05f, -1.08f), P(0.62f, -0.46f), P(0.62f, 0.40f), P(0.05f, 1.08f)};
      dl->AddConvexPolyFilled(left, 4, gold);
      dl->AddConvexPolyFilled(right, 4, dark);
      break;
    }
    case ToyKind::kSuperCharger: {
      // A steering wheel.
      dl->AddCircle(c, s * 0.88f, gold, 32, s * 0.26f);
      for (const float a : {0.0f, kPi, kPi / 2}) dl->AddLine(c, P(std::cos(a) * 0.8f, std::sin(a) * 0.8f), gold, s * 0.26f);
      dl->AddCircleFilled(c, s * 0.28f, gold, 16);
      break;
    }
    case ToyKind::kSensei: {
      // A bud between two leaves.
      const ImVec2 bud[] = {P(0, -1.0f), P(0.30f, -0.22f), P(0, 0.56f), P(-0.30f, -0.22f)};
      dl->AddConvexPolyFilled(bud, 4, gold);
      dl->PathArcTo(P(0, -0.02f), s * 0.80f, -0.12f * kPi, 1.12f * kPi, 24);
      dl->PathStroke(gold, 0, s * 0.30f);
      break;
    }
    case ToyKind::kNone:
      break;
  }
}

}  // namespace skylanders::menu_draw
