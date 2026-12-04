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

#include "portal/portal_device.h"

namespace skylanders::portal {

inline constexpr uint32_t kNetworkFiguresMagic = 0x534B4E46;  // "SKNF"
inline constexpr uint32_t kNetworkFiguresVersion = 1;

// `sequence` is odd while the add-on writes the request part (request, present, figure). The game
// writes `written` and then counts `written_sequence` up.
struct NetworkFiguresBlock {
  uint32_t magic;
  uint32_t version;
  uint32_t sequence;
  uint32_t request;   // counted up per put / take-off
  uint32_t present;   // 1: `figure` goes on; 0: off
  uint8_t figure[kFigureSize];
  uint32_t written_sequence;
  uint8_t written[kFigureSize];
};
static_assert(sizeof(NetworkFiguresBlock) == 2072, "the add-on's layout");

struct NetworkFigureRequest {
  uint32_t request = 0;
  bool present = false;
  FigureData figure{};
};

// The request part as the add-on left it; nullopt while it writes (an odd or moving sequence) or
// when the block isn't one of ours (magic, version).
std::optional<NetworkFigureRequest> ReadNetworkFigureRequest(NetworkFiguresBlock& block);

// The game's write into the guest's figure, for the add-on: `written`, then the count up.
void WriteNetworkFigureBack(NetworkFiguresBlock& block, const FigureData& data);

// The same physical figure: blocks 0 and 1 (the tag's serial and the figure's type and variant,
// which the games never write) are equal.
bool SameFigure(const FigureData& a, const FigureData& b);

}  // namespace skylanders::portal
