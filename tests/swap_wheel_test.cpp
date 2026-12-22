// swap_wheel: who sits where in the quick swap wheel, and what the stick points at (SkylandersCoreOfLight #280).

#include <cmath>
#include <string>
#include <vector>

#include "portal/swap_wheel.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {
std::optional<int> At(float degrees, std::optional<int> current, float reach = 1.0f) {
  const float a = degrees * 3.14159265f / 180.0f;
  return PointAt(std::sin(a) * reach, std::cos(a) * reach, current);
}
}  // namespace

int main() {
  // An empty wheel fills clockwise from the top: pins, then the newest.
  WheelSlots w = FillWheel({}, {"spyro"}, {"hex", "bash"});
  CHECK(w[0] == "spyro" && w[1] == "hex" && w[2] == "bash" && w[3].empty());

  // Played again in another order: everyone stays where they were, a new one takes the first free place.
  w = FillWheel(w, {"spyro"}, {"zap", "bash", "hex"});
  CHECK(w[0] == "spyro" && w[1] == "hex" && w[2] == "bash" && w[3] == "zap");

  // Full: the one played longest ago makes room, in their place; a pin never does.
  w = FillWheel({}, {"spyro"}, {"a", "b", "c", "d", "e", "f", "g", "h"});
  CHECK(w[7] == "g");
  w = FillWheel(w, {"spyro"}, {"new", "a", "b", "c", "d", "e", "f", "g"});
  CHECK(w[0] == "spyro" && w[1] == "a" && w[7] == "new");

  // Pinned while in the wheel: same place. A recent one that is pinned as well is there once.
  w = FillWheel(w, {"spyro", "c"}, {"c", "a"});
  CHECK(w[0] == "spyro" && w[3] == "c" && w[1] == "a");
  int count = 0;
  for (const auto& s : w) count += s == "c";
  CHECK(count == 1);

  // More pins than places: the first eight.
  w = FillWheel({}, {"1", "2", "3", "4", "5", "6", "7", "8", "9"}, {"x"});
  CHECK(w[0] == "1" && w[7] == "8");
  // A place that names somebody twice (a file edited by hand) keeps the first.
  w = FillWheel({"a", "a"}, {}, {"a", "b"});
  CHECK(w[0] == "a" && w[1] == "b");

  // The stick: top, right, bottom, left; at rest nothing, or what was chosen.
  CHECK(!PointAt(0, 0, std::nullopt));
  CHECK(PointAt(0, 1, std::nullopt) == 0);
  CHECK(PointAt(1, 0, std::nullopt) == 2);
  CHECK(PointAt(0, -1, std::nullopt) == 4);
  CHECK(PointAt(-1, 0, std::nullopt) == 6);
  CHECK(PointAt(0.1f, 0.2f, 3) == 3);
  CHECK(!At(90, std::nullopt, 0.4f));
  // The border between 0 and 1 is at 22.5 degrees; the current place holds 6 degrees more, from both sides.
  CHECK(At(20, std::nullopt) == 0);
  CHECK(At(25, std::nullopt) == 1);
  CHECK(At(27, 0) == 0);
  CHECK(At(30, 0) == 1);
  CHECK(At(18, 1) == 1);
  CHECK(At(15, 1) == 0);
  // Across the top: 350 degrees is place 0, and place 7 holds until 343.5.
  CHECK(At(350, std::nullopt) == 0);
  CHECK(At(342, 7) == 7);
  CHECK(At(345, 7) == 0);
  return Finish("swap_wheel");
}
