#pragma once

#include <array>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <utility>

#include "portal/portal_device.h"
#include "portal/save_area.h"

namespace skylanders::portal {

// The part of the last save a toy went away without, kept beside its backup file. Also written before a save area is begun,
// so that a game that ends in the middle of it (a crash, a power cut) can finish it too.
struct UnsavedToy {
  FigureData left{};  // the toy as the last write left it
  FigureData want{};  // as it should be: finished saves only
  int unsure = -1;    // a block written last and not read back: the toy may hold anything there
  // Before an area is begun: which one (a number of WriteOrder's), else -1. It may have been written up to any block since,
  // in the order the blocks go out, and the block it was at may hold anything.
  int area = -1;
  // Whether `toy`, just read, is still exactly as it was left.
  bool IsLeft(const FigureData& toy) const;
};
bool SaveUnsavedToy(const std::filesystem::path& path, const UnsavedToy& unsaved);
std::optional<UnsavedToy> LoadUnsavedToy(const std::filesystem::path& path);  // nullopt: none, or not one

// Brings a game's saves onto one real toy the way the games do it on a console (read in Spyro's Adventure's and Imaginators'
// code, 2026-12-24), so the toy keeps one whole save area whatever happens:
//   - only finished saves, and only the blocks that differ, one save area after the other, the older one on the toy first;
//   - an area's body first, its header last, and every block read back and compared before the next one;
//   - no header after a block that wouldn't take, and nothing in any other area until that one is whole.
//   - never a block of an Imaginators toy's signature, whatever the game's copy has there;
//   - nothing at all on a toy whose header is wrong (HeaderIsRight): the game's data would have been made with a wrong key.
// And one thing the games don't do: the toy is looked at again (blocks 0 and 1), so a save can't land on another toy that was
// put there while the PC was too busy to see the change: before an area is begun, before its header, before a block that is
// an Imaginators toy's signature on another toy, and after a block that came back wrong.
// The game itself sees every write to the emulated copy succeed at once and goes on to its other area, so it can't do this.
// No portal and no threads in here: the owner sends what Next gives and says what came back.
class ToySave {
 public:
  using Clock = std::chrono::steady_clock;
  struct Limits {
    std::chrono::milliseconds pause{150};  // before a block is written or read again
    int tries = 5;                         // writes of one block that read back wrong (the games' number)
    int reads = 5;                         // unanswered or refused read backs after one write
    // After a round that failed the next one comes by itself after this, `rounds` times, or at the game's next save.
    std::chrono::milliseconds round_pause{5000};
    int rounds = 3;
    // A figure whose save areas this doesn't know: its save counts as finished when the game has written nothing for so long.
    std::chrono::milliseconds quiet{500};
    // Known areas whose checksums stay wrong though the header was written last (nothing seen does that).
    std::chrono::milliseconds quiet_wrong{3000};
  };
  // The next command for the toy. The toy is taken to hold neither the old nor the new block from a write on until it is
  // read back.
  struct Command {
    bool write = false;
    int block = 0;
    std::array<uint8_t, kBlockSize> bytes{};  // write only
  };
  enum class Event { kNone, kGaveUp, kSaved, kOtherToy, kLocked };  // kLocked: a save for a toy with a wrong header

  ToySave() = default;
  ToySave(const FigureData& toy, const Limits& limits);  // `toy`: every block as read from it

  // The figure as the game has it now. `wrote`: for each block a number that grows with every change of the game's, 0 for
  // none; `at`: when the last one was. Only after a change. Ignored when it is another figure's data (SameToy).
  void Want(const FigureData& want, const std::array<uint32_t, kBlockCount>& wrote, Clock::time_point at);
  // Event::kSaved once the toy has every finished save, also without a failure before.
  void TellWhenSaved() { tell_ = true; }
  // The toy may have been away unnoticed (it was announced again, the portal had to be set up again, the PC slept): before
  // anything else is written, and also when nothing is to be written, it is looked at again with every save's header, which
  // any save made elsewhere changes. Event::kOtherToy when it isn't as this left it.
  void Recheck();
  // The same after a short pause, with blocks 0 and 1 only, and only while an area is being written. A PC that is that slow
  // all the time still gets its save through: one look for each write.
  void Doubt() {
    if (Writing() && !fresh_ && check_.none()) CheckToy();
  }
  // From now on only the area it is at is finished, no other one is begun.
  void Close() { closing_ = true; }

