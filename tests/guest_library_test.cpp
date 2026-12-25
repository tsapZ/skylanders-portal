// guest_library: a co-op guest's list as the portal menu's library takes it.

#include <memory>
#include <string>
#include <vector>

#include "portal/guest_library.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

NetworkGuestFigure Listed(int32_t index, uint16_t id, uint16_t variant, std::string name) {
  return {index, id, variant, std::move(name)};
}

}  // namespace

int main() {
  // No list, no figures.
  CHECK(GuestLibraryOf({}).empty());

  // Doubles: two files of one Spyro are two figures, told apart by their place; a Series 2 one is another version.
  const SkylanderInfo* spyro = FindSkylander(16, 0);
  REQUIRE_OR_RETURN(spyro != nullptr);
  auto figures = GuestLibraryOf({Listed(0, 16, 0, "Spyro"), Listed(1, 28, 0, "Eruptor"), Listed(2, 16, 0, "Spyro (2)"),
                                 Listed(3, 16, 0x1801, "Series 2 Spyro"), Listed(4, 16, 0, "Spyro")});
  REQUIRE_OR_RETURN(figures.size() == 5);
  CHECK(figures[0].sky == spyro && figures[0].copy == 0 && figures[0].figure.index == 0);
  CHECK(figures[1].sky == FindSkylander(28, 0) && figures[1].copy == 0);
  CHECK(figures[2].sky == spyro && figures[2].copy == 1 && figures[2].figure.index == 2 && figures[2].figure.name == "Spyro (2)");
  CHECK(figures[3].sky == FindSkylander(16, 0x1801));
  CHECK(figures[4].copy == 2 && figures[4].figure.index == 4);  // the same name too: still its own

  // An unknown type is left out, and the others keep their places in the list. Type 0 is a figure (Whirlwind).
  REQUIRE_OR_RETURN(FindSkylander(0xFFF0, 0) == nullptr);
  figures = GuestLibraryOf({Listed(0, 0xFFF0, 0, "?"), Listed(1, 0, 0, "Whirlwind"), Listed(2, 0xFFF0, 0, "?")});
  REQUIRE_OR_RETURN(figures.size() == 1);
  CHECK(figures[0].figure.index == 1 && figures[0].sky == FindSkylander(0, 0) && figures[0].sky != nullptr);

  // A file named like a chase figure is that one, as in the player's own folder, and doubles count for it alone.
  REQUIRE_OR_RETURN(!ChaseTwins().empty());
  const SkylanderInfo& twin = ChaseTwins()[0];
  figures = GuestLibraryOf({Listed(0, twin.id, twin.variant, "Mine"), Listed(1, twin.id, twin.variant, std::string(twin.name)),
                            Listed(2, twin.id, twin.variant, std::string(twin.name) + " (2)")});
  REQUIRE_OR_RETURN(figures.size() == 3);
  CHECK(figures[0].sky == FindSkylander(twin.id, twin.variant) && figures[0].copy == 0);
  CHECK(figures[1].sky == &twin && figures[1].copy == 0);
  CHECK(figures[2].sky == &twin && figures[2].copy == 1);
  // A name with a dot or cut in the middle of a letter does no harm.
  figures = GuestLibraryOf({Listed(0, 16, 0, "v1.2 Spyro"), Listed(1, 16, 0, "Spyro \xC3"), Listed(2, 16, 0, "")});
  REQUIRE_OR_RETURN(figures.size() == 3);
  CHECK(figures[0].sky == spyro && figures[1].sky == spyro && figures[2].sky == spyro);

  // The lists the block holds: exactly the first part, and past it. Every figure keeps its place.
  auto whole = std::make_unique<NetworkFiguresLongBlock>();
  whole->block.magic = kNetworkFiguresMagic;
  whole->block.version = kNetworkFiguresVersion;
  for (size_t i = 0; i < kGuestListMax; ++i) whole->block.list[i] = {uint16_t(i % 2 ? 16 : 28), 0, "A"};
  for (size_t i = 0; i < kGuestListMore; ++i) whole->more[i] = {16, 0, "B"};
  whole->block.list_count = 0;
  auto list = ReadNetworkGuestList(whole->block, whole.get());
  REQUIRE_OR_RETURN(list.has_value());
  CHECK(GuestLibraryOf(*list).empty());
  whole->block.list_count = kGuestListMax;
  list = ReadNetworkGuestList(whole->block, whole.get());
  REQUIRE_OR_RETURN(list.has_value());
  figures = GuestLibraryOf(*list);
  REQUIRE_OR_RETURN(figures.size() == kGuestListMax);
  CHECK(figures.back().figure.index == 255 && figures.back().copy == 127);
  whole->more_count = 3;
  list = ReadNetworkGuestList(whole->block, whole.get());
  REQUIRE_OR_RETURN(list.has_value());
  figures = GuestLibraryOf(*list);
  REQUIRE_OR_RETURN(figures.size() == kGuestListMax + 3);
  CHECK(figures.back().figure.index == 258 && figures.back().sky == spyro && figures.back().copy == 130);
  // An older add-on's block without the longer part: the first 256.
  list = ReadNetworkGuestList(whole->block);
  REQUIRE_OR_RETURN(list.has_value());
  CHECK(GuestLibraryOf(*list).size() == kGuestListMax);

  // What they hold, entry by entry: of two files of one kind only the second's has come, and it isn't the first's.
  auto held = std::make_unique<NetworkFiguresDataBlock>();
  const std::vector<NetworkGuestFigure> same{Listed(0, 16, 0, "Spyro"), Listed(1, 16, 0, "Spyro")};
  figures = GuestLibraryOf(same);
  REQUIRE_OR_RETURN(figures.size() == 2);
  held->data[1][0x10] = 16;
  held->data[1][0x100] = 0x5A;
  held->has[1] = 1;
  CHECK(!ReadNetworkGuestData(*held, figures[0].figure));
  const auto second = ReadNetworkGuestData(*held, figures[1].figure);
  REQUIRE_OR_RETURN(second.has_value());
  CHECK((*second)[0x100] == 0x5A);
  // A pick of the second stays the second's, with one name for both.
  CHECK(FindGuestFigure(same, 16, 0, &same[1].name, figures[1].figure.index) == 1);

  // The order they were played in; without data or a date before all others.
  FigureStats older{}, newer{};
  older.last_played = FigureDate{2025, 12, 31, 23, 59};
  newer.last_played = FigureDate{2026, 1, 1, 0, 0};
  CHECK(PlayedOrder(std::nullopt) == 0);
  CHECK(PlayedOrder(FigureStats{}) == 0);
  CHECK(PlayedOrder(older) > 0);
  CHECK(PlayedOrder(newer) > PlayedOrder(older));

  return Finish("guest_library");
}
