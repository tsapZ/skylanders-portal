// When the portal menu says that a Skylander from an earlier game is weaker in the running one (Imaginators, promised to a
// player on 2026-12-24). The plain logic, tests/older_hint_test.cpp; the window is portal_rex/portal_menu.cpp's.
#pragma once

#include <algorithm>
#include <iterator>
#include <span>
#include <string_view>

#include "portal/figure_catalog.h"

namespace skylanders::portal {

// Whether the figure is a Skylander of a game before `game` (a catalog name). Not what stands beside one (magic items,
// traps, vehicles), nor the unreleased figures, whose own game nobody knows for sure.
inline bool IsOlderSkylander(const SkylanderInfo& sky, std::string_view game) {
  if (game.empty() || sky.game == game) return false;
  constexpr std::string_view kNoSkylander[] = {"Items", "Traps", "Vehicles", "Vehicle Variants", "Unreleased"};
  return std::ranges::find(kNoSkylander, sky.category) == std::end(kNoSkylander);
}

struct OlderHint {
  std::string_view game;       // the running game when older Skylanders are weaker in it; empty: no hint at all
  bool full_strength = false;  // the switch that takes the weakness off is on: nothing to say
  bool wanted = true;          // false after "don't show again"
  bool shown = false;          // since the game was started
  // A Soul Gem or Nuzlocke run. A Skylander that falls there is out for the level or for good (run_rules.h), so how much
  // it takes is part of the run, and the menu doesn't offer to change that in the middle of one.
  bool run = false;
  // A co-op guest is connected: he looks at the host's picture, and neither the figure nor the switch is his.
  bool guest = false;
};

// Whether the hint comes before `figures` (one placement, a swapper's two halves) go on.
inline bool OlderHintDue(const OlderHint& hint, std::span<const SkylanderInfo* const> figures) {
  if (hint.full_strength || !hint.wanted || hint.shown || hint.run || hint.guest) return false;
  return std::ranges::any_of(figures, [&](const SkylanderInfo* sky) { return sky && IsOlderSkylander(*sky, hint.game); });
}

}  // namespace skylanders::portal
