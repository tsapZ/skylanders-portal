#pragma once

// The Polish letters a game's own font lacks, put together from the font's own parts: the accent of its o with acute over
// n, c, s and z, the dot of its i over z, its c's cedilla turned round under a and e, a stroke through l. The six games' discs
// have no Polish, and none of their fonts has these letters (2026-12-28, all twelve fonts the menus use read from the
// discs); the Windows font's in their place stood out in every word, bolder and straighter than the game's.

#include <memory>

#include "portal_rex/game_font.h"

namespace skylanders {

// `font` with these letters added (their cells on a page of their own) and the non-breaking space as wide as the space.
// A letter the font has stays as it is; one whose parts it lacks isn't added. The same pointer when there is nothing to add.
std::shared_ptr<const GameFont> WithOwnLetters(std::shared_ptr<const GameFont> font);

}  // namespace skylanders
