#pragma once

// The number checks of the dev kits' input scripts (input_script.cpp; next47 lib review): a wait, a hold or a stick
// move whose number doesn't parse or makes no sense is a syntax error, reported with its line, not a silent shift of
// the timeline. Header only, so it is unit-tested without the SDK (tests/script_numbers_test.cpp).

#include <cmath>

namespace skylanders::dev {

// `wait <seconds>` at script time `t`: any finite number, negative ones too (`hold b 1500; wait -1.5; shot x` takes
// the picture during the hold), as long as the time doesn't go back past the script's start.
inline bool ScriptWait(double t, double seconds) { return std::isfinite(seconds) && t + seconds >= 0.0; }

// A press's or a stick move's length in milliseconds: finite, not negative.
inline bool ScriptLength(double ms) { return std::isfinite(ms) && ms >= 0.0; }

// A stick axis: -1 (left / down) to 1.
inline bool ScriptAxis(double v) { return std::isfinite(v) && v >= -1.0 && v <= 1.0; }

}  // namespace skylanders::dev
