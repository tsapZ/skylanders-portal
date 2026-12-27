#pragma once

// The quick swap wheel (SkylandersCoreOfLight #280): hold a button, point at a Skylander with the right stick, let go.
// Which Skylander sits where, and which one the stick points at. No ImGui and no files here, so it is unit-tested
// (tests/swap_wheel_test.cpp).

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace skylanders::portal {

constexpr int kWheelSlots = 8;  // one per element of the first three games, and what a thumb still hits

// An entry is whatever names a figure (or a top and bottom half); empty: nothing there.
using WheelSlots = std::array<std::string, kWheelSlots>;

// The wheel for these pinned and recently played entries (newest first), given what it showed before. Who is in it
// already stays in their place, so a direction learnt once goes on working; pins go in before recent ones, and a new
// one takes the first free place, clockwise from the top.
WheelSlots FillWheel(const WheelSlots& before, const std::vector<std::string>& pinned,
                     const std::vector<std::string>& recent);

// The place the stick points at (0 at the top, clockwise; y is up, both -1 .. 1). `current`: the place chosen until now.
// A stick near its middle keeps it, so the thumb may let go first, and at the border between two places it takes a
// little more to leave the current one, so it doesn't flicker. Nothing chosen yet and a stick at rest: nullopt.
std::optional<int> PointAt(float x, float y, std::optional<int> current);

// The pages behind the first one: all of the player's own figures, a page per element, then what goes on beside a
// Skylander (magic items, traps, vehicles).
constexpr int kWheelExtras = 100;    // groups from here on are no Skylanders
constexpr int kWheelExtraPages = 3;  // such a group may fill this many pages; an element has one

// One figure (or a top and bottom half) that may go on now.
struct WheelFigure {
  std::string key;        // as in WheelSlots
  std::string character;  // figures of one character share a place
  std::string name;       // as the player reads it
  int group = 0;          // its page: the element's rank, or kWheelExtras and up
  uint64_t used = 0;      // how much it was used; 0: never
  int64_t changed = 0;    // the file's time, any unit
  bool picked = false;    // the version the player chose for this character
  bool free = true;       // no other player has it on
};

struct WheelPage {
  int group = 0;
  WheelSlots slots;
};

// Who is on which page, the groups in ascending order; a group without anybody has no page. For a character the version
// the player picked stands there, else one that nobody else has on, else the one played last. More characters than
// places: the most used ones, then by name. In the wheel they go by name, clockwise from the top, so that using one more
// often doesn't move the others.
std::vector<WheelPage> WheelPages(const std::vector<WheelFigure>& figures);

// The page `by` further on, round and round.
int TurnPage(int page, int by, int pages);

}  // namespace skylanders::portal
