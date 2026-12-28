#pragma once

#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <functional>
#include <mutex>
#include <optional>
#include <span>
#include <vector>

#include "portal/portal_device.h"

namespace skylanders::portal {

// A figure as one of the game's writes left it. `known`: the blocks that are the figure's own; of a copy still being read
// from a real portal (PlaceLoadingFigure) the others are zeros here, however soon after the write they come in.
struct WrittenFigure : FigureData {
  std::bitset<kBlockCount> known;
};

// A portal implemented in software. Answers the game's command reports, holds up to 16 figures,
// and can be driven from another thread through PlaceFigure / RemoveFigure.
class SoftwarePortal : public PortalDevice {
 public:
  void Write(const Report& report) override;
  Report Read() override;
  // Passes speaker audio to the audio sink, if any.
  void WriteAudio(std::span<const int16_t> pcm) override;

  // Where speaker audio goes; nullptr drops it (and 'M' then reports no speaker). Not owned.
  // Thread-safe.
  void SetAudioSink(PortalAudioSink* sink);

  // Control API. Thread-safe.
  //
  // `source`, if given, is remembered alongside `data` under the same lock, so a write callback
  // fired for this slot always sees the source that matches whichever figure is actually live at
  // that instant — even across a swap (PlaceFigure called again on an already-present slot) with
  // no separate, independently-lockable bookkeeping that could ever fall out of step with it.
  bool PlaceFigure(int slot, const FigureData& data,
                   std::optional<std::filesystem::path> source = std::nullopt);  // false if out of range,
                                                                                  // or `source` is in another slot
  bool RemoveFigure(int slot);  // false if out of range or empty; also forgets the source
  bool HasFigure(int slot) const;
  // The game's portal driver took one step: it looked at which places hold a toy (PortalDriverClockHook, every frame or every
  // few milliseconds). A toy put on a place another one has just left is reported only kGoneLooks steps after the other was
  // reported as leaving: the game drops a read under way in one step and forgets the toy in a later one, and a toy that is
  // back by then is read with the old one's error still set. Trap Team then says that a toy has a problem. A hand is never
  // that fast. While the game's steps aren't told, nothing waits. Thread-safe.
  void NoteGameLooked() { looks_.fetch_add(1, std::memory_order_relaxed); }
  // The game needs two to four steps, by its code; the rest is margin. 0.1 s at 60 FPS, 0.2 s at 30.
  static constexpr uint32_t kGoneLooks = 6;
  // Whether the figure that was on the slot is still to be reported as leaving, or the game hasn't looked often enough
  // since. Only while the slot is empty; never while the game's steps aren't told. Thread-safe.
  bool StillLeaving(int slot) const;
  // Whether the slot has held the same figure for at least `time`, counted from when the game was told of it. Thread-safe.
  bool FigureOnFor(int slot, std::chrono::milliseconds time,
                   std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) const;
  std::optional<FigureData> Figure(int slot) const;
  // When the game last wrote a block of the figure on this slot; nullopt before the first one. Thread-safe.
  std::optional<std::chrono::steady_clock::time_point> LastWrite(int slot) const;
  std::optional<std::filesystem::path> Source(int slot) const;  // nullopt if empty, out of range, or no source
  // Every file a write of the game can still go into: the figures' on the slots, both of a pending swap, and one whose write
  // is on its way through the write callback. Nobody else may change those. Thread-safe.
  std::vector<std::filesystem::path> FilesInUse() const;

  // A copy of a toy still being read from a real portal (the hybrid bridge, portal_mode hybrid):
  // only the blocks in `known` are there yet, the rest come through FillBlock. The game's read of
  // a missing block is answered when the block comes, and until then the portal answers nothing at
  // all, as a real portal busy reading a figure does (no status reports either; after
  // kReadHoldLimit the read is answered as one that failed, and the game asks again). The game's
  // writes reach the write callback without the source, so nothing is saved before the copy is
  // whole (FinishLoading). Only into an empty slot: false otherwise, out of range, or `source` in
  // another slot. Thread-safe.
  bool PlaceLoadingFigure(int slot, const FigureData& data, const std::bitset<kBlockCount>& known,
                          std::optional<std::filesystem::path> source);
  // One more block (16 bytes) of a loading copy; answers the game's reads waiting for it. Not taken
  // (false) when the slot holds no loading copy or has the block already: the game wrote it
  // meanwhile, and the game's data wins. Thread-safe. Virtual for the bridge's test, which writes right behind it.
  virtual bool FillBlock(int slot, int block, std::span<const uint8_t> bytes);
  // The block of a loading copy the game has waited for longest, if it waits for one.
  std::optional<int> WantedBlock(int slot) const;
  bool IsLoading(int slot) const;
  // The loading copy in this slot as it is now, with the blocks it has; nullopt when none is loading there.
  std::optional<WrittenFigure> Loading(int slot) const;
  // The copy has every block and its source file holds `saved`: the game's writes save to the
  // source again from now on. False (still loading) when a block is missing or the data changed
  // since `saved` (a write came in meanwhile: save that and call again).
  bool FinishLoading(int slot, const FigureData& saved);
  // How long a read of a loading copy's missing block waits at most.
  static constexpr std::chrono::milliseconds kReadHoldLimit{1000};

  // Whether the game knows every figure that is on: it watches the portal, and has begun to read each of them at
  // least `after_read` ago, or left it unread for `unread_limit` (a figure it has no use for). Figures that come in
  // the same status report have no order: the game picks its players from them as it likes (network_figures.cpp).
  // Thread-safe.
  bool FiguresSettled(std::chrono::milliseconds after_read, std::chrono::milliseconds unread_limit,
                      std::chrono::steady_clock::time_point now = std::chrono::steady_clock::now()) const;

