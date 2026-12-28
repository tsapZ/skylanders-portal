#pragma once

// The small pictures of the last seconds, the newest pushing the oldest out (picture_ring.cpp). For a problem report: the moment is
// often over when it is written. In memory only.

#include <chrono>
#include <cstddef>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace skylanders::portal {

class PictureRing {
 public:
  using Clock = std::chrono::steady_clock;
  struct Picture {
    Clock::time_point when;
    std::shared_ptr<const std::string> bytes;  // a picture file, shared by the ring and whoever took it
  };

  // At most `count` pictures and `bytes` together.
  PictureRing(size_t count, size_t bytes) : count_(count), most_bytes_(bytes) {}

  void Add(Clock::time_point when, std::string picture);
  // What is in it, the oldest first. The ring goes on.
  std::vector<Picture> Take() const;
  void Clear();
  size_t bytes() const;

 private:
  const size_t count_, most_bytes_;
  mutable std::mutex mutex_;  // guards the rest
  std::deque<Picture> pictures_;
  size_t bytes_ = 0;
};

// The picture's name in a report: "07_16.5s-before.jpg" is the 7th, 16.5 seconds before `moment`.
std::string RingPictureName(size_t number, PictureRing::Clock::time_point when, PictureRing::Clock::time_point moment);

}  // namespace skylanders::portal
