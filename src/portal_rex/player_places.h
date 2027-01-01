// Where the players' Skylanders are in the picture, for the swap wheel over them (Core of Light #280): the game's hooks
// tell its camera and its players' positions here, on the game's thread, and the menu asks on the UI thread.
// A game that works its points out itself (Spyro's Adventure) uses SetPlayerScreenPoint alone.
#pragma once

#include <cstdint>
#include <string_view>

namespace skylanders {

// True while the wheel has a button or the small preview is on: the hooks leave their work out otherwise. Any thread;
// cheap enough for every frame.
bool PlayerPlacesWanted();

// The scene camera's view and projection of this frame, sixteen floats each, row vectors.
void NoteGameCamera(const float* view, const float* projection);

// The point over the head of a player's Skylander, in the world; `player` is the game's number of them, 0 for player 1.
// The camera of the last frame puts it into the picture.
void NotePlayerPlace(uint32_t player, float x, float y, float z);

// The player is in the game but its Skylander has no place of its own (it sits in a vehicle).
void NotePlayerAboard(uint32_t player);

// The same as NotePlayerPlace for a game that names its objects after the figure ("467_Void" is Enigma,
// portal/object_toy.h) and not after the player: the point is for the player who has that figure on. Two players with the
// same Skylander share the last one told. A name that doesn't start with a digit ("RockDragonLegendary" is Legendary Bash)
// is only told for an object that is surely a Skylander: it is for the player whose figure has no place of its own.
void NoteFigurePlace(std::string_view name, float x, float y, float z);

// Whether an object of that name is the Skylander of the figure `user` has on (NoteFigurePlace's names): no, perhaps (a name
// that tells no toy) or yes. For the free camera, which follows player 1's.
enum class FigureMatch { kNo, kPerhaps, kYes };
FigureMatch MatchFigure(std::string_view name, uint32_t user);

// Has the menu ask here (SetPlayerScreenPoint). Once, after RegisterPortalMenu.
void UsePlayerPlaces();

}  // namespace skylanders
