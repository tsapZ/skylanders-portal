// A co-op guest's own figure on the host's game (network_figures.h).

#include "portal_rex/network_figures.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstring>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/figure_file.h"
#include "portal/network_figures.h"
#include "portal/network_pad_block.h"
#include "portal/software/software_portal.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/player_menu.h"
#include "portal_rex/portal_rex.h"

#if REX_PLATFORM_WIN32
#include <windows.h>
#endif

REXCVAR_DEFINE_BOOL(coop_network_figures, true, "Input",
                    "A co-op guest's own figure, from the co-op add-on, on the portal as one more "
                    "figure; its progress goes back to the guest's file (nothing shows without the add-on)");

namespace skylanders {
namespace {

#if REX_PLATFORM_WIN32

// One block per guest slot (network_figures.h); slot 0's name is the one a single guest always had.
constexpr const wchar_t* kBlockNames[kNetworkPadSlots] = {
    L"Local\\SkylandersNetworkFigures", L"Local\\SkylandersNetworkFigures2", L"Local\\SkylandersNetworkFigures3"};

// "the guest's" for slot 0 (the log as it always was), "guest 2's" and "guest 3's" after it.
std::string GuestName(int guest) { return guest == 0 ? "the guest's" : "guest " + std::to_string(guest + 1) + "'s"; }
constexpr auto kPollEvery = std::chrono::milliseconds(100);
constexpr int kOpenEveryPolls = 10;  // a missing block is looked for once a second
constexpr size_t kKeyBytes = 2 * portal::kBlockSize;  // blocks 0 and 1: the tag (SameFigure)
constexpr size_t kPutOnKept = 16;
using FigureKey = std::array<uint8_t, kKeyBytes>;

FigureKey KeyOf(const portal::FigureData& data) {
  FigureKey key;
  std::memcpy(key.data(), data.data(), kKeyBytes);
  return key;
}

// Kept for the whole process (never freed, like the portals): the write callback may come from the
// game's thread at any time, also while the process ends.
struct State {
  std::mutex mutex;
  portal::NetworkFiguresBlock* block = nullptr;  // set once by the thread
  std::optional<portal::FigureData> guest;       // the guest's figure while it is on, as written last
  // The menu's pick (PickNetworkFigure): for whom the figure that comes next goes on, and where.
  std::optional<uint32_t> pick_user;
  std::vector<int> pick_slots;
  int32_t picked = -1;  // the pick's list index, until its figure is on
  int32_t on = -1;      // the list index of the guest's figure on the portal (-1: none, or not from a pick)
  // The portal slot it went on (-1: none): two guests may play copies of one figure (the same tag), so writes and
  // take-offs look here first (code review 2026-12-14: the first guest with that tag got the other's progress).
  int portal_slot = -1;
  bool applying = false;              // a request is with the UI thread
  std::optional<uint32_t> applied;    // the last request applied
  std::optional<uint32_t> warned;     // the request "no free slot" was said for
  // The last figures the add-on put on, by tag: one the portal menu held while it went off is not put back
  // (IsGoneNetworkFigure).
  std::vector<FigureKey> put_on;
};
// One per guest slot.
State& GetState(int guest) {
  static State* states = new State[kNetworkPadSlots]();
  return states[guest];
}

portal::NetworkFiguresBlock* OpenBlock(int guest) {
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kBlockNames[guest]);
  if (!mapping) return nullptr;
  auto* view = static_cast<portal::NetworkFiguresBlock*>(
      MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, sizeof(portal::NetworkFiguresBlock)));
  if (!view) {
    CloseHandle(mapping);
    return nullptr;
  }
  // The mapping stays open for the whole process (the view keeps the block alive for the add-on's
  // next run too; it opens the same named block again).
  return view;
}

// The slot the guest's figure is on: the same figure (serial and type) without a source file.
int GuestSlot(portal::SoftwarePortal& software, const portal::FigureData& guest) {
  for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
    if (software.Source(slot)) continue;
    const std::optional<portal::FigureData> data = software.Figure(slot);
    if (data && portal::SameFigure(*data, guest)) return slot;
  }
  return -1;
}

// The player guest `guest`'s pad plays as now: the player menu may have moved it from its home (code review
// 2026-12-14); its home player while the pad isn't there.
uint32_t GuestPlayer(int guest) {
  const auto device = static_cast<rex::input::DeviceId>(kNetworkPadDeviceIds[guest]);
  return menu_input::IsDeviceGuest(device) ? menu_input::UserOf(device) : NetworkPadSlotPlayer(guest);
}

void ForgetPick(State& state) {
  state.picked = -1;
  state.pick_user.reset();
  state.pick_slots.clear();
}

