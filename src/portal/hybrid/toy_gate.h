#pragma once

// The gate between a real portal and the game (portal_mode "hybrid"): the rules of a run (portal_rex/run_rules.h) for the
// toys standing on the real portal, as the portal menu keeps them for the figures picked there.
//   - RealPortalBridge reads a toy's first blocks, holds it back and says which toys stand there (RealToy); Judge answers
//     for each one whether the game gets it. A toy held back isn't there for the game, and nothing goes onto it.
//   - A locked toy (a fallen one too) stays out, and one the game has already goes off again: the run was started, or the
//     Skylander fell, while it stood there. The team's size and "rests until the level ends" only keep a toy from coming in.
//   - The two halves of a Swapper are one Skylander, led by the top half as in the menu: one half refused keeps both out,
//     and they count once in the team.
//   - Asked again and again while the toys stand there, so a toy comes in once its rule allows it. One that was refused
//     and is allowed later waits until its player (the one it was put on for) has no other Skylander on and no menu open:
//     it would come in as a second player's, or close the menu.
//   - The reason is said once for each time a toy is put on.
// Without the menu or ReXGlue, so it is unit-tested (tests/toy_gate_test.cpp). One thread.

#include <chrono>
#include <cstdint>
#include <functional>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/portal_device.h"

namespace skylanders::portal {

// A toy on the real portal, as the bridge knows it.
struct RealToy {
  int real_slot = 0;
  uint64_t placing = 0;   // another number each time a toy is put on
  bool ready = false;     // its first blocks (identity) are read; false: nothing to judge yet
  bool in_game = false;   // its copy is on the emulated portal
  bool whole = false;     // every block is read
  FigureData data{};      // as read from the toy, blocks not read yet are zero
};

enum class ToyAnswer : uint8_t {
  kIn,       // the game may have it
  kOut,      // not now
  kReadAll,  // not now: read the whole toy first, the answer needs it
};

struct ToyVerdict {
  int real_slot = 0;
  uint64_t placing = 0;
  ToyAnswer answer = ToyAnswer::kIn;
};

// Whose a toy is. `on`: for each player the figures the menu counts as theirs, a Swapper's half as that, any other kNone.
using FiguresOn = std::vector<std::vector<SwapperHalf>>;
// A player whose toy the gate let in, and when.
struct ToyTaken {
  uint32_t player = 0;
  std::chrono::steady_clock::time_point since{};
};
// The portal menu open now.
struct ToyMenu {
  uint32_t player = 0;
  std::chrono::steady_clock::time_point since{};
};
// The other half of a Swapper is on, and none like this one.
bool LacksHalf(SwapperHalf half, const std::vector<SwapperHalf>& on);
// Which of a player's figures leads the Skylander in play, as an index: a whole one, else the top half with a bottom half on
// too. A lone half can't be played: nothing.
std::optional<size_t> LeadOf(const std::vector<SwapperHalf>& on);
// Which of a player's figures (as indexes) a new one takes the place of: a whole one that of all, a half that of a whole
// one and of the same half.
std::vector<size_t> InTheWay(SwapperHalf half, const std::vector<SwapperHalf>& on);
// Without rules (no run), no menu open: a player with an opposite half on gets a half, else the first player with nothing
// on; nobody when every player has a figure.
std::optional<uint32_t> PlayerOfToy(SwapperHalf half, const FiguresOn& on);
// With rules: the open menu's player, who is waiting for a toy, unless one was let in for them since it opened; else the
// player who lacks exactly this half; else the first one with nothing on and no toy let in.
std::optional<uint32_t> PlayerOfToy(SwapperHalf half, const FiguresOn& on, const std::vector<ToyTaken>& taken,
                                    const std::optional<ToyMenu>& menu);

class ToyGate {
 public:
  using Clock = std::chrono::steady_clock;

  enum class Lock { kFree, kLocked, kReadAll };
  struct Rules {
    // An item, trap, vehicle or sidekick, as the menu tells them: no rule holds it back but extra_locked.
    std::function<bool(const SkylanderInfo& sky)> extra;
    // One of those the run locks after all (run_items_locked), with the player's message. Not set: none.
    std::function<bool(const SkylanderInfo& sky, std::string& why)> extra_locked;
    // Locked in this run; `why` gets the player's message (left empty: nothing to say).
    std::function<Lock(const RealToy& toy, const SkylanderInfo& sky, std::string& why)> locked;
    // Out of health until the level ends.
    std::function<bool(const SkylanderInfo& sky, std::string& why)> rests;
    // Whose Skylander the toy will be (PlayerOfToy). `taken`: players who have, or are about to get, a toy the gate let in.
    std::function<uint32_t(const SkylanderInfo& sky, const std::vector<ToyTaken>& taken)> player;
    // Who asked for this toy (portal/figure_wish.h), also after it stood there refused: it is theirs, and comes in although
    // they have another Skylander on, which goes off for it. Not set, or nullopt: `player` says whose it is.
    std::function<std::optional<uint32_t>(const RealToy& toy, const SkylanderInfo& sky)> asked;
    // The player has another Skylander on (the other half of a Swapper isn't one) or a menu is open.
    std::function<bool(uint32_t player, const SkylanderInfo& sky)> busy;
    // The player's team for this level has no room for a Skylander led by `lead`.
    std::function<bool(uint32_t player, const SkylanderInfo& lead, std::string& why)> team_full;
    // A Skylander led by `lead` comes in: one of the player's team.
    std::function<void(uint32_t player, const SkylanderInfo& lead)> joined;
    std::function<void(const SkylanderInfo& sky, const std::string& why)> say;
  };

  explicit ToyGate(Rules rules) : rules_(std::move(rules)) {}

  // The answer for each toy that is ready. `toys`: every toy standing there now.
  std::vector<ToyVerdict> Judge(const std::vector<RealToy>& toys, Clock::time_point now);

  // Whose a toy let in is (its data's first four bytes, RealPortalBridge::UidOf), if the gate said so.
  std::optional<uint32_t> PlayerOf(uint32_t uid) const;

  // A lone Swapper half the team has no room for: said only once it has stood there this long. The other half, on its way,
  // may lead a Skylander that is in the team.
  static constexpr std::chrono::milliseconds kHalfWait{2000};

 private:
  struct Seen {
    Clock::time_point since{};
    uint64_t partner = 0;            // the placing of the other half, 0 for none
    uint32_t uid = 0;
    std::optional<uint32_t> player;  // whose it is, from the first time it was judged
    bool admitted = false;
    Clock::time_point admitted_at{};
    bool refused = false;            // was kept out in this placing
    bool told = false;
    std::string why;                 // what was told
  };
  struct Member {
    const RealToy* toy = nullptr;
    const SkylanderInfo* sky = nullptr;
    Seen* seen = nullptr;
    ToyAnswer answer = ToyAnswer::kOut;
    bool as_before = false;  // no answer this time
  };

  void Pair(std::vector<Member>& halves);
  // One Skylander: a toy, or a Swapper's two halves with the top first.
  void JudgeOne(std::vector<Member*>& members, std::vector<ToyTaken>& taken, Clock::time_point now);
  // Once for each placing, and a Swapper's two halves are told the same thing once.
  void Tell(const std::vector<Member*>& members, Member& member, const std::string& why);

  Rules rules_;
  std::map<uint64_t, Seen> seen_;  // by placing
};

}  // namespace skylanders::portal
