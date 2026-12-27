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
// How long after the game began to read the figure before it the next guest's goes on; and after how long a figure the
// game doesn't read holds nobody up any more.
constexpr auto kNextAfterRead = std::chrono::milliseconds(2000);
constexpr auto kNextUnread = std::chrono::milliseconds(8000);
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
  portal::NetworkFiguresLongBlock* whole = nullptr;  // the same, when it has the longer list's part
  portal::NetworkFiguresDataBlock* data = nullptr;   // the same, when it has the part with what the figures hold
  portal::NetworkFiguresMarksBlock* marks_block = nullptr;  // the same, when it has the part with the guest's own lists
  std::optional<portal::GuestMarks> marks;  // the guest's lists as they came, with what changed here since
  portal::GuestMarks played;                // without those: what they played here (NetworkGuestPlayed)
  uint32_t played_list = 0;                 // the figure list (list_sequence) its places are from
  uint32_t marks_seen = 0;                  // the add-on's count they are from
  uint32_t marks_game = 0;                  // the game they were asked for; 0: not asked yet
  std::optional<portal::FigureData> guest;       // the guest's figure while it is on, as written last
  // The menu's pick (PickNetworkFigure): for whom the figure that comes next goes on, and where.
  std::optional<uint32_t> pick_user;
  std::vector<int> pick_slots;
  int32_t picked = -1;  // the pick's list index, until its figure is on
  int32_t on = -1;      // the list index of the guest's figure on the portal (-1: none, or not from a pick)
  // The portal slot it went on (-1: none), set before it is there. Two guests may play copies of one figure (the same
  // tag), so this slot alone says whose a figure is: a search by the tag took the other guest's copy off, or wrote its
  // progress into the first one's file (code reviews 2026-12-14, 2026-12-17). The menu puts a figure it lifted back on
  // the same slot.
  int portal_slot = -1;
  bool applying = false;              // a request is with the UI thread
  std::optional<uint32_t> applied;    // the last request applied
  std::optional<uint32_t> warned;     // the request "no free slot" was said for
  bool queued = false;                // "waits for its turn" was said for it
  // The last figures the add-on put on, by tag: one the portal menu held while it went off is not put back
  // (IsGoneNetworkFigure).
  std::vector<FigureKey> put_on;
};
// One per guest slot.
State& GetState(int guest) {
  static State* states = new State[kNetworkPadSlots]();
  return states[guest];
}

// Guest `guest`'s block, or nullptr. `whole`: the same when the add-on made it with the longer list's part, `data`:
// when it has the figures' data too, `marks`: and the guest's own lists.
portal::NetworkFiguresBlock* OpenBlock(int guest, portal::NetworkFiguresLongBlock*& whole, portal::NetworkFiguresDataBlock*& data,
                                       portal::NetworkFiguresMarksBlock*& marks) {
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kBlockNames[guest]);
  if (!mapping) return nullptr;
  auto* view = static_cast<portal::NetworkFiguresBlock*>(
      MapViewOfFile(mapping, FILE_MAP_READ | FILE_MAP_WRITE, 0, 0, 0));  // all of it, its size says which
  MEMORY_BASIC_INFORMATION info{};
  if (view && (!VirtualQuery(view, &info, sizeof info) || info.RegionSize < sizeof(portal::NetworkFiguresBlock))) {
    UnmapViewOfFile(view);
    view = nullptr;
  }
  if (!view) {
    CloseHandle(mapping);
    return nullptr;
  }
  whole = info.RegionSize >= sizeof(portal::NetworkFiguresLongBlock)
              ? reinterpret_cast<portal::NetworkFiguresLongBlock*>(view)
              : nullptr;
  data = info.RegionSize >= sizeof(portal::NetworkFiguresDataBlock)
             ? reinterpret_cast<portal::NetworkFiguresDataBlock*>(view)
             : nullptr;
  marks = info.RegionSize >= sizeof(portal::NetworkFiguresMarksBlock)
              ? reinterpret_cast<portal::NetworkFiguresMarksBlock*>(view)
              : nullptr;
  // The mapping stays open for the whole process (the view keeps the block alive for the add-on's
  // next run too; it opens the same named block again).
  return view;
}

// Whether `data` is this guest's figure on portal slot `portal_slot` (state.mutex held).
bool OnSlotLocked(const State& state, int portal_slot, const portal::FigureData& data) {
  return state.guest && portal_slot >= 0 && state.portal_slot == portal_slot && portal::SameFigure(*state.guest, data);
}