// One request from the add-on, on the UI thread (the menu's players and their slots live there). False when it
// has to wait (no software portal yet, no free slot).
bool Apply(int guest, const portal::NetworkFigureRequest& request) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return false;
  State& state = GetState(guest);
  const std::string who = GuestName(guest);
  std::optional<portal::FigureData> old;
  std::optional<uint32_t> pick_user;
  std::vector<int> pick_slots;
  int32_t picked = -1;
  {
    std::lock_guard lock(state.mutex);
    old = state.guest;
    pick_user = state.pick_user;
    pick_slots = state.pick_slots;
    picked = state.picked;
  }
  if (old) {
    // Its own slot while that still holds it, else the first that does (the menu may have moved it); none when the
    // menu lifted it for a pick.
    int slot;
    {
      std::lock_guard lock(state.mutex);
      slot = state.portal_slot;
    }
    const std::optional<portal::FigureData> there = slot >= 0 ? software->Figure(slot) : std::nullopt;
    if (slot < 0 || software->Source(slot) || !there || !portal::SameFigure(*there, *old)) {
      slot = GuestSlot(*software, *old);
    }
    if (slot >= 0) TakeOffNetworkFigure(slot);
    std::lock_guard lock(state.mutex);
    state.guest.reset();
    state.on = -1;
    state.portal_slot = -1;
    REXLOG_INFO("Co-op: {} figure is off", who);
  }
  if (!request.present) return true;
  // Its card in the guest's list (the menu's "On the portal"), and whether it is the figure the menu picked: only
  // that one takes the pick's slots and ends the pick (code review 2026-12-14: any figure that came next took them
  // and the picked card's mark).
  const int32_t index = portal::FindGuestFigure(NetworkGuestFigures(guest), portal::ReadFigureId(request.figure),
                                                portal::ReadFigureVariant(request.figure), nullptr, picked);
  const bool from_pick = picked >= 0 && index == picked;
  {
    // Before it goes on: the game's first write may come at once.
    std::lock_guard lock(state.mutex);
    state.guest = request.figure;
  }
  // The guest's player: the one whose menu picked, else the one the guest's pad plays as now.
  const uint32_t user = pick_user ? *pick_user : GuestPlayer(guest);
  // No source file: the write callback hands its writes to NoteNetworkFigureWrite, nothing is saved here.
  const int slot = PlaceNetworkFigure(user, request.figure, from_pick ? pick_slots : std::vector<int>{});
  std::lock_guard lock(state.mutex);
  if (slot == -1) {
    state.guest.reset();
    if (state.warned != request.request) REXLOG_WARN("Co-op: no free portal slot for {} figure; waiting", who);
    state.warned = request.request;
    return false;
  }
  if (from_pick) ForgetPick(state);
  if (slot < 0) {
    // Not on (the run's rules, or no portal): the add-on hears it is off, so its block says what the portal has.
    state.guest.reset();
    if (state.block) portal::WriteNetworkGuestPick(*state.block, -1);
    REXLOG_WARN("Co-op: {} figure is not put on", who);
    return true;
  }
  state.on = index;
  state.portal_slot = slot;
  if (const FigureKey key = KeyOf(request.figure);
      std::find(state.put_on.begin(), state.put_on.end(), key) == state.put_on.end()) {
    if (state.put_on.size() >= kPutOnKept) state.put_on.erase(state.put_on.begin());
    state.put_on.push_back(key);
  }
  REXLOG_INFO("Co-op: {} figure is on (slot {}, player {})", who, slot, PlayerIndexOfUser(user) + 1);
  return true;
}

// One guest slot's poll: its block opened once it is there, a new request handed to the UI thread.
void Poll(int guest, int poll, portal::NetworkFiguresBlock*& block) {
  State& state = GetState(guest);
  if (!block) {
    if (poll % kOpenEveryPolls != 0) return;
    block = OpenBlock(guest);
    if (!block) return;
    {
      std::lock_guard lock(state.mutex);
      state.block = block;
    }
    if (guest == 0) {
      REXLOG_INFO("Co-op: the add-on's figure block is there");
    } else {
      REXLOG_INFO("Co-op: the add-on's figure block for guest {} is there", guest + 1);
    }
  }
  const std::optional<portal::NetworkFigureRequest> request = portal::ReadNetworkFigureRequest(*block);
  if (!request) return;
  {
    std::lock_guard lock(state.mutex);
    if (state.applying || state.applied == request->request) return;
    state.applying = true;
  }
  const bool posted = CallInMenuThread([guest, request = *request] {
    const bool done = Apply(guest, request);
    State& state = GetState(guest);
    std::lock_guard lock(state.mutex);
    state.applying = false;
    if (done) state.applied = request.request;
  });
  if (!posted) {
    std::lock_guard lock(state.mutex);
    state.applying = false;  // no menus yet: the next poll
  }
}

void Run() {
  portal::NetworkFiguresBlock* blocks[kNetworkPadSlots] = {};
  for (int poll = 0;; ++poll) {
    std::this_thread::sleep_for(kPollEvery);
    for (int guest = 0; guest < kNetworkPadSlots; ++guest) Poll(guest, poll, blocks[guest]);
  }
}

