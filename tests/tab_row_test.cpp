// tab_row: the layout of a menu's row of tabs (SkylandersCoreOfLight #201).

#include <vector>

#include "portal/tab_row.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  // Five tabs of 60 + padding 40, gaps 10: 540 at full size.
  const std::vector<float> text(5, 60.0f);

  // Room enough: full size, all tabs, no arrows.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 600, 2, 0.75f, 20, 0);
    CHECK(l.scale == 1.0f);
    CHECK(l.first == 0 && l.last == 5);
    CHECK(!l.more_left && !l.more_right);
  }
  // A little short: smaller, still all of them.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 432, 4, 0.75f, 20, 0);
    CHECK(l.scale > 0.79f && l.scale < 0.81f);
    CHECK(l.first == 0 && l.last == 5);
    CHECK(!l.more_left && !l.more_right);
  }
  // Too short even at 0.75 (405): a window with the active tab. At 0.75 a tab is 75 wide, a gap 7.5;
  // room 300 less two arrows of 20 is 260: three tabs (240).
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 300, 0, 0.75f, 20, 0);
    CHECK(l.scale == 0.75f);
    CHECK(l.first == 0 && l.last == 3);
    CHECK(!l.more_left && l.more_right);
  }
  // The active tab past the window moves it only as far as needed.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 300, 3, 0.75f, 20, 0);
    CHECK(l.first == 1 && l.last == 4);
    CHECK(l.more_left && l.more_right);
  }
  // The last tab: the window ends there, nothing hidden on the right.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 300, 4, 0.75f, 20, 1);
    CHECK(l.first == 2 && l.last == 5);
    CHECK(l.more_left && !l.more_right);
  }
  // Back to a tab inside the old window: it stays put.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 300, 3, 0.75f, 20, 2);
    CHECK(l.first == 2 && l.last == 5);
  }
  // Back to a tab left of it: the window starts there.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 300, 0, 0.75f, 20, 2);
    CHECK(l.first == 0 && l.last == 3);
  }
  // A stale window start past the end and an active index past the end are clamped.
  {
    const TabRowLayout l = LayoutTabRow(text, 40, 10, 300, 9, 0.75f, 20, 9);
    CHECK(l.first == 2 && l.last == 5);
  }
  // One tab wider than the room still shows, alone.
  {
    const TabRowLayout l = LayoutTabRow({500.0f, 60.0f}, 40, 10, 200, 0, 0.75f, 20, 0);
    CHECK(l.first == 0 && l.last == 1);
    CHECK(!l.more_left && l.more_right);
  }
  // No tabs: nothing to draw.
  {
    const TabRowLayout l = LayoutTabRow({}, 40, 10, 300, 0, 0.75f, 20, 0);
    CHECK(l.first == 0 && l.last == 0);
  }
  return Finish("tab_row");
}
