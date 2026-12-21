// The network pad: a co-op guest's controller as one more controller of the game.
//
// Online co-op (the separate co-op add-on, private repository SkylandersCoop for now) streams the
// host's game to guests and sends each guest's pad back. The add-on on the host writes each guest's newest
// pad state into a small shared memory block, one per guest slot; this driver reads them, so the game sees one more
// controller per connected guest: slot 0's guest is player 2 from the start, slot 1's player 3, slot 2's player 4 (the
// player menu, L3 + R3, can still move them), mute until the game first has a player in a level
// (portal_menu_input.cpp GuestMuted, so a guest pressing at the title doesn't become player 1). No driver install, no
// change in the games: every game gets it through CreatePortalMenuInputSystem. Without the add-on no block is there and
// nothing shows. A game with two players ignores the controllers of players 3 and 4.
//
// The blocks' layout and names: portal/network_pad_block.h (the same in SkylandersCoop src/input/network_pad_block.h).

#pragma once

#include <cstdint>
#include <memory>

#include "portal/network_pad_block.h"

namespace rex::input {
class InputDriver;
}  // namespace rex::input

namespace skylanders {

// The driver, or nullptr where there is none (only Windows for now) or coop_network_pad is off.
std::unique_ptr<rex::input::InputDriver> CreateNetworkPadDriver();

// The game asks `user` for a Skylander: true when that is a co-op guest who is gone, and the pad presses `button`, the
// game's "leave the game" on that screen, for it (NetworkPadGuests). False when somebody can answer; should that be a
// guest who goes before the game stops asking, the presses start then. Any thread.
bool LeaveForGoneGuest(uint32_t user, uint16_t button);
// The game stopped asking: no more presses. Any thread.
void EndGuestLeave();

// `user` was a co-op guest who is gone now, and nobody else plays as that player. For what a game does itself for its
// players (Spyro's Adventure's players 3 and 4 leave through its own hook). Any thread.
bool CoopGuestGone(uint32_t user);
// The device (its id) is the pad of a guest who is gone. Takes no lock.
bool GuestPadGone(uint32_t device);

// How many online co-op guests are connected right now (0 without the add-on). Takes no lock; any thread.
int CoopGuestsHere();

// Whether a co-op add-on's block was found since the start: this game is, or was, hosted for a guest. Any thread.
bool NetworkPadAddonSeen();

}  // namespace skylanders
