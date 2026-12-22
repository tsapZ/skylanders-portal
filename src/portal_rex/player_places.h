// Where the players' Skylanders are in the picture, for the swap wheel over them (Core of Light #280): the game's hooks
// tell its camera and its players' positions here, on the game's thread, and the menu asks on the UI thread.
// A game that works its points out itself (Spyro's Adventure) uses SetPlayerScreenPoint alone.
#pragma once

#include <cstdint>

namespace skylanders {

// True while the wheel has a button or the small preview is on: the hooks leave their work out otherwise. Any thread;
// cheap enough for every frame.
bool PlayerPlacesWanted();

// The scene camera's view and projection of this frame, sixteen floats each, row vectors.
void NoteGameCamera(const float* view, const float* projection);

// The point over the head of `user`'s Skylander, in the world. The camera of the last frame puts it into the picture.
void NotePlayerPlace(uint32_t user, float x, float y, float z);

// Has the menu ask here (SetPlayerScreenPoint). Once, after RegisterPortalMenu.
void UsePlayerPlaces();

}  // namespace skylanders
