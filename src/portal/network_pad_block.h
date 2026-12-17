// The co-op add-on's pad blocks: their layout, their names per guest slot, and when a block counts as a connected
// guest. portal_rex/network_pad.cpp reads them as controllers; this part has no Windows or rex in it, so its rules
// are unit-tested (tests/network_pad_test.cpp).
//
// The add-on's copy is SkylandersCoop src/input/network_pad_block.h: keep the two the same. More than one guest
// (SkylandersCoop docs/multi-guest-plan.md, 2026-12-14): one block per guest slot. Slot 0 keeps the first version's
// name, so an add-on with one guest works with this lib unchanged.

#pragma once

#include <cstdint>

namespace skylanders {

inline constexpr int kNetworkPadSlots = 3;
// The network pads' input devices, one per slot (portal_rex/network_pad.cpp: "NPAD", "NPA2", "NPA3"); the
// figures code asks the player menu which player a guest's pad plays as now.
inline constexpr uint32_t kNetworkPadDeviceIds[kNetworkPadSlots] = {0x4E504144, 0x4E504132, 0x4E504133};
inline constexpr const wchar_t* kNetworkPadBlockNames[kNetworkPadSlots] = {
    L"Local\\SkylandersNetworkPad", L"Local\\SkylandersNetworkPad2", L"Local\\SkylandersNetworkPad3"};
// Slot 0's name (the first version's only block).
inline constexpr const wchar_t* kNetworkPadBlockName = kNetworkPadBlockNames[0];
inline constexpr uint32_t kNetworkPadMagic = 0x534B4E50;  // "SKNP"
inline constexpr uint32_t kNetworkPadVersion = 1;
// The add-on writes on every change of the guest's pad and at least every 50 ms; a block older than this means the
// guest (or the add-on) is gone.
inline constexpr uint64_t kNetworkPadStaleMs = 1000;
// Quiet for this long (five missed writes), and the guest's sticks and buttons count as let go: a guest whose line
// dropped with the stick pushed ran on until the pad was gone, about 6 m (2026-12-17).
inline constexpr uint64_t kNetworkPadQuietMs = 250;

// The pad fields are XINPUT_GAMEPAD's. `sequence` is odd while the writer writes (a reader copies
// the block and keeps the copy only when the sequence was even and the same before and after).
// The game's rumble goes the other way, for the add-on to send to the guest.
struct NetworkPadBlock {
  uint32_t magic;
  uint32_t version;
  uint32_t sequence;
  uint32_t connected;      // 1 while a guest is connected
  uint64_t heartbeat_ms;   // GetTickCount64() at the last write; stale after a second
  uint16_t buttons;
  uint8_t left_trigger;
  uint8_t right_trigger;
  int16_t thumb_lx;
  int16_t thumb_ly;
  int16_t thumb_rx;
  int16_t thumb_ry;
  uint16_t rumble_left;    // written by the game
  uint16_t rumble_right;
  uint32_t rumble_sequence;
};

// The guest user (controller index the game reads) a slot's guest plays as: slot 0 is player 2 (user 1), slot 1
// player 3, slot 2 player 4. Spyro's Adventure's player 3 reads user 3 and player 4 user 2 (portal/player_columns.h),
// so slots 1 and 2 are users 3 and 2; in the games with two players both land in "Not playing".
inline constexpr uint32_t NetworkPadSlotPlayer(int slot) {
  constexpr uint32_t kSlotUser[kNetworkPadSlots] = {1, 3, 2};
  return slot >= 0 && slot < kNetworkPadSlots ? kSlotUser[slot] : 1;
}

// The guest slot whose pad plays as `user` when nobody moved it (NetworkPadSlotPlayer the other way), -1 for
// none: a guest's portal menu finds its own figures block by it (portal_rex/network_figures.cpp).
inline constexpr int NetworkPadSlotOfUser(uint32_t user) {
  for (int slot = 0; slot < kNetworkPadSlots; ++slot) {
    if (NetworkPadSlotPlayer(slot) == user) return slot;
  }
  return -1;
}

// Whether a clean copy of a block is a connected guest: the add-on's magic and version, its connected flag, and a
// heartbeat younger than kNetworkPadStaleMs. `now_ms` is read after the copy: a heartbeat written after an earlier
// read is ahead of it and counts as fresh (else now - heartbeat wraps round).
inline bool NetworkPadConnected(const NetworkPadBlock& block, uint64_t now_ms) {
  const bool fresh = block.heartbeat_ms >= now_ms || now_ms - block.heartbeat_ms < kNetworkPadStaleMs;
  return block.magic == kNetworkPadMagic && block.version == kNetworkPadVersion && block.connected == 1 && fresh;
}

// Whether a connected guest has been quiet for kNetworkPadQuietMs; `now_ms` as above.
inline bool NetworkPadQuiet(const NetworkPadBlock& block, uint64_t now_ms) {
  return block.heartbeat_ms < now_ms && now_ms - block.heartbeat_ms >= kNetworkPadQuietMs;
}

// The game's own "leave the game" for guests who are gone. Once a guest's figure is off, the game stops and asks this
// player for a Skylander until one is there or the player leaves with a button, and nobody is left to press it (a lobby
// test, 2026-12-17: a friend sent home had been the game's player 2, and the other three stood still). So the guest's
// pad, which stays there with nothing held (portal_rex/network_pad.cpp), presses that button every now and then, for as
// long as the game asks and the guest is gone: a guest may go after the game asked, and while a menu is open the game
// sees no press (code review 2026-12-17).
struct NetworkPadGuests {
  static constexpr uint64_t kFirstMs = 400, kHeldMs = 150, kEveryMs = 1500;
  struct Slot {
    bool here = false;
    bool was_here = false;
    uint64_t changed_ms = 0;
  };
  Slot slots[kNetworkPadSlots];
  uint32_t asked = 0;  // the slots (bits) that play as the player the game asks; 0: it asks none of them
  uint16_t button = 0;
  uint64_t asked_ms = 0;

