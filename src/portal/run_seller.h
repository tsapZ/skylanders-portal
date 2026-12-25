#pragma once
// The seller of a run's shop, a character in the hub (Core of Light #284): when the game makes him, and which player has the
// shop. The plain rules without the settings or ReXGlue, unit-tested (tests/run_seller_test.cpp); portal_rex/run_seller.h
// puts them to work, run_logic.h has the wares.
//
// Everything here follows from what it is told, never from this PC's own clock or controllers. So two linked copies of a
// game, which calculate the same, keep the same shop: a press on the seller, who is in the game and the time come from the
// game, and what happens on one PC only (its player closes the page) reaches both as a text (ClosedText, UsedText).

#include <cstdint>
#include <string>
#include <string_view>

namespace skylanders::portal::run {

inline constexpr uint32_t kSellerPlayers = 4;

// Something the seller could say. No words yet: every seller gets lines of his own later.
enum class SellerLine {
  kNone,
  kBusy,         // another player has the shop
  kNotNow,       // the shop may not open at this moment
  kNothingLeft,  // open, but nothing is in stock
};

// What a press on the seller brings.
struct SellerAnswer {
  bool open = false;  // the shop's page opens for this player
  SellerLine line = SellerLine::kNone;
  uint32_t visit = 0;  // open: the number of this visit, to say later that it is over
};

// Why the shop is free again.
enum class SellerFreed { kNo, kClosed, kLeft, kTimeout };

// Who has the shop: one player at a time.
class SellerDesk {
 public:
  static constexpr uint32_t kNobody = ~uint32_t{0};
  // So long without a sign of the page being used, and the shop is free again: a page that never opened, a copy that is gone.
  static constexpr uint64_t kTimeoutMs = 90'000;

  // `player` (0-3) pressed the button in front of the seller. The one who has the shop gets it again: the press can't come
  // through an open page, so the page is gone and nobody said so.
  SellerAnswer TalkedTo(uint32_t player, bool may_open, uint64_t now_ms);
  // Every frame. `players`: bit n is player n + 1, set while they are in the game with a Skylander that stands. One who
  // leaves or falls gives the shop up.
  SellerFreed Update(uint32_t players, uint64_t now_ms);

  // The page of a visit closed, and it was used just now. An old visit's changes nothing.
  bool Closed(uint32_t player, uint32_t visit);
  bool Used(uint32_t player, uint32_t visit, uint64_t now_ms);
  // The two as one line for the other copy, and what such a line does. False for one that says nothing here.
  static std::string ClosedText(uint32_t player, uint32_t visit);
  static std::string UsedText(uint32_t player, uint32_t visit);
  bool Hear(std::string_view text, uint64_t now_ms);

  // Whether this visit still has the shop: a page whose visit is over closes itself.
  bool Holds(uint32_t player, uint32_t visit) const { return Has(player, visit); }
  // The hub is gone, or a cutscene began: nobody has the shop.
  void Clear() { holder_ = kNobody; }
  uint32_t holder() const { return holder_; }
  uint32_t visit() const { return visit_; }

 private:
  bool Has(uint32_t player, uint32_t visit) const { return holder_ != kNobody && player == holder_ && visit == visit_; }

  uint32_t holder_ = kNobody;
  uint32_t visit_ = 0;
  uint64_t used_ms_ = 0;
};

// When the game makes the seller: once per stay in the hub, a moment after it began, so its own characters stand by then.
class SellerPlace {
 public:
  static constexpr uint64_t kWaitMs = 2'000;     // in the hub and calm (no cutscene), before he is made
  static constexpr uint64_t kGiveUpMs = 15'000;  // made, but nobody came
  // Made at most so often in one visit when the game takes him away before he was there: a hub that still loads cleans up
  // what was made during the load (Giants, 2026-12-25).
  static constexpr uint32_t kTries = 5;

  enum class Step {
    kNone,
    kMake,     // the game makes him now
    kArrived,  // he is there
    kGaveUp,   // nobody came; tried again on the next visit to the hub
  };
  // Every frame. `wanted`: the setting. `there`: the game sees the seller. `gone`: the last one made is no longer in the
  // game. Each step comes once per character made.
  Step Update(bool wanted, bool in_hub, bool calm, bool there, uint64_t now_ms, bool gone = false);
  // How long the last wait took, for the log.
  uint64_t waited_ms() const { return waited_ms_; }

 private:
  enum class State { kAway, kWaiting, kMade, kThere, kDone };
  State state_ = State::kAway;
  uint64_t since_ms_ = 0;
  uint64_t waited_ms_ = 0;
  uint32_t tries_ = 0;  // made in this visit without being there once
};

}  // namespace skylanders::portal::run
