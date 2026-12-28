#include "portal/picture_ring.h"

#include <algorithm>
#include <cstdio>
#include <utility>

namespace skylanders::portal {

void PictureRing::Add(Clock::time_point when, std::string picture) {
  if (picture.empty() || picture.size() > most_bytes_) return;
  auto bytes = std::make_shared<const std::string>(std::move(picture));
  std::lock_guard lock(mutex_);
  bytes_ += bytes->size();
  pictures_.push_back({when, std::move(bytes)});
  while (pictures_.size() > count_ || bytes_ > most_bytes_) {
    bytes_ -= pictures_.front().bytes->size();
    pictures_.pop_front();
  }
}

std::vector<PictureRing::Picture> PictureRing::Take() const {
  std::lock_guard lock(mutex_);
  return {pictures_.begin(), pictures_.end()};
}

void PictureRing::Clear() {
  std::lock_guard lock(mutex_);
  pictures_.clear();
  bytes_ = 0;
}

size_t PictureRing::bytes() const {
  std::lock_guard lock(mutex_);
  return bytes_;
}

std::string RingPictureName(size_t number, PictureRing::Clock::time_point when, PictureRing::Clock::time_point moment) {
  const double before = std::max(0.0, std::chrono::duration<double>(moment - when).count());
  char name[64];
  std::snprintf(name, sizeof(name), "%02u_%.1fs-before.jpg", unsigned(number), before);
  return name;
}

}  // namespace skylanders::portal
