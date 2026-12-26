#pragma once

// Two small decisions of the photo mode (portal_rex/photo_mode.cpp) that need no game: when its controls start to work, and
// when the game has stopped drawing. Unit-tested (tests/photo_gate_test.cpp).

namespace skylanders::portal {

// The press that opened the mode (A on the settings' row, Enter) is let go before the controls work. Only buttons count: a
// stick that never rests, a pedal or a second player who holds a stick would keep them off for good. And no longer than
// this, for a button that is stuck.
constexpr float kPhotoReleaseSeconds = 1.0f;

struct PhotoRelease {
  bool done = false;
  // `held`: a button or Enter is down now; `seconds`: since the mode opened. True: not yet.
  bool Waits(bool held, float seconds) {
    if (!held || seconds >= kPhotoReleaseSeconds) done = true;
    return !done;
  }
};

// The game draws no frame with the photo camera any more (its level went away, say): then the mode has to end, as nothing
// else would let the game's time run again. Counted from one look to the next, so that a display that stood still itself
// (reading a large picture back) isn't taken for it.
constexpr float kPhotoStallSeconds = 3.0f;

struct PhotoStall {
  int frames = -1;
  float waited = 0;
  // `now`: the game's frames so far; `seconds`: since the last look. True: it has stopped.
  bool Stopped(int now, float seconds) {
    if (now != frames) {
      frames = now;
      waited = 0;
      return false;
    }
    waited += seconds < 0.25f ? seconds : 0.25f;
    return waited > kPhotoStallSeconds;
  }
};

}  // namespace skylanders::portal
