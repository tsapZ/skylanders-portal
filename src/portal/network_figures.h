// A co-op guest's own figure on the host's game (the co-op add-on's guest figures, SkylandersCoop
// docs/guest-figures.md): the plain part, without Windows or the game.
//
// The add-on on the host gets the guest's figure (the 1024 bytes of their figure file) over the
// connection and writes it into a shared memory block; the game puts it on its software portal
// (portal_rex/network_figures.cpp). What the game writes into that figure goes back through the same
// block, and the add-on sends it to the guest, whose own file keeps the progress. Nothing of it is
// saved on the host.
//
// The layout is NetworkFiguresBlock below, the same in SkylandersCoop
// src/input/network_figures_block.h.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "portal/portal_device.h"

namespace skylanders::portal {

inline constexpr uint32_t kNetworkFiguresMagic = 0x534B4E46;  // "SKNF"
// 2 (2026-12-13): the guest's figure list and the game's pick after the version 1 part.
inline constexpr uint32_t kNetworkFiguresVersion = 2;
inline constexpr size_t kGuestListMax = 256;
inline constexpr size_t kGuestNameSize = 60;

// One of the guest's own figures (no figure data): its type and variant, and the guest's file name.
struct NetworkFigureEntry {
  uint16_t id;
  uint16_t variant;
  char name[kGuestNameSize];  // UTF-8, NUL-terminated by the add-on (read with a bound anyway)
};
static_assert(sizeof(NetworkFigureEntry) == 64, "the add-on's layout");

// `sequence` is odd while the add-on writes the request part (request, present, figure);
// `written_sequence` is odd while the game writes `written` (two counts per write).
struct NetworkFiguresBlock {
  uint32_t magic;
  uint32_t version;
  uint32_t sequence;
  uint32_t request;   // counted up per put / take-off
  uint32_t present;   // 1: `figure` goes on; 0: off
  uint8_t figure[kFigureSize];
  uint32_t written_sequence;
  uint8_t written[kFigureSize];
  // Version 2. The guest's own figures for the guest's portal menu (`list_sequence` odd while the add-on
  // writes them), and the pick from them there: the game writes `pick_index` (-1: off), then counts
  // `pick_sequence` up; the add-on asks the guest for that figure.
  uint32_t list_sequence;
  uint32_t list_count;
  NetworkFigureEntry list[kGuestListMax];
  uint32_t pick_sequence;
  int32_t pick_index;
};
static_assert(sizeof(NetworkFiguresBlock) == 18472, "the add-on's layout");

// The rest of a list longer than kGuestListMax, right behind the block (2026-12-22, Core of Light #283: a guest with
// 427 figure files). The version stays 2: an older add-on's block is smaller and has no such part, an older game maps
// only the block. `list_sequence` counts for it too; the indices go on (256, 257, ...).
inline constexpr size_t kGuestListMore = 768;
struct NetworkFiguresLongBlock {
  NetworkFiguresBlock block;
  uint32_t more_count;
  uint32_t reserved;
  NetworkFigureEntry more[kGuestListMore];
};
static_assert(sizeof(NetworkFiguresLongBlock) == 67632, "the add-on's layout");

// What the listed figures hold, behind that (2026-12-22): without it the menu showed the host's own file of the same
// Skylander, its level and gold, for the guest's. The block's size says whether the part is there (an older add-on's
// has none). `has[i]`: list entry i's dump is in `data[i]`; they come after the list, one by one, and again after a
// write into the guest's file. `data_sequence` is odd while the add-on writes one.
struct NetworkFiguresDataBlock {
  NetworkFiguresLongBlock list;
  uint32_t data_sequence;
  uint32_t reserved;
  uint8_t has[kGuestListMax + kGuestListMore];
  uint8_t data[kGuestListMax + kGuestListMore][kFigureSize];
};
static_assert(sizeof(NetworkFiguresDataBlock) == 1117240, "the add-on's layout");

struct NetworkFigureRequest {
  uint32_t request = 0;
  bool present = false;
  FigureData figure{};
};

// The request part as the add-on left it; nullopt while it writes (an odd or moving sequence) or
// when the block isn't one of ours (magic, version).
std::optional<NetworkFigureRequest> ReadNetworkFigureRequest(NetworkFiguresBlock& block);

// One of the guest's figures as the menu shows it: its place in the list (what a pick names).
struct NetworkGuestFigure {
  int32_t index = 0;
  uint16_t id = 0;
  uint16_t variant = 0;
  std::string name;
};

// The guest's list as the add-on left it; nullopt while it writes it or when the block isn't one of ours. `whole`: the
// same block when its longer part is there, else nullptr (then at most kGuestListMax).
std::optional<std::vector<NetworkGuestFigure>> ReadNetworkGuestList(NetworkFiguresBlock& block,
                                                                    NetworkFiguresLongBlock* whole = nullptr);

// What the guest's `figure` from that list holds; nullopt when it hasn't come yet, while the add-on writes, or when
// the data there is another figure's (a new list came meanwhile).
std::optional<FigureData> ReadNetworkGuestData(NetworkFiguresDataBlock& block, const NetworkGuestFigure& figure);

// The guest's pick in the portal menu, for the add-on: the index, then the count up.
void WriteNetworkGuestPick(NetworkFiguresBlock& block, int32_t index);

// The game's write into the guest's figure, for the add-on: the count to odd, `written`, the count to
// even. The add-on takes it only at an even count that stayed the same over its copy. One writer at a time.
void WriteNetworkFigureBack(NetworkFiguresBlock& block, const FigureData& data);

// The place in `list` of the guest's figure with this type and variant (and this file name, unless
// nullptr): `hint` when that entry fits, else the first that does; -1 when none does. A pick from an
// older list finds its figure again this way, and a figure the add-on put on finds its card.
int32_t FindGuestFigure(const std::vector<NetworkGuestFigure>& list, uint16_t id, uint16_t variant,
                        const std::string* name, int32_t hint);

// The same physical figure: blocks 0 and 1 (the tag's serial and the figure's type and variant,
// which the games never write) are equal.
bool SameFigure(const FigureData& a, const FigureData& b);

}  // namespace skylanders::portal