// A guest's figure goes on this slot: one another guest had there is lifted by the menu and can't come back now.
void TakeSlot(int guest, int portal_slot) {
  for (int other = 0; other < kNetworkPadSlots; ++other) {
    State& state = GetState(other);
    std::lock_guard lock(state.mutex);
    if (other == guest) {
      state.portal_slot = portal_slot;
    } else if (state.portal_slot == portal_slot) {
      state.portal_slot = -1;
    }
  }
}

// The player guest `guest`'s pad plays as now: the player menu may have moved it from its home (code review
// 2026-12-14); its home player while the pad isn't there.
uint32_t GuestPlayer(int guest) {
  const auto device = static_cast<rex::input::DeviceId>(kNetworkPadDeviceIds[guest]);
  return menu_input::IsDeviceGuest(device) ? menu_input::UserOf(device) : NetworkPadSlotPlayer(guest);
}

// The guest's pad goes to the player their Skylander is; another guest's pad there takes this one's old player, so every
// guest keeps a place. The host's own controllers stay where they are.
void MoveGuestPad(int guest, uint32_t from, uint32_t to) {
  const auto device = [](int slot) { return static_cast<rex::input::DeviceId>(kNetworkPadDeviceIds[slot]); };
  if (!menu_input::IsDeviceGuest(device(guest))) return;  // no pads of guests here (coop_network_pad)
  for (int other = 0; other < kNetworkPadSlots; ++other) {
    if (other != guest && GuestPlayer(other) == to) menu_input::SetDevicePlayer(device(other), from);
  }
  menu_input::SetDevicePlayer(device(guest), to);
  REXLOG_INFO("Co-op: player {} has no Skylander on, so {} is player {}'s, with its controller (was player {})",
              PlayerIndexOfUser(to) + 1, GuestName(guest), PlayerIndexOfUser(to) + 1, PlayerIndexOfUser(from) + 1);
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
    // Its own slot, if it is there: the menu may hold it lifted for a pick (IsGoneNetworkFigure then keeps it off).
    int slot;
    {
      std::lock_guard lock(state.mutex);
      slot = state.portal_slot;
    }
    const std::optional<portal::FigureData> there = slot >= 0 ? software->Figure(slot) : std::nullopt;
    if (there && !software->Source(slot) && portal::SameFigure(*there, *old)) TakeOffNetworkFigure(slot);
    std::lock_guard lock(state.mutex);
    state.guest.reset();
    state.on = -1;
    state.portal_slot = -1;
    REXLOG_INFO("Co-op: {} figure is off", who);
  }
  if (!request.present) return true;
  // The guest's player: the one whose menu picked, else the one the guest's pad plays as now.
  uint32_t user = pick_user ? *pick_user : GuestPlayer(guest);
  // Nobody's player (a third guest in a game with two): its Skylander would come in for one of the others. It waits,
  // the player menu may give the guest's controller a player (code review 2026-12-17).
  if (!UserPlays(user)) {
    std::lock_guard lock(state.mutex);
    if (state.warned != request.request) REXLOG_WARN("Co-op: {} figure waits, its controller doesn't play", who);
    state.warned = request.request;
    return false;
  }
  // The host first: the game makes the Skylander that is on the portal first its player 1, whom the host's controller
  // plays. The guests' figures come with the connection, before the host has chosen one (2026-12-17, a lobby test: the
  // second guest's was player 1, and once that guest was sent home the game stood still and asked for it).
  if (!HostSkylanderOn()) {
    std::lock_guard lock(state.mutex);
    if (state.warned != request.request) REXLOG_INFO("Co-op: {} figure waits for the host's Skylander", who);
    state.warned = request.request;
    return false;
  }
  // One after the other, the host's first, then the guests in the order of their seats (Run asks them so): the game
  // makes its players from the figures as it finds them, and from figures that came in one status report in any order.
  // The host's and two guests' at once made the second guest the game's player 2 and the host player 3, while every
  // pad stayed with its seat's player (lobby test r5, 2026-12-17).
  if (!software->FiguresSettled(kNextAfterRead, kNextUnread)) {
    std::lock_guard lock(state.mutex);
    if (!state.queued) REXLOG_INFO("Co-op: {} figure waits for its turn", who);
    state.queued = true;
    return false;
  }
  // The game fills its players in their order: with player 2 gone or not come yet, this Skylander is its player 2, so the
  // guest's controller has to be too.
  if (user == GuestPlayer(guest)) {
    const std::optional<uint32_t> place = NetworkFigurePlayer(user);
    if (!place) return false;  // that player's menu is open: the next poll
    if (*place != user) {
      MoveGuestPad(guest, user, *place);
      user = *place;
    }
  }
  // Its card in the guest's list (the menu's "On the portal"), and whether it is the figure the menu picked: only
  // that one takes the pick's slots and ends the pick (code review 2026-12-14: any figure that came next took them
  // and the picked card's mark).
  const int32_t index = portal::FindGuestFigure(NetworkGuestFigures(guest), portal::ReadFigureId(request.figure),
                                                portal::ReadFigureVariant(request.figure), nullptr, picked);
  const bool from_pick = picked >= 0 && index == picked;
  std::optional<portal::GuestMarkChange> played;
  if (index >= 0) played = {portal::GuestMarkKind::kPlayed, {{int16_t(index), -1}}, {}};
  {
    // Before it goes on: the game's first write may come at once.
    std::lock_guard lock(state.mutex);
    state.guest = request.figure;
  }
  // No source file: the write callback hands its writes to NoteNetworkFigureWrite, nothing is saved here.
  const int slot = PlaceNetworkFigure(user, request.figure, from_pick ? pick_slots : std::vector<int>{},
                                      [guest](int on) { TakeSlot(guest, on); });
  // The newest in the guest's own Recent, as a figure placed on their own PC.
  if (slot >= 0 && played) ChangeNetworkGuestMarks(guest, *played);
  std::lock_guard lock(state.mutex);
  if (slot < 0) state.portal_slot = -1;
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
  state.queued = false;
  if (const FigureKey key = KeyOf(request.figure);
      std::find(state.put_on.begin(), state.put_on.end(), key) == state.put_on.end()) {
    if (state.put_on.size() >= kPutOnKept) state.put_on.erase(state.put_on.begin());
    state.put_on.push_back(key);
  }
  REXLOG_INFO("Co-op: {} figure is on (slot {}, player {})", who, slot, PlayerIndexOfUser(user) + 1);
  return true;
}

