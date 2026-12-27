// What a co-op guest marked at home, for their portal menu and their swap wheel in the host's game: favourites, the versions
// they picked, and the pins, the last played ones and the wheel's places of this game. The plain part, without Windows or the
// game. The guest's add-on reads them from their own lists (menu_favourites.h, the portal menu's recent and pinned files), the
// host's add-on writes them into the figures block (network_figures.h, NetworkFiguresMarksBlock), and what the guest changes in
// the game goes back the same way, one change at a time, into their own files. Nothing of it is kept on the host.
//
// A figure is only ever its place in the guest's figure list, never a file name; the texts are character and version names.

#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "portal/network_figures.h"
#include "portal/swap_wheel.h"

namespace skylanders::portal {

inline constexpr size_t kGuestMarkText = 128;  // a line with its end; the longest the catalog makes has 109 letters
inline constexpr size_t kGuestMarkLines = 512;
inline constexpr size_t kGuestPins = 64;
inline constexpr size_t kGuestRecent = 12;  // as the portal menu keeps of a player's own (kMaxRecent there)
inline constexpr size_t kGuestChanges = 32;

// A figure, or a Swapper's top and bottom half, by their places in the guest's list; -1: none.
struct GuestMarkEntry {
  int16_t figures[2] = {-1, -1};
  bool operator==(const GuestMarkEntry&) const = default;
  bool empty() const { return figures[0] < 0; }
};
static_assert(sizeof(GuestMarkEntry) == 4, "the add-on's layout");

struct GuestMarks {
  std::vector<std::string> favourites;  // as portal::LoadFavourites has them
  std::vector<std::string> versions;    // "<character>\t<version>", portal::PickedVersion
  std::array<GuestMarkEntry, kWheelSlots> wheel{};
  std::vector<GuestMarkEntry> pinned;
  std::vector<GuestMarkEntry> recent;  // newest first
  bool operator==(const GuestMarks&) const = default;
};

enum class GuestMarkKind : uint32_t {
  kFavourite = 1,
  kNoFavourite = 2,
  kVersion = 3,
  kPlayed = 4,
  kPinned = 5,
  kNotPinned = 6,
  kForget = 7,  // out of the pins and the last played ones
};

struct GuestMarkChange {
  GuestMarkKind kind = GuestMarkKind::kFavourite;
  GuestMarkEntry figures;  // kPlayed and on
  std::string text;        // kFavourite, kNoFavourite: the character; kVersion: a line of GuestMarks::versions
};

// Whether a text may be one of the names: not empty, short enough, whole UTF-8, no control character (a version's line has
// exactly one tab, between two names) and nothing a path has (/ \ :).
bool IsGuestMarkText(std::string_view text, bool version);

// The change done to the lists as the portal menu does it to a player's own; false when they were so already, when it isn't
// a whole one, or when a list is full.
bool ChangeGuestMarks(GuestMarks& marks, const GuestMarkChange& change);

// 1 (Spyro's Adventure) to 6 (Imaginators) for a game's name in the catalog, 0 for any other.
uint32_t GuestMarksGame(std::string_view game);

// --- the block's part, the same in SkylandersCoop src/input/network_figures_block.h ---

struct NetworkMarkChange {
  uint32_t kind;  // GuestMarkKind
  GuestMarkEntry figures;
  char text[kGuestMarkText];
};
static_assert(sizeof(NetworkMarkChange) == 136, "the add-on's layout");

// Behind the figures' data; the block's size says whether it is there, as for the parts before it (an older add-on's has none).
struct NetworkFiguresMarksBlock {
  NetworkFiguresDataBlock data;
  // The add-on's: odd while it writes. `marks_game`: the game the pins and the rest were read for; 0: there are none.
  uint32_t marks_sequence;
  uint32_t marks_game;
  uint32_t favourite_count;
  uint32_t version_count;
  uint32_t pinned_count;
  uint32_t recent_count;
  GuestMarkEntry wheel[kWheelSlots];
  GuestMarkEntry pinned[kGuestPins];
  GuestMarkEntry recent[kGuestRecent];
  char favourites[kGuestMarkLines][kGuestMarkText];
  char versions[kGuestMarkLines][kGuestMarkText];
  // The game's: which game it is, then `asked` up by one: the add-on gets the guest's lists for it. An older game never asks,
  // so none are sent. A change goes into changes[change_sequence % kGuestChanges], then the count up.
  uint32_t asked;
  uint32_t game;
  uint32_t change_sequence;
  uint32_t reserved;
  NetworkMarkChange changes[kGuestChanges];
};
static_assert(sizeof(NetworkFiguresMarksBlock) == 1253040, "the add-on's layout");

// The game's question for the guest's lists.
void AskForGuestMarks(NetworkFiguresMarksBlock& block, uint32_t game);

// How often the add-on wrote the lists; odd while it does.
uint32_t GuestMarksSequence(NetworkFiguresMarksBlock& block);

// The guest's lists as the add-on left them; nullopt while it writes, without any, or when they are another game's. `figures`:
// how many the guest's list has. What isn't a name or a place in that list is left out.
std::optional<GuestMarks> ReadGuestMarks(NetworkFiguresMarksBlock& block, uint32_t game, size_t figures);

// A change for the guest's own files. One writer at a time.
void WriteGuestMarkChange(NetworkFiguresMarksBlock& block, const GuestMarkChange& change);

}  // namespace skylanders::portal
