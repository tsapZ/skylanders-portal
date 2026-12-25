#pragma once
// The shop of a run as a character in the hub (Core of Light #284), behind run_seller, off by default. One interface for all
// six games; the rules are portal/run_seller.h (who has the shop, when he is made) and run_logic.h (his wares, his theme).
//
// What a game does, all on its own thread:
// - in every frame of its update, SellerFrame with what it sees; when the answer says `make`, it makes the character;
// - on a press of the seller's button, SellerTalkedTo; when the answer says `open`, it opens its shop page for that player
//   (run_shop.h, OpenShopPage), which says SellerUsed while it is used and SellerClosed when it closes (any thread).
// The seller stays when run_seller is switched off in the hub; he is gone on the next visit.
//
// Two linked copies of a game (rexglue's guest_turns_link): the first two come from the game itself, so both copies have them
// in the same frame; the page is one PC's own, so its words go through the link. Not solved yet: each PC has its own run file,
// so both only agree on who has the shop, not on the wares and the coins.

#include <cstdint>

#include "portal/figure_info.h"
#include "portal/run_seller.h"
#include "portal_rex/run_rules.h"

namespace skylanders::run {

struct SellerSight {
  bool in_hub = false;       // in the hub, loaded
  bool calm = false;         // no cutscene: he can be made now
  bool there = false;        // the character the game made is in the hub
  bool gone = false;         // the last one made isn't in the game any more (a hub that still loads cleans up): made again
  bool may_open = false;     // no other talk, menu or cutscene: the shop may open now
  bool cutscene = false;     // one runs: an open shop closes
  uint32_t players = 0;      // bit n: player n + 1 is in the game with a Skylander that stands
};
struct SellerOrders {
  bool make = false;  // once per visit to the hub
  // The theme, for a game with a character for it; kNone: none yet, or two linked copies (their themes may differ).
  portal::Element element = portal::Element::kNone;
};
SellerOrders SellerFrame(const SellerSight& sight);

// `player` (0-3) pressed the seller's button.
portal::run::SellerAnswer SellerTalkedTo(uint32_t player);

// Whether `player` still has the shop for this visit; the page closes when not. Any thread.
bool SellerHolds(uint32_t player, uint32_t visit);

// The shop page of `visit` (SellerAnswer) closed / was used just now. Any thread.
void SellerClosed(uint32_t player, uint32_t visit);
void SellerUsed(uint32_t player, uint32_t visit);

}  // namespace skylanders::run