// The guest's own lists: asked for once this game is known (the guest has pins and last played ones for every game), taken
// when the add-on wrote them, and gone with the guest (their add-on's end leaves the block without).
void TakeMarks(int guest) {
  State& state = GetState(guest);
  portal::NetworkFiguresMarksBlock* block;
  uint32_t game;
  uint32_t seen;
  {
    std::lock_guard lock(state.mutex);
    block = state.marks_block;
    game = state.marks_game;
    seen = state.marks_seen;
  }
  if (!block) return;
  if (!game) {
    game = portal::GuestMarksGame(MenuGame());
    if (!game) return;
    {
      std::lock_guard lock(state.mutex);
      state.marks_game = game;
    }
    portal::AskForGuestMarks(*block, game);
  }
  const uint32_t sequence = portal::GuestMarksSequence(*block);
  if ((sequence & 1) || sequence == seen) return;
  std::optional<portal::GuestMarks> marks = portal::ReadGuestMarks(*block, game, NetworkGuestFigures(guest).size());
  if (portal::GuestMarksSequence(*block) != sequence) return;  // written again meanwhile: the next poll
  std::lock_guard lock(state.mutex);
  state.marks_seen = sequence;
  state.marks = std::move(marks);
  if (!state.marks) return;
  REXLOG_INFO("Co-op: {} own lists are here: {} favourites, {} pinned, {} played before", GuestName(guest),
              state.marks->favourites.size(), state.marks->pinned.size(), state.marks->recent.size());
}

