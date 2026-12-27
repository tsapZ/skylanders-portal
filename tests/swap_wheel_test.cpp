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

// A figure that is its own character, named like its key.
WheelFigure Fig(const std::string& name, int group, uint64_t used = 0) {
  WheelFigure figure;
  figure.key = figure.character = figure.name = name;
  figure.group = group;
  figure.used = used;
  return figure;
}

void TestPages() {
  CHECK(WheelPages({}).empty());

  // A page per group in their order, none for a group without anybody, by name from the top.
  auto pages = WheelPages({Fig("Zap", 2), Fig("Anvil Rain", kWheelExtras), Fig("gill", 2), Fig("Spyro", 0)});
  CHECK(pages.size() == 3);
  CHECK(pages[0].group == 0 && pages[0].slots[0] == "Spyro" && pages[0].slots[1].empty());
  CHECK(pages[1].group == 2 && pages[1].slots[0] == "gill" && pages[1].slots[1] == "Zap");
  CHECK(pages[2].group == kWheelExtras && pages[2].slots[0] == "Anvil Rain");

  // More of an element than places: the most used stay, then by name; they still sit by name, on one page.
  std::vector<WheelFigure> many;
  for (const char* name : {"a", "b", "c", "d", "e", "f", "g", "h", "i", "j"}) many.push_back(Fig(name, 1));
  many[9].used = 50;
  many[8].used = 10;
  pages = WheelPages(many);
  CHECK(pages.size() == 1);
  CHECK(pages[0].slots[0] == "a" && pages[0].slots[5] == "f" && pages[0].slots[6] == "i" && pages[0].slots[7] == "j");
  // Used more: nobody moves while the same ones are in.
  many[9].used = 5;
  CHECK(WheelPages(many)[0].slots == pages[0].slots);

  // Items go on for more pages, up to three.
  std::vector<WheelFigure> items;
  for (int i = 10; i < 40; ++i) items.push_back(Fig("item " + std::to_string(i), kWheelExtras));
  pages = WheelPages(items);
  CHECK(pages.size() == size_t(kWheelExtraPages));
  CHECK(pages[0].slots[0] == "item 10" && pages[1].slots[0] == "item 18" && pages[2].slots[7] == "item 33");
  items.resize(9);
  pages = WheelPages(items);
  CHECK(pages.size() == 2 && pages[1].slots[0] == "item 18" && pages[1].slots[1].empty());

  // One place per character: the one played last, before it one nobody else has on, before that the player's pick.
  WheelFigure plain = Fig("Spyro", 0, 90), dark = Fig("Dark Spyro", 0), legendary = Fig("Legendary Spyro", 0);
  dark.character = legendary.character = "Spyro";
  plain.changed = 1;
  dark.changed = 3;
  legendary.changed = 2;
  pages = WheelPages({plain, dark, legendary});
  CHECK(pages.size() == 1 && pages[0].slots[0] == "Dark Spyro" && pages[0].slots[1].empty());
  dark.free = false;
  CHECK(WheelPages({plain, dark, legendary})[0].slots[0] == "Legendary Spyro");
  plain.picked = true;
  CHECK(WheelPages({dark, plain, legendary})[0].slots[0] == "Spyro");
  // The character counts as used, also when another version of it was.
  std::vector<WheelFigure> crowd{plain, dark, legendary};
  crowd[0].picked = false;
  for (const char* name : {"a", "b", "c", "d", "e", "f", "g", "h"}) crowd.push_back(Fig(name, 0, 1));
  pages = WheelPages(crowd);
  CHECK(pages.size() == 1 && pages[0].slots[7] == "Legendary Spyro" && pages[0].slots[6] == "g");
  // The same in any order.
  CHECK(WheelPages({Fig("b", 0), Fig("a", 0)})[0].slots == WheelPages({Fig("a", 0), Fig("b", 0)})[0].slots);
  // Without a key there is nothing to put on.
  CHECK(WheelPages({Fig("", 0)}).empty());

  CHECK(TurnPage(0, 1, 3) == 1 && TurnPage(2, 1, 3) == 0 && TurnPage(0, -1, 3) == 2);
  CHECK(TurnPage(0, 1, 1) == 0 && TurnPage(0, -1, 0) == 0);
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
  TestPages();
  return Finish("swap_wheel");
}
