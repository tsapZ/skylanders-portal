// guest_marks: a co-op guest's favourites, versions, pins and last played ones, as the block has them and as they change.

#include <algorithm>
#include <cstring>
#include <memory>
#include <string>

#include "portal/figure_catalog.h"
#include "portal/guest_marks.h"
#include "portal/menu_favourites.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

GuestMarkChange Named(GuestMarkKind kind, std::string text) { return {kind, {}, std::move(text)}; }
GuestMarkChange Placed(GuestMarkKind kind, int16_t a, int16_t b = -1) { return {kind, {{a, b}}, {}}; }

template <size_t N>
void Set(char (&field)[N], const char* text) {
  std::memset(field, 0, N);
  std::memcpy(field, text, std::min(std::strlen(text), N));
}

}  // namespace

int main() {
  // The texts: names only.
  CHECK(IsGuestMarkText("Spyro", false));
  CHECK(IsGuestMarkText("Pop Fizz @ Giants\tPunch Pop Fizz [toy]", true));
  CHECK(!IsGuestMarkText("", false));
  CHECK(!IsGuestMarkText("Spyro\tDark Spyro", false));  // a version's line is no name
  CHECK(!IsGuestMarkText("Spyro", true));
  CHECK(!IsGuestMarkText("\tSpyro", true) && !IsGuestMarkText("Spyro\t", true) && !IsGuestMarkText("a\tb\tc", true));
  CHECK(!IsGuestMarkText("Swap Force/Spyro", false) && !IsGuestMarkText("..\\Spyro", false) && !IsGuestMarkText("C:Spyro", false));
  CHECK(!IsGuestMarkText("Spyro\nChop Chop", false) && !IsGuestMarkText(std::string_view("Spy\0ro", 6), false));
  CHECK(!IsGuestMarkText("Spyro\xC3", false) && !IsGuestMarkText("\x80Spyro", false) && !IsGuestMarkText("\xFFSpyro", false));
  CHECK(IsGuestMarkText("Sp\xC3\xBCro", false));
  CHECK(IsGuestMarkText(std::string(kGuestMarkText - 1, 'a'), false) && !IsGuestMarkText(std::string(kGuestMarkText, 'a'), false));
  // Every name the menu can mark or keep passes, with the longest a version's line gets.
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (const std::string name = FavouriteName(sky); !name.empty()) {
      CHECK(IsGuestMarkText(name, false));
      CHECK(IsGuestMarkText(name + " @ Spyro's Adventure\t" + std::string(sky.name) + " [toy]", true));
    }
  }

  // The changes, as the portal menu makes them to a player's own lists.
  GuestMarks marks;
  CHECK(ChangeGuestMarks(marks, Named(GuestMarkKind::kFavourite, "Spyro")));
  CHECK(!ChangeGuestMarks(marks, Named(GuestMarkKind::kFavourite, "Spyro")));
  CHECK(ChangeGuestMarks(marks, Named(GuestMarkKind::kFavourite, "Chop Chop")));
  CHECK(!ChangeGuestMarks(marks, Named(GuestMarkKind::kFavourite, "a/b")));
  CHECK(ChangeGuestMarks(marks, Named(GuestMarkKind::kNoFavourite, "Spyro")));
  CHECK(!ChangeGuestMarks(marks, Named(GuestMarkKind::kNoFavourite, "Spyro")));
  CHECK(marks.favourites == std::vector<std::string>{"Chop Chop"});
  CHECK(ChangeGuestMarks(marks, Named(GuestMarkKind::kVersion, "Spyro\tDark Spyro")));
  CHECK(!ChangeGuestMarks(marks, Named(GuestMarkKind::kVersion, "Spyro\tDark Spyro")));
  CHECK(ChangeGuestMarks(marks, Named(GuestMarkKind::kVersion, "Spyro\tLegendary Spyro")));
  CHECK(marks.versions.size() == 1 && PickedVersion(marks.versions, "Spyro") == "Legendary Spyro");
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, 3)));
  CHECK(!ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, 3)));
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, 5, 6)));
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, 7, 6)));  // the same bottom under another top: the old pair goes
  REQUIRE_OR_RETURN(marks.recent.size() == 2);
  CHECK((marks.recent[0] == GuestMarkEntry{{7, 6}}) && (marks.recent[1] == GuestMarkEntry{{3, -1}}));
  CHECK(!ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, -1)) && !ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, 4, 4)));
  CHECK(!ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, 4, -2)));
  for (int16_t i = 20; i < 40; ++i) CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kPlayed, i)));
  CHECK(marks.recent.size() == kGuestRecent && marks.recent.front().figures[0] == 39);
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kPinned, 39)));
  CHECK(!ChangeGuestMarks(marks, Placed(GuestMarkKind::kPinned, 39)));
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kNotPinned, 39)));
  CHECK(marks.pinned.empty() && marks.recent.size() == kGuestRecent);
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kPinned, 39)));
  CHECK(ChangeGuestMarks(marks, Placed(GuestMarkKind::kForget, 39)));
  CHECK(marks.pinned.empty() && marks.recent.size() == kGuestRecent - 1);
  CHECK(!ChangeGuestMarks(marks, Placed(GuestMarkKind::kForget, 39)));
  CHECK(!ChangeGuestMarks(marks, Named(GuestMarkKind(9), "Spyro")));
  // A list is never longer than the block's.
  GuestMarks full;
  for (size_t i = 0; i < kGuestMarkLines; ++i) CHECK(ChangeGuestMarks(full, Named(GuestMarkKind::kFavourite, "n" + std::to_string(i))));
  CHECK(!ChangeGuestMarks(full, Named(GuestMarkKind::kFavourite, "one more")));
  for (int16_t i = 0; i < int16_t(kGuestPins); ++i) CHECK(ChangeGuestMarks(full, Placed(GuestMarkKind::kPinned, i)));
  CHECK(!ChangeGuestMarks(full, Placed(GuestMarkKind::kPinned, 100)));

  CHECK(GuestMarksGame("Spyro's Adventure") == 1 && GuestMarksGame("Imaginators") == 6 && GuestMarksGame("") == 0);
  for (const SkylanderInfo& sky : AllSkylanders()) CHECK(GuestMarksGame(sky.game) != 0);

  // The block: nothing until the add-on wrote lists for this game.
  auto block = std::make_unique<NetworkFiguresMarksBlock>();
  std::memset(block.get(), 0, sizeof *block);
  CHECK(!ReadGuestMarks(*block, 4, 10));
  AskForGuestMarks(*block, 4);
  CHECK(block->game == 4 && block->asked == 1);
  block->marks_sequence = 1;
  block->marks_game = 4;
  Set(block->favourites[0], "Spyro");
  Set(block->favourites[1], "../Spyro");  // left out
  std::memset(block->favourites[2], 'x', kGuestMarkText);  // without an end: left out, and nothing behind it is read
  Set(block->favourites[3], "Eruptor");
  block->favourite_count = 4;
  Set(block->versions[0], "Spyro\tDark Spyro");
  Set(block->versions[1], "Spyro");
  block->version_count = 2;
  block->pinned[0] = {{9, -1}};
  block->pinned[1] = {{10, -1}};  // not in the list of ten
  block->pinned[2] = {{9, -1}};   // twice
  block->pinned[3] = {{1, 2}};
  block->pinned_count = 4;
  block->recent[0] = {{-5, 3}};
  block->recent[1] = {{2, 1}};
  block->recent_count = 2;
  for (GuestMarkEntry& place : block->wheel) place = {{-1, -1}};
  block->wheel[7] = {{9, -1}};
  block->wheel[1] = {{4000, -1}};
  CHECK(!ReadGuestMarks(*block, 4, 10));  // the add-on is still writing
  block->marks_sequence = 2;
  CHECK(GuestMarksSequence(*block) == 2);
  CHECK(!ReadGuestMarks(*block, 5, 10));  // another game's
  CHECK(!ReadGuestMarks(*block, 0, 10));
  auto read = ReadGuestMarks(*block, 4, 10);
  REQUIRE_OR_RETURN(read.has_value());
  CHECK((read->favourites == std::vector<std::string>{"Spyro", "Eruptor"}));
  CHECK(read->versions == std::vector<std::string>{"Spyro\tDark Spyro"});
  CHECK((read->pinned == std::vector<GuestMarkEntry>{{{9, -1}}, {{1, 2}}}));
  CHECK((read->recent == std::vector<GuestMarkEntry>{{{2, 1}}}));
  CHECK((read->wheel[7] == GuestMarkEntry{{9, -1}}) && read->wheel[1].empty());
  // Counts past the fields are cut to them.
  block->favourite_count = block->version_count = block->pinned_count = block->recent_count = 0xFFFFFFFF;
  read = ReadGuestMarks(*block, 4, 10);
  REQUIRE_OR_RETURN(read.has_value());
  CHECK(read->favourites.size() == 2 && read->recent.size() <= kGuestRecent && read->pinned.size() <= kGuestPins);

  // The changes for the add-on, round and round.
  for (int i = 0; i < 33; ++i) WriteGuestMarkChange(*block, Placed(GuestMarkKind::kPlayed, int16_t(i)));
  CHECK(block->change_sequence == 33 && block->changes[0].figures.figures[0] == 32 && block->changes[1].figures.figures[0] == 1);
  WriteGuestMarkChange(*block, Named(GuestMarkKind::kFavourite, std::string(500, 'a')));
  CHECK(block->changes[1].kind == 1 && std::strlen(block->changes[1].text) == kGuestMarkText - 1);

  return Finish("guest_marks");
}
