#pragma once

#include <atomic>
#include <chrono>
#include <optional>

#include "portal/portal_device.h"

namespace skylanders::portal {

// Whether a real portal has a speaker: only one that has answers the game's speaker switch ('M'). Before that no sound goes
// to it: a portal without the pipe the sound is meant for would get it as commands, and one that begins like a block write
// would be one. A busy portal misses an answer now and then, so the switch is repeated a few times.
class SpeakerSwitch {
 public:
  using Clock = std::chrono::steady_clock;
  static constexpr int kRepeats = 3;
  static constexpr std::chrono::milliseconds kRepeatAfter{500};
  // The game's switch went out.
  void Sent(const Report& report, Clock::time_point now) {
    last_ = report;
    at_ = now;
    repeats_ = 0;
  }
  void Answer() { answered_.store(true); }
  bool Answered() const { return answered_.load(); }  // any thread
  // The switch once more, when it is due.
  std::optional<Report> Again(Clock::time_point now) {
    if (Answered() || !last_ || repeats_ >= kRepeats || now - at_ < kRepeatAfter) return std::nullopt;
    ++repeats_;
    at_ = now;
    return last_;
  }

 private:
  std::optional<Report> last_;
  Clock::time_point at_{};
  int repeats_ = 0;
  std::atomic<bool> answered_{false};
};

}  // namespace skylanders::portal