  // Called after a successful figure write ('W' to a present slot and a valid block), with the
  // slot index, the figure's full data at that point, and the source PlaceFigure was given for
  // that slot (nullopt if none). Runs on the calling thread (whichever thread called Write()),
  // outside the portal's lock. Pass nullptr to remove it.
  void SetWriteCallback(
      std::function<void(int slot, const WrittenFigure& data,
                         const std::optional<std::filesystem::path>& source)>
          callback);

  // Called for every 'Q' (read) and 'W' (write) that touches a present slot's block within range,
  // with "read" or "write", the slot, the block index, and a pointer to that block's 16 bytes --
  // purely for optional trace logging of the raw wire bytes, to support the future research phase
  // that determines real level/gold/nickname offsets (see figure_stats.h). Runs synchronously
  // under the portal's lock (like the callback above, but note it fires *inside* Write(), not
  // after unlocking), so it must be cheap and must not call back into this SoftwarePortal.
  // SoftwarePortal deliberately has no ReXGlue dependency of its own (see CMakeLists.txt), so it
  // cannot call REXLOG_TRACE directly -- whoever wires this up (see portal_hook.cpp, which does
  // link ReXGlue) does the actual logging. Pass nullptr to remove it.
  void SetResearchLogCallback(
      std::function<void(const char* op, int slot, int block, const uint8_t* data, size_t n)>
          callback);

  // The second half of a Swapper is told to the game later when it comes at a bad moment (AnnounceOrHoldLocked). Off until
  // the game's own portal turns it on.
  void HoldSwapperHalves(bool on);

 private:
  enum class SlotState : uint8_t { kEmpty = 0, kReady = 1, kRemoving = 2, kAdded = 3 };
  struct Slot {
    bool present = false;
    SlotState state = SlotState::kEmpty;
    int reports_left = 0;  // status reports still to show kAdded
    // When the game was told of the figure, and when it first read it since (FiguresSettled).
    std::chrono::steady_clock::time_point added_at{};
    std::optional<std::chrono::steady_clock::time_point> read_at;
    std::optional<std::chrono::steady_clock::time_point> written_at;  // LastWrite
    FigureData data{};
    std::optional<std::filesystem::path> source;
    // A swap onto this slot while the game watches (Core of Light #60): the old figure is reported
    // as removing for one status report, its writes still going to its own file, then this one
    // comes in as added.
    bool swap_pending = false;
    // On, but the game isn't told before then (AnnounceOrHoldLocked): the second half of a Swapper.
    std::optional<std::chrono::steady_clock::time_point> announce_at;
    FigureData next_data{};
    std::optional<std::filesystem::path> next_source;
    // On the slot, but not reported yet: the game has to see the place empty first (NoteGameLooked). Until then the game's
    // reads and writes of the slot find no figure, they are meant for the one before.
    bool arriving = false;
    std::optional<uint32_t> gone_look;  // looks_ when the figure before was reported as removing
    // A copy still being read from a real portal (PlaceLoadingFigure): the blocks it has.
    bool loading = false;
    std::bitset<kBlockCount> known;
  };
  // A reply for the game. A read of a loading copy's missing block waits in the queue, and every
  // reply behind it with it (a real portal answers in order), until the block comes.
  struct Reply {
    Report report{};
    int wait_slot = -1;  // >= 0: waits for this slot's block wait_block
    int wait_block = -1;
    std::chrono::steady_clock::time_point since{};
  };

  // The slot's figure is reported as added from now on, or once the game has seen the place empty.
  void AnnounceLocked(Slot& s);
  // The same, or a moment later: a Swapper's half whose other half the game has just been told of. Swap Force looks for both
  // halves right as the first one comes; one that follows within 0.1 to 0.25 s falls into the picture of the two elements, and
  // the game then asks for a Skylander again (SwapForceRecomp #92, measured 2026-12-28: at once and from 0.4 s on is fine).
  // A real portal's halves are read one after the other, and a co-op guest's come over the network, so they can fall in there.
  void AnnounceOrHoldLocked(Slot& s);
  // Whether the figure before is still to be reported as removing, or the game hasn't looked often enough since.
  bool StillLeavingLocked(const Slot& s) const;
  // Puts a pending swap's figure into the slot (as added while active).
  void ApplySwapLocked(Slot& s);
  // Answers the reads waiting for `slot` (only those for `block` if it is >= 0): with the block
  // when the slot's figure has it, else as a read that found no figure.
  void AnswerWaitsLocked(int slot, int block);
  // The waiting reads of `slot` answered as finding no figure, and its loading state ended: its
  // figure is going or being replaced.
  void EndLoadingLocked(int slot);
  // `data` into an empty or inactive slot, or as a pending swap (PlaceFigure, PlaceLoadingFigure).
  bool PlaceLocked(int slot, const FigureData& data, std::optional<std::filesystem::path> source);

  Report StatusReportLocked();

  std::atomic<PortalAudioSink*> audio_sink_{nullptr};
  mutable std::mutex mu_;
  std::deque<Reply> replies_;
  std::array<Slot, kMaxFigures> slots_{};
  bool active_ = false;
  bool hold_halves_ = false;
  uint8_t counter_ = 0;
  std::atomic<uint32_t> looks_{0};  // NoteGameLooked; 0 while nobody tells
  std::vector<std::filesystem::path> saving_;  // of the writes in the write callback now
  std::function<void(int, const WrittenFigure&, const std::optional<std::filesystem::path>&)> on_write_;
  std::function<void(const char*, int, int, const uint8_t*, size_t)> research_log_;
};

}  // namespace skylanders::portal
