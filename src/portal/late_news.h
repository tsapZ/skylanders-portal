#pragma once
// What a game tells a run only once (a Soul Gem, a level's end, the stars of a save), kept while the run file can't be read: until
// 2026-12-27 such a gem was gone when another program held the file for more than half a second. In the order it was told, as a gem
// counts otherwise when its level was finished before it. No files and no clock of its own here, so it is unit-tested
// (tests/late_news_test.cpp). One thread.

#include <algorithm>
#include <chrono>
#include <deque>
#include <functional>
#include <utility>

namespace skylanders::portal {

class LateNews {
 public:
  using Time = std::chrono::steady_clock::time_point;
  // Tells the run one thing; false when the run file couldn't be read, then it is called again later.
  using News = std::function<bool()>;
  static constexpr std::chrono::seconds kFirstWait{1}, kLongestWait{16};

  // Tells `news`, behind what still waits. False when something waits now.
  bool Tell(News news, Time now) {
    waiting_.push_back(std::move(news));
    return TellAll(now);
  }
  // Every frame while something waits: tells it again when its time has come. True when nothing waits any more.
  bool Again(Time now) { return waiting_.empty() || (now >= next_ && TellAll(now)); }
  // Another run begins: what waits belongs to the old one.
  void Forget() { waiting_.clear(); }
  bool Waits() const { return !waiting_.empty(); }

 private:
  bool TellAll(Time now) {
    while (!waiting_.empty()) {
      if (!waiting_.front()()) {
        next_ = now + wait_;
        wait_ = std::min(wait_ * 2, std::chrono::seconds(kLongestWait));
        return false;
      }
      wait_ = kFirstWait;
      waiting_.pop_front();
    }
    return true;
  }

  std::deque<News> waiting_;
  std::chrono::seconds wait_ = kFirstWait;
  Time next_{};
};

}  // namespace skylanders::portal
