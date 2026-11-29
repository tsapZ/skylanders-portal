// The network pad: a co-op guest's controller as one more controller of the game.
//
// Online co-op (the separate co-op add-on, private repository SkylandersCoop for now) streams the
// host's game to a guest and sends the guest's pad back. The add-on on the host writes the newest
// pad state into a small shared memory block; this driver reads it, so the game sees one more
// controller while a guest is connected: player 2 from the start (the player menu, L3 + R3, can still
// move it), mute until the game first has a player in a level (portal_menu_input.cpp GuestMuted, so a
// guest pressing at the title doesn't become player 1). No driver install, no change in the games: every game gets it
// through CreatePortalMenuInputSystem. Without the add-on the block isn't there and nothing shows.
//
// The block's layout is NetworkPadBlock below, the same in SkylandersCoop src/input/network_pad_block.h.

#pragma once

#include <cstdint>
#include <memory>

namespace rex::input {
class InputDriver;
}  // namespace rex::input

namespace skylanders {

// "Local\SkylandersNetworkPad": created and written by the co-op add-on, read here.
inline constexpr wchar_t kNetworkPadBlockName[] = L"Local\\SkylandersNetworkPad";
inline constexpr uint32_t kNetworkPadMagic = 0x534B4E50;  // "SKNP"
inline constexpr uint32_t kNetworkPadVersion = 1;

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

// The driver, or nullptr where there is none (only Windows for now) or coop_network_pad is off.
std::unique_ptr<rex::input::InputDriver> CreateNetworkPadDriver();

}  // namespace skylanders
