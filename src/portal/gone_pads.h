#pragma once

// What the player chose for a controller on the players page, for when it drops out and comes back (an empty battery, a bad
// Bluetooth connection): it is a new device then. Two controllers of one model can't be told apart, and the connection
// order doesn't help: whichever comes back first gets the lowest free place. So a choice is only given back when it can't
// take anything away from anybody:
//   - "Not playing" only within kAsideFor, when no other controller of that model is gone with another choice, and while
//     another controller plays as player 1. Else a second person could sit there with a controller that does nothing.
//   - A player's place only while nobody else has it, and any but player 1's only while somebody plays as player 1.
// Without its choice a controller plays from its connection slot, as a new one does.
//
// No SDL and no game here, so it is unit-tested (tests/gone_pads_test.cpp). Not thread-safe: the caller locks.

#include <cstdint>
#include <optional>
#include <span>
#include <string>
#include <vector>

namespace skylanders::portal {

struct PadChoice {
  std::optional<uint32_t> user;  // the guest user it was put on by hand
  bool not_playing = false;
  bool operator==(const PadChoice&) const = default;
};

class GonePads {
 public:
  static constexpr int64_t kAsideFor = 60000;  // ms

  // Controller `model` (SDL's GUID) in connection place `order` went away. Every one is noted, also without a choice: two
  // of one model that are gone at once must not be mixed up.
  void Gone(const std::string& model, uint32_t order, const PadChoice& choice, int64_t now);

  // One of `model` connected in place `order`. `taken`: the guest users the other connected controllers play as. Returns
  // what it gets back, nothing for its slot.
  std::optional<PadChoice> Back(const std::string& model, uint32_t order, int64_t now, std::span<const uint32_t> taken);

 private:
  struct Pad {
    std::string model;
    uint32_t order = 0;
    PadChoice choice;
    int64_t gone_at = 0;
  };
  std::vector<Pad> pads_;  // the oldest first
};

// Which guest user a controller that just connected plays as. `slot_user` is its slot's; `others` are the other
// connected ones that play. It moves only where two would end up as one player: onto player 1's place when that is
// free, or, when the first press made the controller on `slot_user` that player (FirstPadIsPlayerOne), into the place
// that one left. nullopt: its slot is right.
struct PlayingPad {
  uint32_t user = 0;
  uint32_t slot_user = 0;       // where its own slot would put it
  bool by_first_press = false;  // it isn't there by anybody's choice
};
std::optional<uint32_t> UserForNewPad(uint32_t slot_user, std::span<const PlayingPad> others);

}  // namespace skylanders::portal
