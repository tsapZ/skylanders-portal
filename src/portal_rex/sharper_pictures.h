#pragma once
// The game's small 2D pictures with smooth edges instead of stairs (Core of Light #282): each is made twice as large
// from the player's own disc's picture when the GPU first loads it, through the SDK's texture patches as the button prompts
// are (button_prompts.h). Direct3D 12 and the native Vulkan renderer; nothing is written to disk. Off with
// sharper_pictures = false.

#include <cstddef>
#include <cstdint>
#include <string_view>
#include <vector>

namespace skylanders {

// Called by UseTexturePack (settings_schema.h), before the GPU loads any texture and before UseButtonPrompts, whose icon
// wins where both know a picture.
void UseSharperPictures(std::string_view game);

// One picture (DXT5 blocks as a texture patch gets them) made larger; false when that is off or it is no picture for it. For
// the button prompts the game keeps.
bool MakeSharper(uint32_t width, uint32_t height, const uint8_t* data, size_t size, std::vector<uint8_t>& dds);

}  // namespace skylanders
