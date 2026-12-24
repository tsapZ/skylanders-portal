#pragma once

// The question mark in the Soul Gems while they bring random Skylanders (run_rules.h GemsAreRandom), for the games whose
// gems show a flat portrait: Giants and Swap Force (Spyro's Adventure finds its gems by their materials instead). A game
// says once what the question mark looks like and tells of every gem portrait whose GPU texture it has just made; the
// texture then shows the question mark while the switch is on and the portrait again when it goes off.
//
// How: only the texture's fetch constant in the game's memory changes (portal/gem_picture.h WithPicture). The game hands
// its six words to the GPU with every draw and never reads them itself, and it frees the portrait's pixels by a pointer
// of its own, so nothing of the game is touched and every renderer shows it.

#include <cstdint>
#include <string>
#include <vector>

namespace skylanders {

// The question mark, `width` x `height` (the width a multiple of 64), RGBA, the top row first; stored upside down as both
// games keep their portraits. Any thread, once, as soon as the game has it; the marks go on from then.
void SetGemQuestionMark(int width, int height, std::vector<uint8_t> rgba);

// A Soul Gem's portrait (`gem`: a name for the log) has its GPU texture: the address of its fetch constant and the
// portrait's size. On the thread that made it. Anything else than a 2D texture of that size is left alone.
void GemTextureMade(uint8_t* base, uint32_t fetch_constant, uint32_t width, uint32_t height, const std::string& gem);

// Once a frame on the game's thread: marks or restores the known portraits when the switch changed, otherwise a look per
// second (the picture may have come). A texture the game has made anew at the same place is left alone.
void GemMarkFrame(uint8_t* base);

}  // namespace skylanders
