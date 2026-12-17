// network_pad_block: the co-op add-on's pad blocks, one per guest slot (portal/network_pad_block.h): their names, the
// player each slot plays as, and when a block counts as a connected guest.

#include <cstddef>
#include <cstring>
#include <cwchar>

#include "portal/network_pad_block.h"
#include "portal/player_columns.h"
#include "test_util.h"

using namespace skylanders;

namespace {

// What the add-on's writer leaves in a block (SkylandersCoop src/input/network_pad_block.h).
NetworkPadBlock Written(uint64_t heartbeat_ms) {
  NetworkPadBlock block{};
  block.magic = kNetworkPadMagic;
  block.version = kNetworkPadVersion;
  block.sequence = 2;
  block.connected = 1;
  block.heartbeat_ms = heartbeat_ms;
  return block;
}

}  // namespace

// The add-on's copy has the same layout: a field moved on one side only would read another field.
static_assert(sizeof(NetworkPadBlock) == 48, "NetworkPadBlock changed: change SkylandersCoop's copy too");
static_assert(offsetof(NetworkPadBlock, heartbeat_ms) == 16 && offsetof(NetworkPadBlock, buttons) == 24 &&
                  offsetof(NetworkPadBlock, rumble_left) == 36 && offsetof(NetworkPadBlock, rumble_sequence) == 40,
              "NetworkPadBlock changed: change SkylandersCoop's copy too");

int main() {
  // A guest who is gone leaves the game: after a moment the button, held shortly, a few times, then the pad is gone.
  {
    NetworkPadLeave leave{};
    CHECK(!leave.Active(5000));
    CHECK(leave.Buttons(5000) == 0);
    leave = {10000, 0x0080};
    CHECK(leave.Active(10000));
    CHECK(leave.Buttons(10000) == 0);
    int presses = 0;
    uint16_t before = 0;
    for (uint64_t ms = 10000; ms < 20000; ms += 10) {
      const uint16_t now = leave.Buttons(ms);
      if (now && !before) ++presses;
      CHECK(!now || leave.Active(ms));
      before = now;
    }
    CHECK(presses == int(NetworkPadLeave::kPresses));
    CHECK(!leave.Active(20000));
  }

  // Slot 0 keeps the first version's name: an add-on with one guest works unchanged.
  CHECK(std::wcscmp(kNetworkPadBlockName, L"Local\\SkylandersNetworkPad") == 0);
  CHECK(kNetworkPadBlockNames[0] == kNetworkPadBlockName);
  // Every slot has its own block.
  for (int a = 0; a < kNetworkPadSlots; ++a) {
    for (int b = a + 1; b < kNetworkPadSlots; ++b) CHECK(std::wcscmp(kNetworkPadBlockNames[a], kNetworkPadBlockNames[b]) != 0);
  }

  // The first guest is player 2, the others 3 and 4; the host stays player 1. Players 3 and 4 are guest users 3 and
  // 2 (Spyro's Adventure's extra players), so the player menu's columns must put slot N in player N+2's column.
  CHECK(NetworkPadSlotPlayer(0) == 1);
  CHECK(NetworkPadSlotPlayer(1) == 3);
  CHECK(NetworkPadSlotPlayer(2) == 2);
  // The other way (a guest menu finds its figures block by its home player): every slot round trips, player 1 has none.
  for (int slot = 0; slot < kNetworkPadSlots; ++slot) CHECK(NetworkPadSlotOfUser(NetworkPadSlotPlayer(slot)) == slot);
  CHECK(NetworkPadSlotOfUser(0) == -1);
  CHECK(NetworkPadSlotOfUser(4) == -1);
  static_assert(NetworkPadSlotOfUser(3) == 1, "usable at compile time");
  portal::PlayerColumns four{2};
  for (int slot = 0; slot < kNetworkPadSlots; ++slot) CHECK(four.ColumnOf(NetworkPadSlotPlayer(slot)) == uint32_t(slot) + 1);
  // Three players (one extra): slot 2's guest has no player and sits in "Not playing".
  portal::PlayerColumns three{1};
  CHECK(three.ColumnOf(NetworkPadSlotPlayer(1)) == 2);
  CHECK(three.ColumnOf(NetworkPadSlotPlayer(2)) == three.Players());
  // Two players: the second and third guests don't play.
  portal::PlayerColumns two{0};
  CHECK(two.ColumnOf(NetworkPadSlotPlayer(0)) == 1);
  CHECK(two.ColumnOf(NetworkPadSlotPlayer(1)) == two.Players());
  CHECK(two.ColumnOf(NetworkPadSlotPlayer(2)) == two.Players());

  // Connected: the add-on's magic and version, its connected flag, a heartbeat younger than a second.
  const uint64_t now = 100000;
  CHECK(NetworkPadConnected(Written(now), now));
  CHECK(NetworkPadConnected(Written(now - 999), now));
  CHECK(!NetworkPadConnected(Written(now - 1000), now));
  CHECK(!NetworkPadConnected(Written(0), now));
  // A heartbeat written after the time was read (the reader's clock behind the writer's) is fresh, not 49 days old.
  CHECK(NetworkPadConnected(Written(now + 5), now));

  NetworkPadBlock block = Written(now);
  block.connected = 0;  // the guest left; the add-on keeps writing the heartbeat
  CHECK(!NetworkPadConnected(block, now));
  block = Written(now);
  block.version = kNetworkPadVersion + 1;  // a newer add-on's layout: not read as this one
  CHECK(!NetworkPadConnected(block, now));
  block = Written(now);
  block.magic = 0;  // a block nobody wrote yet
  CHECK(!NetworkPadConnected(block, now));
  NetworkPadBlock zero;
  std::memset(&zero, 0, sizeof(zero));
  CHECK(!NetworkPadConnected(zero, now));

  // A quiet line lets go of the sticks and buttons before the pad counts as gone; five missed writes, not one.
  static_assert(kNetworkPadQuietMs < kNetworkPadStaleMs);
  CHECK(!NetworkPadQuiet(Written(now), now));
  CHECK(!NetworkPadQuiet(Written(now - 100), now));
  CHECK(!NetworkPadQuiet(Written(now - kNetworkPadQuietMs + 1), now));
  CHECK(NetworkPadQuiet(Written(now - kNetworkPadQuietMs), now));
  CHECK(!NetworkPadQuiet(Written(now + 5), now));
  block = Written(now - kNetworkPadQuietMs);
  CHECK(NetworkPadConnected(block, now));
  block.buttons = 0x1000;
  block.left_trigger = 200;
  block.right_trigger = 10;
  block.thumb_lx = 32767;
  block.thumb_ly = -32768;
  block.thumb_rx = 1;
  block.thumb_ry = -1;
  block.rumble_left = 5;
  ReleaseNetworkPad(block);
  CHECK(block.buttons == 0 && block.left_trigger == 0 && block.right_trigger == 0);
  CHECK(block.thumb_lx == 0 && block.thumb_ly == 0 && block.thumb_rx == 0 && block.thumb_ry == 0);
  CHECK(block.rumble_left == 5 && block.connected == 1);  // the game's side and the connection stay

  return Finish("network_pad");
}
