// A co-op guest's own figure on the host's game (network_figures.h).

#include "portal_rex/network_figures.h"

#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <thread>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/network_figures.h"
#include "portal/software/software_portal.h"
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

// One request from the add-on. False when it has to wait (no software portal yet, no free slot).
bool Apply(const portal::NetworkFigureRequest& request) {
  portal::SoftwarePortal* software = GetSoftwarePortal();
  if (!software) return false;
  State& state = GetState();
  std::optional<portal::FigureData> old;
  {
    std::lock_guard lock(state.mutex);
    old = state.guest;
  }
  if (old) {
    if (const int slot = GuestSlot(*software, *old); slot >= 0) software->RemoveFigure(slot);
    std::lock_guard lock(state.mutex);
    state.guest.reset();
    REXLOG_INFO("Co-op: the guest's figure is off");
  }
  if (!request.present) return true;
  int free = -1;
  for (int slot = 0; slot < portal::kMaxFigures && free < 0; ++slot) {
    if (!software->HasFigure(slot)) free = slot;
  }
  if (free < 0) {
    REXLOG_WARN("Co-op: no free portal slot for the guest's figure; trying again");
    return false;
  }
  {
    // Before it goes on: the game's first write may come at once.
    std::lock_guard lock(state.mutex);
    state.guest = request.figure;
  }
  // No source file: the write callback hands its writes to NoteNetworkFigureWrite, nothing is saved here.
  if (!software->PlaceFigure(free, request.figure)) {
    std::lock_guard lock(state.mutex);
    state.guest.reset();
    REXLOG_WARN("Co-op: the guest's figure could not be put on slot {}", free);
    return true;
  }
  REXLOG_INFO("Co-op: the guest's figure is on (slot {})", free);
  return true;
}

void Run() {
  State& state = GetState();
  portal::NetworkFiguresBlock* block = nullptr;
  std::optional<uint32_t> done;  // the last request applied (none yet: the first one seen is new)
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
    if (!request || (done && *done == request->request)) continue;
    if (Apply(*request)) done = request->request;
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

}  // namespace skylanders
