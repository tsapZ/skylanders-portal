#pragma once

// The quick swap wheel (SkylandersCoreOfLight #280): hold a button, point at a Skylander with the right stick, let go.
// Which Skylander sits where, and which one the stick points at. No ImGui and no files here, so it is unit-tested
// (tests/swap_wheel_test.cpp).

#include <array>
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

}  // namespace skylanders::portal
