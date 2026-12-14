// A co-op guest's own figure on the host's game (network_figures.h).

#include "portal_rex/network_figures.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/network_figures.h"
#include "portal/software/software_portal.h"
#include "portal_rex/portal_menu.h"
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

constexpr wchar_t kBlockName[] = L"Local\\SkylandersNetworkFigures";
constexpr auto kPollEvery = std::chrono::milliseconds(100);
constexpr int kOpenEveryPolls = 10;  // a missing block is looked for once a second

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
  bool applying = false;              // a request is with the UI thread
  std::optional<uint32_t> applied;    // the last request applied
  std::optional<uint32_t> warned;     // the request "no free slot" was said for
};
State& GetState() {
  static State* state = new State();
  return *state;
}

portal::NetworkFiguresBlock* OpenBlock() {
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ | FILE_MAP_WRITE, FALSE, kBlockName);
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

// One request from the add-on, on the UI thread (the menu's players and their slots live there). False when it
// has to wait (no software portal yet, no free slot).
bool Apply(const portal::NetworkFigureRequest& request) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return false;
  State& state = GetState();
  std::optional<portal::FigureData> old;
  std::optional<uint32_t> pick_user;
  std::vector<int> pick_slots;
  {
    std::lock_guard lock(state.mutex);
    old = state.guest;
    pick_user = state.pick_user;
    pick_slots = state.pick_slots;
  }
  if (old) {
    // (not there when the menu lifted it for a pick)
    if (const int slot = GuestSlot(*software, *old); slot >= 0) TakeOffNetworkFigure(slot);
    std::lock_guard lock(state.mutex);
    state.guest.reset();
    state.on = -1;
    REXLOG_INFO("Co-op: the guest's figure is off");
  }
  if (!request.present) return true;
  {
    // Before it goes on: the game's first write may come at once.
    std::lock_guard lock(state.mutex);
    state.guest = request.figure;
  }
  // The guest's player: the one who picked it, else the guest pad's player 2 (network_pad.cpp).
  const uint32_t user = pick_user.value_or(1);
  // No source file: the write callback hands its writes to NoteNetworkFigureWrite, nothing is saved here.
  const int slot = PlaceNetworkFigure(user, request.figure, pick_slots);
  if (slot < 0) {
    std::lock_guard lock(state.mutex);
    state.guest.reset();
    if (slot == -1) {
      if (state.warned != request.request) REXLOG_WARN("Co-op: no free portal slot for the guest's figure; waiting");
      state.warned = request.request;
      return false;
    }
    REXLOG_WARN("Co-op: the guest's figure could not be put on");
    return true;
  }
  {
    std::lock_guard lock(state.mutex);
    state.on = state.picked;
    state.picked = -1;
    state.pick_user.reset();
    state.pick_slots.clear();
  }
  REXLOG_INFO("Co-op: the guest's figure is on (slot {}, player {})", slot, user + 1);
  return true;
}

void Run() {
  State& state = GetState();
  portal::NetworkFiguresBlock* block = nullptr;
  for (int poll = 0;; ++poll) {
    std::this_thread::sleep_for(kPollEvery);
    if (!block) {
      if (poll % kOpenEveryPolls != 0) continue;
      block = OpenBlock();
      if (!block) continue;
      {
        std::lock_guard lock(state.mutex);
        state.block = block;
      }
      REXLOG_INFO("Co-op: the add-on's figure block is there");
    }
    const std::optional<portal::NetworkFigureRequest> request = portal::ReadNetworkFigureRequest(*block);
    if (!request) continue;
    {
      std::lock_guard lock(state.mutex);
      if (state.applying || state.applied == request->request) continue;
      state.applying = true;
    }
    const bool posted = CallInMenuThread([request = *request] {
      const bool done = Apply(request);
      State& state = GetState();
      std::lock_guard lock(state.mutex);
      state.applying = false;
      if (done) state.applied = request.request;
    });
    if (!posted) {
      std::lock_guard lock(state.mutex);
      state.applying = false;  // no menus yet: the next poll
    }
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

void NoteNetworkFigureWrite(const portal::FigureData& data) {
#if REX_PLATFORM_WIN32
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  if (!state.block || !state.guest || !portal::SameFigure(*state.guest, data)) return;
  portal::WriteNetworkFigureBack(*state.block, data);
  state.guest = data;
#else
  (void)data;
#endif
}

std::vector<portal::NetworkGuestFigure> NetworkGuestFigures() {
#if REX_PLATFORM_WIN32
  State& state = GetState();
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
#endif
  return {};
}

int32_t NetworkGuestFigureOn() {
#if REX_PLATFORM_WIN32
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  return state.guest ? state.on : -1;
#else
  return -1;
#endif
}

void PickNetworkFigure(uint32_t user, int32_t index, const std::vector<int>& slots) {
#if REX_PLATFORM_WIN32
  State& state = GetState();
  std::lock_guard lock(state.mutex);
  if (!state.block) return;
  state.pick_user = user;
  state.pick_slots = slots;
  state.picked = index;
  portal::WriteNetworkGuestPick(*state.block, index);
  REXLOG_INFO("Co-op: player {} picks figure {} of the guest's list", user + 1, index);
#else
  (void)user;
  (void)index;
  (void)slots;
#endif
}

}  // namespace skylanders
