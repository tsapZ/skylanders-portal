// gone_pads: a controller that comes back gets its choice again, and nobody ever loses theirs by it.

#include "portal/gone_pads.h"
#include "test_util.h"

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

using namespace skylanders::portal;

namespace {

const std::string kSony = "030000004c050000e60c000000006800", kXbox = "030000005e040000120b000011016800";
const PadChoice kNone{}, kAside{2, true}, kOne{0, false}, kTwo{1, false};
using Users = std::vector<uint32_t>;

}  // namespace

int main() {
  // One that drops out for a moment gets what was chosen for it, also in another connection place.
  {
    GonePads gone;
    gone.Gone(kSony, 1, kAside, 1000);
    CHECK(gone.Back(kSony, 1, 5000, Users{0}) == kAside);
    CHECK(!gone.Back(kSony, 1, 5000, Users{0}));  // once
    gone.Gone(kSony, 0, kTwo, 1000);
    CHECK(gone.Back(kSony, 2, 500000, Users{0}) == kTwo);
    gone.Gone(kSony, 1, kOne, 1000);
    CHECK(gone.Back(kSony, 1, 5000, Users{1}) == kOne);
    gone.Gone(kSony, 1, kAside, 1000);
    CHECK(!gone.Back(kXbox, 1, 5000, Users{0}));  // another model
  }
  // "Not playing": never as the only one, never without a player 1, not after a long time.
  for (const Users& taken : {Users{}, Users{1}, Users{1, 3}}) {
    GonePads gone;
    gone.Gone(kSony, 1, kAside, 1000);
    CHECK(!gone.Back(kSony, 1, 5000, taken));
  }
  {
    GonePads gone;
    gone.Gone(kSony, 1, kAside, 1000);
    CHECK(!gone.Back(kSony, 1, 1001 + GonePads::kAsideFor, Users{0}));  // a friend's by now
  }
  // Two of one model gone at once, one of them not playing: whichever comes first, none comes back silent.
  for (const bool aside_first : {false, true}) {
    for (const uint32_t place : {0u, 1u, 2u}) {
      GonePads gone;
      gone.Gone(kSony, aside_first ? 2 : 1, aside_first ? kAside : kNone, 1000);
      gone.Gone(kSony, aside_first ? 1 : 2, aside_first ? kNone : kAside, 1000);
      CHECK(!gone.Back(kSony, place, 2000, Users{0}));
      CHECK(!gone.Back(kSony, 1, 3000, Users{0, 1}));
    }
  }
  // The same two, one of each model: no mix-up.
  {
    GonePads gone;
    gone.Gone(kSony, 1, kNone, 1000);
    gone.Gone(kXbox, 2, kAside, 1000);
    CHECK(!gone.Back(kSony, 1, 2000, Users{0}));
    CHECK(gone.Back(kXbox, 2, 2000, Users{0, 1}) == kAside);
  }
  // A player's place isn't taken from somebody else, and player 1's comes first.
  {
    GonePads gone;
    gone.Gone(kSony, 0, kTwo, 1000);
    CHECK(!gone.Back(kSony, 0, 2000, Users{0, 1}));
    gone.Gone(kSony, 0, kTwo, 1000);
    CHECK(!gone.Back(kSony, 0, 2000, Users{}));  // nobody is player 1: its slot (0) makes it player 1
    gone.Gone(kSony, 1, kOne, 1000);
    CHECK(!gone.Back(kSony, 1, 2000, Users{0}));
  }
  // Two people with the same model, swapped by hand, both batteries empty: whoever comes back first is player 1, the
  // other player 2, in both orders.
  for (const uint32_t first : {0u, 1u}) {
    GonePads gone;
    gone.Gone(kSony, first, first ? kOne : kTwo, 1000);
    gone.Gone(kSony, 1 - first, first ? kTwo : kOne, 1000);
    const auto a = gone.Back(kSony, 0, 2000, Users{});
    const uint32_t user_a = a && a->user ? *a->user : 0;
    CHECK(user_a == 0);
    const auto b = gone.Back(kSony, 1, 3000, Users{user_a});
    const uint32_t user_b = b && b->user ? *b->user : 1;
    CHECK(user_b == 1 && !(b && b->not_playing));
  }
  // It doesn't grow without end.
  {
    GonePads gone;
    gone.Gone(kXbox, 1, kAside, 1000);
    for (int i = 0; i < 100; ++i) gone.Gone(kSony, 1, kNone, 1000);
    CHECK(!gone.Back(kXbox, 1, 2000, Users{0}));
  }

  // A new one's place.
  using Pads = std::vector<PlayingPad>;
  CHECK(!UserForNewPad(0, Pads{}));
  CHECK(!UserForNewPad(1, Pads{{0, 0, false}}));
  CHECK(!UserForNewPad(0, Pads{{1, 1, false}}));
  // Two people, the second pressed first and is player 1 (its slot is player 2's). The first one's drops out and is back:
  // player 2 again, not player 1 a second time.
  CHECK(UserForNewPad(0, Pads{{0, 1, true}}) == 1u);
  // The one that is player 1 drops out and is back, the other one sits on its slot: player 1 again.
  CHECK(UserForNewPad(1, Pads{{1, 0, false}}) == 0u);
  // Put on player 1 by hand beside another one: both stay there.
  CHECK(!UserForNewPad(0, Pads{{0, 1, false}}));
  // No free place to go to: its slot.
  CHECK(!UserForNewPad(0, Pads{{0, 1, true}, {1, 2, false}}));

  return Finish("gone_pads");
}
