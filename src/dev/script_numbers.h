#pragma once

// The number checks of the dev kits' input scripts (input_script.cpp; next47 lib review): a wait, a hold or a stick
// move whose number doesn't parse or makes no sense is a syntax error, reported with its line, not a silent shift of
// the timeline. Header only, so it is unit-tested without the SDK (tests/script_numbers_test.cpp).

#include <algorithm>
#include <cmath>

namespace skylanders::dev {

// The longest wait, press or stick move: a day. Longer ones are typing mistakes (`wait 1e300`), and the scheduler's
// conversion to its clock's ticks would overflow on them.
inline constexpr double kScriptMaxSeconds = 86400.0;

// `wait <seconds>` at script time `t`: any finite number up to a day, negative ones too (`hold b 1500; wait -1.5;
// shot x` takes the picture during the hold), as long as the time doesn't go back past the script's start. A hair
// below 0 counts as 0: `wait 0.3; wait -0.1; wait -0.2` sums to -2.8e-17 in doubles.
inline bool ScriptWait(double t, double seconds) {
  return std::isfinite(seconds) && std::abs(seconds) <= kScriptMaxSeconds && t + seconds >= -1e-9;
}
// The script time after such a wait (never below 0).
inline double ScriptAfterWait(double t, double seconds) { return std::max(0.0, t + seconds); }

// A press's or a stick move's length in milliseconds: finite, not negative, up to a day.
inline bool ScriptLength(double ms) { return std::isfinite(ms) && ms >= 0.0 && ms <= kScriptMaxSeconds * 1000.0; }

// A stick axis: -1 (left / down) to 1.
inline bool ScriptAxis(double v) { return std::isfinite(v) && v >= -1.0 && v <= 1.0; }

}  // namespace skylanders::dev
