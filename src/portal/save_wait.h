#pragma once

// What a figure gained is on it before our own hand takes it off the portal. The games gather gold and experience and write
// them later, up to 30 seconds; the portal menu, the quick swap and the wheel take a Skylander off faster than any hand, and
// what still waited was lost (2026-12-26). So the game tells which figures it still has something for, the menu asks it to
// write that now, and the figure goes once it is written. No ImGui, no files and no clock of its own here, so it is
// unit-tested (tests/save_wait_test.cpp).

#include <array>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <span>
#include <string_view>

namespace skylanders::portal {

// The figures the game looks after, by the first four bytes of their data (RealPortalBridge::UidOf).
class FigureSaves {
 public:
  // From the game's thread, every frame in which it looks at the figure: whether it has something for it that isn't written
  // yet, a write under way included. True when it should write that now. Only atomics, so cheap enough for every frame.
  // `whole`: `unsaved` stays true without a gap until the last block of a save is on the figure and read back, so nobody has to
  // guess from the time between two blocks whether another one comes.
  bool Report(uint32_t uid, bool unsaved, bool whole = false);

  struct State {
    bool known = false;     // the game has reported it
    bool unsaved = false;   // as last reported
    bool whole = false;     // as last reported
    uint64_t reports = 0;   // grows with every report
  };
  State Of(uint32_t uid) const;
  // Whether any figure had something unwritten when the game last reported it. Any thread.
  bool AnyUnsaved() const;
  // Asks the game to write (Report answers true from now on), or no longer. Any thread.
  void WriteNow(uint32_t uid, bool now);
  // Whether somebody waits for any figure's save now. Only ever for figures of the software portal. Any thread.
  bool AnyAsked() const;

 private:
  struct Entry {
    std::atomic<uint32_t> uid{0};
    std::atomic<bool> unsaved{false}, whole{false}, now{false};
    std::atomic<uint64_t> reports{0};
  };
  Entry* Find(uint32_t uid);
  Entry* Take(uint32_t uid);

  std::array<Entry, 32> entries_;  // twice what a portal holds; the one reported longest ago makes room
  std::atomic<uint64_t> count_{0};
  std::mutex taking_;
};

// The running game's.
FigureSaves& GameFigureSaves();

// Time as the game has it: it stands still while a menu holds the game's frames, so neither a wait's limit nor the quiet
// after a write passes then. Safe from any thread.
class GameTime {
 public:
  using Time = std::chrono::steady_clock::time_point;
  void Hold(Time now);
  void Go(Time now);
  // `when` in that time; exact back to the start of the last hold.
  Time At(Time when) const;

 private:
  mutable std::mutex mu_;
  std::chrono::steady_clock::duration held_{};  // all holds that are over
  Time from_{}, to_{};                          // the last one, or the one now
  bool holding_ = false;
};

// One wait: asked every frame until it is over.
class SaveWait {
 public:
  using Time = std::chrono::steady_clock::time_point;
  // Swap Force leaves half a second between two blocks of one save. Only for a game that doesn't report `whole`.
  static constexpr std::chrono::milliseconds kQuiet{700};
  static constexpr std::chrono::milliseconds kLimit{2000};      // until the first block, and after the last one
  static constexpr std::chrono::milliseconds kLongest{10000};   // also while blocks still come
  static constexpr std::chrono::milliseconds kNoAnswer{500};    // the game doesn't look at the figure any more (a level loads)

  struct Figure {
    bool unsaved = false;                // the game has something for it
    bool looked = false;                 // the game has looked at it since the wait began
    std::optional<Time> written;         // when it last wrote a block of it
    bool whole = false;                  // FigureSaves::Report
  };
  enum class End { kNotYet, kNothing, kSaved, kNoBlock, kGone, kNoAnswer, kLimit, kLongest };

  explicit SaveWait(Time now) : start_(now) {}
  // Whether the figures can go now. `figures`: those still on the portal (none: somebody took them off meanwhile).
  End Step(std::span<const Figure> figures, Time now);
  std::chrono::milliseconds Waited(Time now) const {
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - start_);
  }

 private:
  Time start_;
  bool waited_ = false;            // it wasn't over at the first look
  bool was_unsaved_ = false;
  std::optional<Time> cleared_;    // since when the game has nothing left, after it had something
};

// Whether a wait that ended so gave up with something still unwritten: up to 30 seconds of gold and experience are missing then.
bool MayHaveLost(SaveWait::End end);

// For the log: "its progress is written", ...
std::string_view SaveWaitText(SaveWait::End end);

}  // namespace skylanders::portal
