#include "portal/tab_row.h"

#include <algorithm>

namespace skylanders::portal {

TabRowLayout LayoutTabRow(const std::vector<float>& text, float pad, float gap, float room, size_t active,
                          float min_scale, float arrow, size_t first) {
  TabRowLayout out;
  const size_t n = text.size();
  out.last = n;
  if (n == 0) return out;
  active = std::min(active, n - 1);

  float full = gap * float(n - 1);
  for (const float t : text) full += t + pad;
  if (full <= room) return out;
  min_scale = std::clamp(min_scale, 0.01f, 1.0f);
  if (full * min_scale <= room) {
    out.scale = room / full;
    return out;
  }

  // A window at the smallest scale, inside the room the two arrows leave.
  out.scale = min_scale;
  const float avail = room - 2.0f * arrow;
  auto width = [&](size_t a, size_t b) {  // tabs a .. b - 1 with the gaps between them
    float w = gap * min_scale * float(b - a - 1);
    for (size_t i = a; i < b; ++i) w += (text[i] + pad) * min_scale;
    return w;
  };
  size_t a = std::min(first, active);
  while (a < active && width(a, active + 1) > avail) ++a;  // as far right as the active tab needs
  size_t b = active + 1;
  while (b < n && width(a, b + 1) <= avail) ++b;
  while (a > 0 && width(a - 1, b) <= avail) --a;  // room left at the end: show more on the left
  out.first = a;
  out.last = b;
  out.more_left = a > 0;
  out.more_right = b < n;
  return out;
}

}  // namespace skylanders::portal
