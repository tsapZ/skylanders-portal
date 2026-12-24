#pragma once
// The game's small 2D pictures with smooth edges instead of stairs (Core of Light #282): each is made four times as large
// from the player's own disc's picture when the GPU first loads it, through the SDK's texture patches as the button prompts
// are (button_prompts.h). Direct3D 12 only; nothing is written to disk. Off with sharper_pictures = false.

#include <string_view>

namespace skylanders {

// Called by UseTexturePack (settings_schema.h), before the GPU loads any texture and before UseButtonPrompts, whose icon
// wins where both know a picture.
void UseSharperPictures(std::string_view game);

}  // namespace skylanders
