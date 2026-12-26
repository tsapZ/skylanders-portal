#pragma once
// When to tell a player that nothing is being saved (Core of Light #262: three hours of Spyro's Adventure without one save, and
// the game said nothing). The rule only, no ReXGlue: portal_rex/save_net.cpp asks it once a frame of play.
//
// Every one of the six games makes or opens a save on the way into its first level, or a minute and a half later at most
// (Giants with a new game). So five minutes of moving through levels without one is no normal game. What doesn't count:
//   - time without a player, in a load, a menu or standing still (away from the controller, or paused),
//   - anything after a save worked: the count starts over with each one, and after the first only a row of failed ones
//     brings it back. A game that simply had nothing to save for a while is fine.

#include <cmath>
#include <cstdint>

namespace skylanders::portal {

class SaveNet {
 public:
  static constexpr double kPlay = 5 * 60;    // seconds of play without a save
  static constexpr double kGap = 1.0;        // no report for longer: a load or a menu, not play
  static constexpr double kStill = 10.0;     // standing still longer is no play
  static constexpr float kMoved = 0.5f;      // how far counts as a move, in the game's units
  static constexpr uint32_t kFailedRow = 3;  // saves failed one after the other, once one had worked

  enum class Say {
    kNothing,
    kNoSave,       // none made or opened since the start, and the game didn't even try
    kSavesFailed,  // it tries and it doesn't work
  };

  // A frame with a player in a level: `now` in seconds, the player's place, the saves that worked since the start and the
  // ones that failed since the last of those. Anything but kNothing comes once at most.
  Say Play(double now, float x, float y, float z, uint32_t kept, uint32_t failed_in_row) {
    if (said_) return Say::kNothing;
    if (kept != kept_) {
      kept_ = kept;
      played_ = 0;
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
    if (played_ < kPlay || (kept_ != 0 && failed_in_row < kFailedRow)) return Say::kNothing;
    said_ = true;
    return failed_in_row != 0 ? Say::kSavesFailed : Say::kNoSave;
  }

  double played() const { return played_; }

 private:
  bool first_ = true, said_ = false;
  double last_ = 0, moved_ = 0, played_ = 0;
  float x_ = 0, y_ = 0, z_ = 0;
  uint32_t kept_ = 0;
};

}  // namespace skylanders::portal
