#include "portal/player_ring.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace skylanders::portal {
namespace {

struct Pt {
  float x, y;
};

// The arc and the letters: white (255 255 255) at alpha 153 in the game's two rings.
bool IsWhite(const uint8_t* p) { return p[3] > 100 && std::min({p[0], p[1], p[2]}) > 200; }

// The white pixels as 4-connected areas: a label per pixel (-1 for none), the pixel count per label.
std::vector<int> WhiteAreas(const RingImage& img, std::vector<int>& sizes) {
  const int w = img.width, h = img.height;
  std::vector<int> label(size_t(w) * h, -1);
  std::vector<int> stack;
  for (int i = 0; i < w * h; ++i) {
    if (label[i] >= 0 || !IsWhite(&img.rgba[size_t(i) * 4])) continue;
    const int id = int(sizes.size());
    sizes.push_back(0);
    label[i] = id;
    stack.push_back(i);
    while (!stack.empty()) {
      const int j = stack.back();
      stack.pop_back();
      ++sizes[id];
      const int x = j % w, y = j / w;
      const int next[4][2] = {{x + 1, y}, {x - 1, y}, {x, y + 1}, {x, y - 1}};
      for (const auto& q : next) {
        if (q[0] < 0 || q[1] < 0 || q[0] >= w || q[1] >= h) continue;
        const int k = q[1] * w + q[0];
        if (label[k] < 0 && IsWhite(&img.rgba[size_t(k) * 4])) {
          label[k] = id;
          stack.push_back(k);
        }
      }
    }
  }
  return label;
}

float SegmentDistance(Pt p, Pt a, Pt b) {
  const float dx = b.x - a.x, dy = b.y - a.y;
  const float len2 = dx * dx + dy * dy;
  float t = len2 > 0 ? ((p.x - a.x) * dx + (p.y - a.y) * dy) / len2 : 0.0f;
  t = std::clamp(t, 0.0f, 1.0f);
  return std::hypot(p.x - (a.x + t * dx), p.y - (a.y + t * dy));
}

void Arc(std::vector<Pt>& pts, Pt c, float r, float from_deg, float to_deg) {
  constexpr int kSteps = 12;
  for (int i = 0; i <= kSteps; ++i) {
    const float a = (from_deg + (to_deg - from_deg) * i / kSteps) * 3.14159265f / 180.0f;
    pts.push_back({c.x + r * std::cos(a), c.y + r * std::sin(a)});
  }
}

struct Glyph {
  float width;
  std::vector<std::vector<Pt>> strokes;
};

// Round-stroke letters in a box one unit high, y down (the style of prompt_icons.cpp's button labels).
Glyph GlyphOf(char ch) {
  switch (ch) {
    case 'P': {
      std::vector<Pt> s = {{0, 1}, {0, 0}, {0.26f, 0}};
      Arc(s, {0.26f, 0.25f}, 0.25f, 270, 450);
      s.push_back({0, 0.5f});
      return {0.52f, {s}};
    }
    case '3': {
      std::vector<Pt> s;
      Arc(s, {0.27f, 0.25f}, 0.25f, 205, 450);
      Arc(s, {0.27f, 0.75f}, 0.25f, 270, 520);
      return {0.54f, {s}};
    }
    case '4':
      return {0.60f, {{{0.42f, 1}, {0.42f, 0}, {0, 0.68f}, {0.60f, 0.68f}}}};
    default:
      return {0.5f, {}};
  }
}

// How much of each pixel round strokes `width` wide along the lines cover (0..1, one pixel of soft edge).
std::vector<float> Ink(int w, int h, const std::vector<std::vector<Pt>>& lines, float width) {
  std::vector<float> ink(size_t(w) * h, 0.0f);
  for (int y = 0; y < h; ++y) {
    for (int x = 0; x < w; ++x) {
      const Pt p = {x + 0.5f, y + 0.5f};
      float d = 1e9f;
      for (const auto& line : lines) {
        for (size_t i = 1; i < line.size(); ++i) d = std::min(d, SegmentDistance(p, line[i - 1], line[i]));
      }
      ink[size_t(y) * w + x] = std::clamp(width / 2 - d + 0.5f, 0.0f, 1.0f);
    }
  }
  return ink;
}

// Three box blurs of radius r one after the other (close to a Gaussian), rows then columns.
std::vector<float> Blur(std::vector<float> v, int w, int h, int r) {
  std::vector<float> tmp(v.size());
  for (int pass = 0; pass < 3; ++pass) {
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        float s = 0;
        for (int k = -r; k <= r; ++k) s += v[size_t(y) * w + std::clamp(x + k, 0, w - 1)];
        tmp[size_t(y) * w + x] = s / (2 * r + 1);
      }
    }
    for (int y = 0; y < h; ++y) {
      for (int x = 0; x < w; ++x) {
        float s = 0;
        for (int k = -r; k <= r; ++k) s += tmp[size_t(std::clamp(y + k, 0, h - 1)) * w + x];
        v[size_t(y) * w + x] = s / (2 * r + 1);
      }
    }
  }
  return v;
}