  std::optional<Command> Next(Clock::time_point now);
  void BlockRead(int block, const uint8_t* bytes, Clock::time_point now);  // the answer to a read
  void ReadMissed(Clock::time_point now);                                  // a read refused or unanswered
  // A write needs no answer here: refused, unanswered or taken, the read back that comes next decides.

  // An area is begun and not whole, and is worked on (not waiting for its next round).
  bool Writing() const { return area_ && !waiting_; }
  // What the toy would go without if it were lifted now; nullopt when it has every finished save. `ahead`: for the file
  // written before the area it is at is begun (UnsavedToy::area).
  std::optional<UnsavedToy> Rest(bool ahead = false) const;
  // Once after each change of what is to be written: before the next write, Rest(true) belongs into the toy's file.
  bool TakePlan() { return std::exchange(plan_, false); }
  // An area is begun and not whole.
  bool InArea() const { return area_.has_value(); }
  // Nothing more comes by itself: the toy has every finished save, or a block wouldn't take and the rounds are used up.
  bool Settled(Clock::time_point now) const {
    if (look_) return false;
    if (area_) return waiting_ && round_ >= limits_.rounds;
    return !again_ || now - changed_ > limits_.quiet_wrong + std::chrono::milliseconds(100);  // one the game never finished
  }
  int arrived() const { return arrived_; }  // blocks read back as written, so far
  const FigureData& toy() const { return toy_; }
  int failed_block() const { return failed_block_; }
  // What happened since the last call.
  Event TakeEvent();

 private:
  bool Differs(const SaveArea& area) const;
  // The area's save is finished in want_: its checksums are right, or for one without known ones the game went quiet.
  bool Finished(const SaveArea& area, const SaveArea* other, Clock::time_point now) const;
  bool HeaderLast(const SaveArea& area) const;
  uint32_t LastWrote(const SaveArea& area) const;
  void Look(Clock::time_point now);  // refreshes the area being written, or picks the next one
  void Plan() {
    CheckToy();
    plan_ = true;
  }
  void CheckToy() { check_.set(0).set(1); }
  int NextBlock() const;
  void GiveUp(int block, Clock::time_point now);

  Limits limits_;
  FigureData toy_{};
  std::bitset<kBlockCount> unsure_;
  FigureData want_{};
  std::array<uint32_t, kBlockCount> wrote_{};
  Clock::time_point changed_{};
  bool closing_ = false;
  bool locked_ = false;  // its header is wrong

  SaveAreas toy_areas_, want_areas_;  // as at the last Look
  SaveLayout layout_ = SaveLayout::kUnknown;
  bool look_ = false;                       // want_ or the toy changed since the last Look
  std::optional<Clock::time_point> again_;  // Look again then: a save isn't finished yet

  std::optional<SaveArea> area_;  // being written
  FigureData save_{};             // what it gets: only the area's blocks count
  bool begun_ = false;            // a write of it went out
  bool plan_ = false;             // TakePlan
  std::bitset<kBlockCount> check_;  // to be read again and compared before anything is written
  Clock::time_point check_at_{};    // not before this while nothing is being written
  bool fresh_ = false;              // the toy was looked at since the last write
  int wrong_ = -1;                  // a block that came back wrong, until the toy was looked at again
  int block_ = -1;                  // the block of the last write or read back
  int tries_ = 0, reads_ = 0, round_ = 0;
  int arrived_ = 0;
  bool waiting_ = false;  // given up, until pause_
  Clock::time_point pause_{};
  int failed_block_ = -1;
  bool tell_ = false;  // kGaveUp was the last news, or TellWhenSaved
  Event event_ = Event::kNone;
};

}  // namespace skylanders::portal
