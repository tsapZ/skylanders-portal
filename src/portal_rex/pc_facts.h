#pragma once

// What a report needs of the PC besides the graphics card (which the log names already): the screens
// with their refresh rates, which a question about stutter always came back to, and the known helper
// programs that draw into the game or sit between it and the controller. Nothing personal: no monitor
// names, no paths, no other programs.

#include <string>

#include "portal/picture_size.h"

namespace skylanders {

// "2560x1440 at 144 Hz (main), 3840x2160 at 60 Hz"; empty when the system doesn't say.
std::string ScreensText();

// The known helpers loaded into this game right now, "RivaTuner, Steam overlay"; "none" without one.
// Windows only, elsewhere empty.
std::string HelpersText();

// The memory of the graphics card this game draws with, and how much of it the game uses. Windows only, elsewhere empty.
portal::CardMemory GraphicsCardMemory();

// The inside of the game's window in pixels; none without a window.
portal::PixelSize GameWindowSize();

}  // namespace skylanders