// Straight-alpha "over": colour (0..1) at alpha `a` onto the pixel.
void Over(uint8_t* p, float r, float g, float b, float a) {
  if (a <= 0) return;
  const float da = p[3] / 255.0f;
  const float oa = a + da * (1 - a);
  const auto mix = [&](float s, uint8_t d) {
    return uint8_t(std::clamp((s * a + d / 255.0f * da * (1 - a)) / oa, 0.0f, 1.0f) * 255.0f + 0.5f);
  };
  p[0] = mix(r, p[0]);
  p[1] = mix(g, p[1]);
  p[2] = mix(b, p[2]);
  p[3] = uint8_t(std::clamp(oa, 0.0f, 1.0f) * 255.0f + 0.5f);
}

}  // namespace

RingColour PlayerRingColour(int player) {
  switch (player) {
    case 3:
      return {0.30f, 0.55f, 1.00f};
    case 4:
      return {1.00f, 0.85f, 0.15f};
    default:
      return {1, 1, 1};
  }
}

std::optional<RingImage> MakePlayerRing(const RingImage& p1, int player) {
  if (player != 3 && player != 4) return std::nullopt;
  const int w = p1.width, h = p1.height;
  if (w < 16 || h < 16 || p1.rgba.size() != size_t(w) * h * 4) return std::nullopt;

  // The arc is the biggest white area, every other one a letter.
  std::vector<int> sizes;
  const std::vector<int> label = WhiteAreas(p1, sizes);
  if (sizes.size() < 2) return std::nullopt;
  const int arc = int(std::max_element(sizes.begin(), sizes.end()) - sizes.begin());
  int x0 = w, y0 = h, x1 = -1, y1 = -1, letter_pixels = 0;
  for (int i = 0; i < w * h; ++i) {
    if (label[i] < 0 || label[i] == arc) continue;
    const int x = i % w, y = i / w;
    x0 = std::min(x0, x), x1 = std::max(x1, x), y0 = std::min(y0, y), y1 = std::max(y1, y);
    ++letter_pixels;
  }
  if (letter_pixels == 0 || sizes[arc] < 2 * letter_pixels) return std::nullopt;
  // The letters sit in the arc's gap: below the middle, centred, smaller than a third of the picture each way, and
  // tall enough for the new ones (below 6 pixels the stroke takes their whole height and they come out mirrored).
  // Anything else isn't player 1's ring as the game has it (a white spot elsewhere would widen the box over the arc).
  const float mid_x = (w - 1) / 2.0f, mid_y = (h - 1) / 2.0f;
  const int box_w = x1 - x0 + 1, box_tall = y1 - y0 + 1;
  if (y0 <= mid_y || std::abs((x0 + x1) / 2.0f - mid_x) > w / 8.0f || box_w > w / 3 || box_tall > h / 3 ||
      box_tall < 6) {
    return std::nullopt;
  }

  // The letters and their glow (grown by kGrow) taken out; the glow behind them rebuilt per distance from the middle
  // from the median alpha of the gap's other pixels at that distance (the middle's glow is round).
  constexpr int kGrow = 5;
  std::vector<uint8_t> grown(size_t(w) * h, 0);
  for (int i = 0; i < w * h; ++i) {
    if (label[i] < 0 || label[i] == arc) continue;
    const int x = i % w, y = i / w;
    for (int yy = std::max(0, y - kGrow); yy <= std::min(h - 1, y + kGrow); ++yy) {
      for (int xx = std::max(0, x - kGrow); xx <= std::min(w - 1, x + kGrow); ++xx) grown[size_t(yy) * w + xx] = 1;
    }
  }
  const float cx = (w - 1) / 2.0f, cy = (h - 1) / 2.0f;
  std::vector<std::vector<uint8_t>> by_radius(size_t(std::hypot(float(w), float(h))) + 2);
  for (int y = std::max(0, y0 - kGrow); y < h; ++y) {
    for (int x = std::max(0, x0 - 3 * kGrow); x <= std::min(w - 1, x1 + 3 * kGrow); ++x) {
      if (grown[size_t(y) * w + x]) continue;
      by_radius[size_t(std::hypot(x - cx, y - cy))].push_back(p1.rgba[(size_t(y) * w + x) * 4 + 3]);
    }
  }
  const auto alpha_at = [&](int r) -> uint8_t {
    for (int d = 0; d <= 5; ++d) {
      for (const int k : {r - d, r + d}) {
        if (k < 0 || size_t(k) >= by_radius.size() || by_radius[size_t(k)].empty()) continue;
        std::vector<uint8_t> v = by_radius[size_t(k)];
        std::nth_element(v.begin(), v.begin() + v.size() / 2, v.end());
        return v[v.size() / 2];
      }
    }
    return 0;
  };
  RingImage out = p1;
  for (int i = 0; i < w * h; ++i) {
    if (!grown[i]) continue;
    uint8_t* p = &out.rgba[size_t(i) * 4];
    p[0] = 200, p[1] = 0, p[2] = 0;  // glow (its colour comes next)
    p[3] = alpha_at(int(std::hypot(i % w - cx, i / w - cy)));
  }

  // Recolour: white stays white, the glow (G = B = 0 in player 1's) takes the player's colour, between by whiteness.
  const RingColour c = PlayerRingColour(player);
  for (int i = 0; i < w * h; ++i) {
    uint8_t* p = &out.rgba[size_t(i) * 4];
    const float t = std::min(p[1], p[2]) / 255.0f;
    p[0] = uint8_t(255.0f * (c.r * (1 - t) + t) + 0.5f);
    p[1] = uint8_t(255.0f * (c.g * (1 - t) + t) + 0.5f);
    p[2] = uint8_t(255.0f * (c.b * (1 - t) + t) + 0.5f);
  }

  // "P<n>" in the letters' box: strokes reach half a stroke past their lines, so the glyphs are one stroke smaller.
  const std::string text = {'P', char('0' + player)};
  constexpr float kGap = 0.30f;
  const float box_h = float(y1 - y0 + 1);
  const float stroke = std::max(1.5f, box_h * 0.21f);
  const float glyph_h = box_h - stroke;
  float text_w = 0;
  for (size_t i = 0; i < text.size(); ++i) text_w += GlyphOf(text[i]).width + (i ? kGap : 0);
  float x = (x0 + x1 + 1) / 2.0f - text_w * glyph_h / 2;
  const float top = (y0 + y1 + 1) / 2.0f - glyph_h / 2;
  std::vector<std::vector<Pt>> lines;
  for (const char ch : text) {
    const Glyph g = GlyphOf(ch);
    for (const auto& s : g.strokes) {
      std::vector<Pt> pts;
      for (const Pt& p : s) pts.push_back({x + p.x * glyph_h, top + p.y * glyph_h});
      lines.push_back(std::move(pts));
    }
    x += (g.width + kGap) * glyph_h;
  }
  const std::vector<float> ink = Ink(w, h, lines, stroke);
  const std::vector<float> glow = Blur(ink, w, h, 2);
  for (int i = 0; i < w * h; ++i) {
    uint8_t* p = &out.rgba[size_t(i) * 4];
    Over(p, c.r, c.g, c.b, std::min(1.0f, glow[size_t(i)] * 2.2f));
    Over(p, 1, 1, 1, ink[size_t(i)]);
  }
  return out;
}

}  // namespace skylanders::portal
