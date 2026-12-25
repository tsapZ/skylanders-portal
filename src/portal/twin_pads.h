#pragma once

// One controller that Windows shows twice: a DualSense on the cable and on Bluetooth at once (SDL drops the second entry
// only when it can read the same serial number from both), or a program that shows a copy of it (DSX and others). Every
// press then counts for two players, and player 2 joins by player 1's button. When SDL missed it there is no id to tell
// by, so this goes by what the pads do: two entries whose buttons go down and up together, press after press, are one
// controller.
//
// Two people must never lose a player by it:
//   - A press counts only when both pads press and release the same buttons within kTogether of each other, and one that
//     only one of them made starts the count again. So a pad nobody touches never becomes a copy.
//   - Nor does one count that fell into a long frame (kLongFrame): two people's presses look like one there.
//   - Four such presses in a row with two different buttons (or seven of one). Once the two were clearly apart, a button
//     or a stick held on one alone, it takes ten with three different ones.
//   - A pad left out comes back as soon as it does something of its own: a button the other one didn't press, after
//     kOwnPress, or a stick or trigger held elsewhere, after kStickApart.
//
// No SDL and no game here, so it is unit-tested (tests/twin_pads_test.cpp). Not thread-safe: the caller locks.

#include <array>
#include <cstdint>
#include <map>
#include <span>
#include <string>
#include <utility>

namespace skylanders::portal {

class TwinPads {
 public:
  // A pad's raw state: XInput button bits, sticks -32768..32767, triggers 0..255.
  struct State {
    uint16_t buttons = 0;
    int16_t lx = 0, ly = 0, rx = 0, ry = 0;
    uint8_t lt = 0, rt = 0;
  };

  // Milliseconds. The pads are read once a frame (33 ms at 30 FPS), so a copy a few ms late shows up a frame late.
  static constexpr int64_t kTogether = 60;     // buttons different for no longer than this: one press
  static constexpr int64_t kLongFrame = 50;    // more than this between two reads of a pad: too long to tell
  static constexpr int64_t kApart = 120;       // buttons different for longer: two controllers
  static constexpr int64_t kOwnPress = 120;    // a press of a left out pad's own brings it back after this
  static constexpr int64_t kLatePress = 300;   // unless the other pad pressed that button up to this long before
  static constexpr int64_t kStickApart = 300;  // sticks or triggers half a way or more apart for longer
  static constexpr int64_t kStale = 250;       // a pad not read for so long: nothing is concluded from the gap

  // Pad `id` was read at `now` (any steady clock). True when it found two pads to be one, or a left out pad to be one of
  // its own: then Settle has to be called.
  bool Read(uint64_t id, const State& state, int64_t now);

  // Decides who is left out: of pads that are one controller the first in `ranked` stays. All connected pads, the ones
  // to keep first.
  void Settle(std::span<const uint64_t> ranked);
  // The pad this one is a copy of, by the last Settle; 0 for a pad that plays.
  uint64_t CopyOf(uint64_t id) const;
  bool AnyLeftOut() const;

  // The pads there are now; what was known about the others is forgotten (ids are never used again).
  void Connected(std::span<const uint64_t> ids);
  void Clear();

 private:
  struct Pad {
    State state;
    int64_t read_at = 0;
    std::array<int64_t, 16> pressed_at{};  // only for the buttons in `ever_pressed`
    uint16_t ever_pressed = 0;
    uint64_t copy_of = 0;
  };
  struct Pair {
    bool same = false;
    bool apart_before = false;  // the two were clearly two controllers once: more presses are asked for
    bool unsure = false;        // different when the watching started: the next time they agree counts for nothing
    bool long_frame = false;    // one since all buttons were up on both
    int64_t differ_since = -1;  // buttons; -1 while they are the same
    int64_t longest = 0;        // the longest difference since all buttons were up on both
    int64_t stick_since = -1;   // sticks or triggers far apart
    uint32_t matches = 0;       // presses in a row both made
    uint16_t match_buttons = 0;  // which ones
    std::array<uint8_t, 16> presses[2]{};  // since all buttons were up on both: the first pad's, the second's
    uint16_t own = 0;                      // buttons only the left out pad pressed so far, and when
    std::array<int64_t, 16> own_at{};
  };
  using Key = std::pair<uint64_t, uint64_t>;  // the smaller id first

  static void StartAgain(Pair& pair, bool different);
  static bool SticksApart(Pair& pair, const Pad& first, const Pad& second, int64_t now);
  // True when the two are one controller by now.
  static bool Watch(Pair& pair, const Pad& first, const Pad& second, int64_t now);
  // True when the left out pad did something of its own; `fresh`: the buttons it just pressed.
  static bool OwnInput(Pair& pair, const Pad& left_out, uint16_t fresh, const Pad& kept, int64_t now);

  std::map<uint64_t, Pad> pads_;
  std::map<Key, Pair> pairs_;
};

// Which connection slot (0 = first) each controller plays from. A left out one doesn't take a player: the ones after it
// move up, as if it weren't there. But a controller already in play keeps its slot, whatever comes or goes: the game has
// its player on it.
struct PadPlace {
  uint32_t order = 0;     // connection order
  uint32_t slot = 0;      // in: where it was (for `in_play`); out: where it is
  bool left_out = false;  // its slot is its order, and nobody makes room for it
  bool in_play = false;
};
void PlacePads(std::span<PadPlace> pads);  // in connection order

// "054C:0CE6, Bluetooth" from the text of SDL's joystick GUID (bus, vendor, product; it has no serial number). "XInput"
// and "Raw Input" instead of the bus for the drivers that don't know it, "no USB id" without a vendor.
std::string PadIdText(const std::string& guid);

}  // namespace skylanders::portal