#endif  // REX_PLATFORM_WIN32

}  // namespace

void StartNetworkFigures() {
#if REX_PLATFORM_WIN32
  static std::atomic<bool> started{false};
  if (!REXCVAR_GET(coop_network_figures) || started.exchange(true)) return;
  std::thread(Run).detach();
#endif
}

void NoteNetworkFigureWrite(int slot, const portal::FigureData& data) {
#if REX_PLATFORM_WIN32
  // The guest whose figure went on this slot first, then the first with the same tag (the menu may have moved it, or
  // the game wrote before Apply knew the slot).
  for (int pass = 0; pass < 2; ++pass) {
    for (int guest = 0; guest < kNetworkPadSlots; ++guest) {
      State& state = GetState(guest);
      std::lock_guard lock(state.mutex);
      if (!state.block || !state.guest || !portal::SameFigure(*state.guest, data)) continue;
      if (pass == 0 && state.portal_slot != slot) continue;
      portal::WriteNetworkFigureBack(*state.block, data);
      state.guest = data;
      return;
    }
  }
#else
  (void)slot;
  (void)data;
#endif
}

std::vector<portal::NetworkGuestFigure> NetworkGuestFigures(int guest) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return {};
  State& state = GetState(guest);
  portal::NetworkFiguresBlock* block;
  {
    std::lock_guard lock(state.mutex);
    block = state.block;
  }
  // A list being written is read again a moment later.
  for (int tries = 0; block && tries < 5; ++tries) {
    if (auto list = portal::ReadNetworkGuestList(*block)) return std::move(*list);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
#else
  (void)guest;
#endif
  return {};
}

int32_t NetworkGuestFigureOn(int guest) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return -1;
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  return state.guest ? state.on : -1;
#else
  (void)guest;
  return -1;
#endif
}

void PickNetworkFigure(int guest, uint32_t user, const portal::NetworkGuestFigure& figure,
                       const std::vector<int>& slots) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return;
  // The list as it is now: a new one comes when the guest joins again, maybe while the menu was open (code review
  // 2026-12-14: the index alone could name another figure then).
  const int32_t index =
      portal::FindGuestFigure(NetworkGuestFigures(guest), figure.id, figure.variant, &figure.name, figure.index);
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  if (!state.block) return;
  if (index < 0) {
    REXLOG_WARN("Co-op: player {} picked a figure that is no longer in {} list", PlayerIndexOfUser(user) + 1,
                GuestName(guest));
    return;
  }
  state.pick_user = user;
  state.pick_slots = slots;
  state.picked = index;
  portal::WriteNetworkGuestPick(*state.block, index);
  REXLOG_INFO("Co-op: player {} picks figure {} of {} list", PlayerIndexOfUser(user) + 1, index, GuestName(guest));
#else
  (void)guest;
  (void)user;
  (void)figure;
  (void)slots;
#endif
}

int NetworkGuestFigureSlot(int portal_slot, const portal::FigureData& data) {
#if REX_PLATFORM_WIN32
  for (int pass = 0; pass < 2; ++pass) {
    for (int guest = 0; guest < kNetworkPadSlots; ++guest) {
      State& state = GetState(guest);
      std::lock_guard lock(state.mutex);
      if (!state.guest || !portal::SameFigure(*state.guest, data)) continue;
      if (pass == 0 && state.portal_slot != portal_slot) continue;
      return guest;
    }
  }
#else
  (void)portal_slot;
  (void)data;
#endif
  return -1;
}

bool IsNetworkGuestFigure(const portal::FigureData& data) { return NetworkGuestFigureSlot(-1, data) >= 0; }

bool IsGoneNetworkFigure(const portal::FigureData& data) {
#if REX_PLATFORM_WIN32
  // Some guest's now: not gone (a figure one guest let go of and another one put on is that one's).
  if (IsNetworkGuestFigure(data)) return false;
  for (int guest = 0; guest < kNetworkPadSlots; ++guest) {
    State& state = GetState(guest);
    std::lock_guard lock(state.mutex);
    if (std::find(state.put_on.begin(), state.put_on.end(), KeyOf(data)) != state.put_on.end()) return true;
  }
  return false;
#else
  (void)data;
  return false;
#endif
}

void NetworkGuestFigureStaysOff(int guest, bool another_comes) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return;
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  if (!state.guest) return;
  state.guest.reset();
  state.on = -1;
  state.portal_slot = -1;
  // A pick of -1: the add-on takes it off its block (SkylandersCoop probe: FIGURE PICK OFF).
  if (!another_comes && state.block) portal::WriteNetworkGuestPick(*state.block, -1);
  REXLOG_INFO("Co-op: {} figure stays off (another one from the portal menu)", GuestName(guest));
#else
  (void)guest;
  (void)another_comes;
#endif
}

}  // namespace skylanders