// One guest slot's poll: its block opened once it is there, a new request handed to the UI thread.
void Poll(int guest, int poll, portal::NetworkFiguresBlock*& block) {
  State& state = GetState(guest);
  if (!block) {
    if (poll % kOpenEveryPolls != 0) return;
    portal::NetworkFiguresLongBlock* whole = nullptr;
    portal::NetworkFiguresDataBlock* data = nullptr;
    portal::NetworkFiguresMarksBlock* marks = nullptr;
    block = OpenBlock(guest, whole, data, marks);
    if (!block) return;
    {
      std::lock_guard lock(state.mutex);
      state.block = block;
      state.whole = whole;
      state.data = data;
      state.marks_block = marks;
    }
    if (guest == 0) {
      REXLOG_INFO("Co-op: the add-on's figure block is there");
    } else {
      REXLOG_INFO("Co-op: the add-on's figure block for guest {} is there", guest + 1);
    }
  }
  TakeMarks(guest);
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
  for (int guest = 0; guest < kNetworkPadSlots; ++guest) {
    State& state = GetState(guest);
    std::lock_guard lock(state.mutex);
    if (!state.block || !OnSlotLocked(state, slot, data)) continue;
    portal::WriteNetworkFigureBack(*state.block, data);
    state.guest = data;
    return;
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
  portal::NetworkFiguresLongBlock* whole;
  {
    std::lock_guard lock(state.mutex);
    block = state.block;
    whole = state.whole;
  }
  // A list being written is read again a moment later.
  for (int tries = 0; block && tries < 5; ++tries) {
    if (auto list = portal::ReadNetworkGuestList(*block, whole)) return std::move(*list);
    std::this_thread::sleep_for(std::chrono::milliseconds(2));
  }
#else
  (void)guest;
#endif
  return {};
}

std::optional<portal::FigureData> NetworkGuestFigureData(int guest, const portal::NetworkGuestFigure& figure) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return std::nullopt;
  State& state = GetState(guest);
  portal::NetworkFiguresDataBlock* block;
  {
    std::lock_guard lock(state.mutex);
    // The one it plays: as the game wrote it last, ahead of what the guest's side sent back.
    if (state.guest && state.on == figure.index && portal::ReadFigureId(*state.guest) == figure.id) return state.guest;
    block = state.data;
  }
  return block ? portal::ReadNetworkGuestData(*block, figure) : std::nullopt;
#else
  (void)guest;
  (void)figure;
  return std::nullopt;
#endif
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

std::optional<portal::GuestMarks> NetworkGuestMarks(int guest) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return std::nullopt;
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  return state.marks;
#else
  (void)guest;
  return std::nullopt;
#endif
}

portal::GuestMarks NetworkGuestPlayed(int guest) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return {};
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  if (state.marks) return *state.marks;
  return state.block && state.block->list_sequence == state.played_list ? state.played : portal::GuestMarks{};
#else
  (void)guest;
  return {};
#endif
}

void ChangeNetworkGuestMarks(int guest, const portal::GuestMarkChange& change) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return;
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  if (!state.marks && state.block && change.kind == portal::GuestMarkKind::kPlayed) {
    if (const uint32_t list = state.block->list_sequence; list != state.played_list) {  // another guest, or a new list
      state.played = {};
      state.played_list = list;
    }
    portal::ChangeGuestMarks(state.played, change);
    return;
  }
  if (!state.marks || !state.marks_block || !portal::ChangeGuestMarks(*state.marks, change)) return;
  portal::WriteGuestMarkChange(*state.marks_block, change);
#else
  (void)guest;
  (void)change;
#endif
}

void KeepNetworkGuestWheel(int guest, const std::array<portal::GuestMarkEntry, portal::kWheelSlots>& wheel) {
#if REX_PLATFORM_WIN32
  if (guest < 0 || guest >= kNetworkPadSlots) return;
  State& state = GetState(guest);
  std::lock_guard lock(state.mutex);
  (state.marks ? *state.marks : state.played).wheel = wheel;
#else
  (void)guest;
  (void)wheel;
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
  for (int guest = 0; guest < kNetworkPadSlots; ++guest) {
    State& state = GetState(guest);
    std::lock_guard lock(state.mutex);
    if (OnSlotLocked(state, portal_slot, data)) return guest;
  }
#else
  (void)portal_slot;
  (void)data;
#endif
  return -1;
}

bool IsGoneNetworkFigure(int portal_slot, const portal::FigureData& data) {
#if REX_PLATFORM_WIN32
  // Still a guest's on that slot: not gone. Another guest's copy on another slot doesn't count.
  if (NetworkGuestFigureSlot(portal_slot, data) >= 0) return false;
  for (int guest = 0; guest < kNetworkPadSlots; ++guest) {
    State& state = GetState(guest);
    std::lock_guard lock(state.mutex);
    if (std::find(state.put_on.begin(), state.put_on.end(), KeyOf(data)) != state.put_on.end()) return true;
  }
  return false;
#else
  (void)portal_slot;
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
