#pragma once
// The ring under player 3's and player 4's Skylander in Spyro's Adventure, made from player 1's. The game has two:
// textures icon_p1_01 / icon_p2_01, the same shape (their alpha is equal outside the letters) in red and green, a
// light arc open at the bottom, a glow in the middle and "P1" / "P2" in the gap. This makes a third and fourth from
// player 1's pixels at run time (read from guest memory); nothing of the game's picture is kept in the code.

#include <cstdint>
#include <optional>
#include <vector>

namespace skylanders::portal {

struct RingImage {
  int width = 0;
  int height = 0;
  std::vector<uint8_t> rgba;  // width * height * 4, rows top first, straight (not premultiplied) alpha
};

struct RingColour {
  float r, g, b;  // 0..1
};

// Player n's colour: 3 blue, 4 yellow (after the game's red and green, the usual order); white for others.
RingColour PlayerRingColour(int player);

// Player `player`'s ring (3 or 4) from player 1's picture: the letters taken out and the glow behind them rebuilt
// from the glow beside them, every pixel recoloured (white stays white, the glow takes the player's colour), and
// "P<n>" drawn where the letters were, as large, white, with a glow of the colour. nullopt for another player or a
// picture that doesn't look like player 1's ring (no arc, no letters).
std::optional<RingImage> MakePlayerRing(const RingImage& p1, int player);

}  // namespace skylanders::portal
