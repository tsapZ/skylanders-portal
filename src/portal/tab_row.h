#pragma once

// The layout of a menu's row of tabs (the portal menu's categories, the settings pages):
// SkylandersCoreOfLight #201 showed the portal menu's row running past the menu's right edge with
// all of its tabs. No ImGui here, so it is unit-tested (tests/tab_row_test.cpp).

#include <cstddef>
#include <vector>

namespace skylanders::portal {

struct TabRowLayout {
  float scale = 1.0f;  // of the type, the padding and the gaps (1 = full size)
  size_t first = 0;    // the tabs drawn: first .. last - 1
  size_t last = 0;
  bool more_left = false;   // tabs hidden before `first`
  bool more_right = false;  // and after `last - 1`
};

// `text`: the titles' widths at full size; `pad`: a tab's padding (both sides together) and `gap`
// between two tabs, at full size; `room`: the row's width. Full size when all tabs fit; else the
// largest scale down to `min_scale` at which they do; else `min_scale` and a window of tabs that
// holds `active`, leaving `arrow` at each end for the arrows. `first` is the window's start last
// frame: the window moves only as far as the active tab needs, then fills any room left.
TabRowLayout LayoutTabRow(const std::vector<float>& text, float pad, float gap, float room, size_t active,
                          float min_scale, float arrow, size_t first);

}  // namespace skylanders::portal
