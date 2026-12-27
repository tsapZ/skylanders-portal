// What a program has to finish before it ends, however it ends: once, and never holding the end up for longer than a limit.
#pragma once

#include <chrono>
#include <condition_variable>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>

namespace skylanders::portal {

// What a game finishes, in this order: the toy being written first, as it is the one that is only half there, and beside it
// the figures the game still has something for, as each has its own wait; then the health of "No healing", so what was lost
// meanwhile is in it; the portal's lights last.
struct ClosingWork {
  std::function<void()> toys, figures, health, lights;
  void operator()() const {
    std::thread beside(figures);
    toys();
    beside.join();
    health();
    lights();
  }
};

class FinishOnce {
 public:
  // The first call does `work` on a thread of its own; every call, that one too, waits for it, at most `limit`. True once
  // it is through. Any thread; the work goes on after the limit, as long as the program is there.
  bool Run(const std::function<void()>& work, std::chrono::milliseconds limit) {
    std::unique_lock lock(state_->mutex);
    if (!state_->begun) {
      state_->begun = true;
      std::thread([state = state_, work] {
        work();
        std::lock_guard done_lock(state->mutex);
        state->done = true;
        state->cv.notify_all();
      }).detach();
    }
    return state_->cv.wait_for(lock, limit, [&] { return state_->done; });
  }

 private:
  struct State {
    std::mutex mutex;
    std::condition_variable cv;
    bool begun = false, done = false;
  };
  std::shared_ptr<State> state_ = std::make_shared<State>();  // the thread may outlive this
};

}  // namespace skylanders::portal
