#pragma once
// When to tell a player that nothing is being saved (Core of Light #262: three hours of Spyro's Adventure without one save, and
// the game said nothing). The rule only, no ReXGlue: portal_rex/save_net.cpp asks it once a frame of play.
//
// No save at all: every one of the six games makes or opens one on the way into its first level, or a minute and a half later
// at most (Giants with a new game, 97 s; in 765 logs none came later than the first level). So two and a half minutes of
// moving through levels without one is no normal game. Time without a player, in a load, a menu or standing still (away from the
// controller, or paused) doesn't count. A game that had a save and then nothing to save for a while is fine.
//
// Failed saves are no guess: since they are logged (18 December) no log has one that wasn't made on purpose. So:
//   - one that is closed with a part missing (a full disk) is told at once: the player can still make room and save again,
//   - one that can't be made or opened gets kFailing: a virus scanner lets go sooner, and a game that saves tries again
//     within seconds.
// Before, both waited for five minutes of play and the second one for three in a row, and the player went on losing progress.

#include <cmath>
#include <cstdint>

namespace skylanders::portal {

class SaveNet {
 public:
  static constexpr double kPlay = 2.5 * 60;  // seconds of play without a save
  static constexpr double kFailing = 30;     // seconds since a save failed and none worked
  static constexpr double kAgain = 15 * 60;  // seconds until failed ones are told again, when there were new ones
  static constexpr double kGap = 1.0;        // no report for longer: a load or a menu, not play
  static constexpr double kStill = 10.0;     // standing still longer is no play
  static constexpr float kMoved = 0.5f;      // how far counts as a move, in the game's units

  enum class Say {
    kNothing,
    kNoSave,       // none made or opened since the start, and the game didn't even try
    kSavesFailed,  // it tries and it doesn't work
  };

  // A frame with a player in a level: `now` in seconds, the player's place, the saves that worked since the start, the ones
  // that failed since the last of those, and all that were closed with a part missing. kNoSave comes once at most.
  Say Play(double now, float x, float y, float z, uint32_t kept, uint32_t failed_in_row, uint32_t incomplete = 0) {
    if (kept != kept_) {
      kept_ = kept;
      if (failed_in_row == 0) played_ = 0;  // on a full disk a save is made first and fails only when it is filled
    }
    const double gap = first_ ? 0 : now - last_;
    if (first_ || std::fabs(x - x_) + std::fabs(y - y_) + std::fabs(z - z_) >= kMoved) {
      x_ = x;
      y_ = y;
      z_ = z;
      moved_ = now;
    }
    first_ = false;
    last_ = now;
    if (gap > 0 && gap <= kGap && now - moved_ <= kStill) played_ += gap;

    if (failed_in_row == 0) {
      failing_ = false;
      told_in_row_ = 0;
    } else if (!failing_) {
      failing_ = true;
      failing_since_ = now;
    }
    const bool broken = incomplete != incomplete_;
    incomplete_ = incomplete;
    if (broken || (failing_ && failed_in_row > told_in_row_ && now - failing_since_ >= kFailing)) {
      if (told_failed_ && now - failed_told_at_ < kAgain) return Say::kNothing;
      told_failed_ = true;
      failed_told_at_ = now;
      told_in_row_ = failed_in_row;
      return Say::kSavesFailed;
    }
    if (said_no_save_ || kept_ != 0 || failed_in_row != 0 || played_ < kPlay) return Say::kNothing;
    said_no_save_ = true;
    return Say::kNoSave;
  }

  double played() const { return played_; }

 private:
  bool first_ = true, said_no_save_ = false, told_failed_ = false, failing_ = false;
  double last_ = 0, moved_ = 0, played_ = 0, failing_since_ = 0, failed_told_at_ = 0;
  float x_ = 0, y_ = 0, z_ = 0;
  uint32_t kept_ = 0, incomplete_ = 0, told_in_row_ = 0;
};

}  // namespace skylanders::portal