  bool Gone(int slot) const { return slots[slot].was_here && !slots[slot].here; }
  // The slot's guest is there, or not; true when that is new.
  bool SetHere(int slot, bool here, uint64_t now_ms) {
    Slot& s = slots[slot];
    if (s.here == here) return false;
    s.here = here;
    s.was_here = true;
    s.changed_ms = now_ms;
    return true;
  }
  // Nobody of the asked slots is there, and one of them had a guest.
  bool NobodyAnswers() const {
    bool gone = false;
    for (int slot = 0; slot < kNetworkPadSlots; ++slot) {
      if (!((asked >> slot) & 1u)) continue;
      if (slots[slot].here) return false;
      gone = gone || slots[slot].was_here;
    }
    return gone;
  }
  // The game asks the player these slots play as, who leaves with `leave_button`; true when nobody answers.
  bool Ask(uint32_t asked_slots, uint16_t leave_button, uint64_t now_ms) {
    asked = asked_slots;
    button = leave_button;
    asked_ms = now_ms;
    return NobodyAnswers();
  }
  void EndAsk() { asked = 0; }
  // What the slot's pad holds at `now_ms` for a guest who is gone.
  uint16_t Buttons(int slot, uint64_t now_ms) const {
    if (!((asked >> slot) & 1u) || !Gone(slot) || !NobodyAnswers()) return 0;
    const uint64_t since = asked_ms > slots[slot].changed_ms ? asked_ms : slots[slot].changed_ms;
    if (now_ms < since + kFirstMs) return 0;
    return (now_ms - since - kFirstMs) % kEveryMs < kHeldMs ? button : uint16_t(0);
  }
};

// The block's pad with nothing held.
inline void ReleaseNetworkPad(NetworkPadBlock& block) {
  block.buttons = 0;
  block.left_trigger = block.right_trigger = 0;
  block.thumb_lx = block.thumb_ly = block.thumb_rx = block.thumb_ry = 0;
}

}  // namespace skylanders
