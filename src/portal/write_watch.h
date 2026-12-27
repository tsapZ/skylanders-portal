#pragma once

#include <chrono>
#include <optional>

namespace skylanders::portal {

// Whether the player has to hear that a file can't be written: one word when that lasts, one when it works again, nothing about a
// virus scanner that holds it for a moment. The caller goes on trying. One per file; not thread-safe.
class WriteWatch {
 public:
  using Clock = std::chrono::steady_clock;
  enum class Say { kNothing, kNotSaved, kSavedAgain };

  static constexpr std::chrono::seconds kLasts{5};     // failing for this long is no scanner any more
  static constexpr std::chrono::seconds kTryAgain{10};  // how long the caller waits between two tries

  // A write was tried.
  Say Result(bool written, Clock::time_point now) {
    if (written) {
      const bool told = told_;
      failing_since_.reset();
      told_ = false;
      return told ? Say::kSavedAgain : Say::kNothing;
    }
    if (!failing_since_) failing_since_ = now;
    if (told_ || now - *failing_since_ < kLasts) return Say::kNothing;
    told_ = true;
    return Say::kNotSaved;
  }

 private:
  std::optional<Clock::time_point> failing_since_;
  bool told_ = false;
};

}  // namespace skylanders::portal
