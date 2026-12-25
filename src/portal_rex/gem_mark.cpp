#include "portal_rex/gem_mark.h"

#include <chrono>
#include <cstring>
#include <mutex>
#include <utility>

#include <rex/logging.h>
#include <rex/memory/utils.h>
#include <rex/system/kernel_state.h>
#include <rex/system/xmemory.h>
#include <rex/thread/mutex.h>

#include "portal/gem_picture.h"
#include "portal_rex/run_rules.h"

namespace skylanders {
namespace {

using portal::FetchWords;

struct Portrait {
  uint32_t fetch = 0;  // the fetch constant's address
  FetchWords was{};    // as the game made it
  bool marked = false;
  std::string gem;
};

std::mutex g_mutex;
std::vector<Portrait> g_portraits;  // a level's few, and older ones until the game has reused their place
std::vector<uint8_t> g_picture;     // until it is in the game's memory
uint32_t g_width = 0, g_height = 0;
uint32_t g_address = 0;             // the picture's physical address, 0: not there yet

FetchWords Read(uint8_t* base, uint32_t address) {
  FetchWords out;
  for (uint32_t i = 0; i < out.size(); ++i) out[i] = rex::memory::load_and_swap<uint32_t>(base + address + 4 * i);
  return out;
}
// Whether the game still has the memory of the six words: a level's end can give the page back, and reading it is a crash then.
bool There(uint32_t address) {
  auto* heap = rex::system::kernel_state()->memory()->LookupHeap(address);
  if (!heap) return false;
  // Asked for the commit too: a decommitted page keeps its protection in the heap's table (QueryRangeAccess says readable).
  constexpr uint32_t kReadWrite = rex::memory::kMemoryProtectRead | rex::memory::kMemoryProtectWrite;
  for (const uint32_t at : {address, address + uint32_t(sizeof(FetchWords)) - 1}) {
    rex::memory::HeapAllocationInfo info{};
    if (!heap->QueryRegionInfo(at, &info) || !(info.state & rex::memory::kMemoryAllocationCommit) ||
        (info.protect & kReadWrite) != kReadWrite) {
      return false;
    }
  }
  return true;
}
void Put(uint8_t* base, uint32_t address, const FetchWords& words) {
  for (uint32_t i = 0; i < words.size(); ++i) rex::memory::store_and_swap<uint32_t>(base + address + 4 * i, words[i]);
}

// The picture into physical memory of the game, where the GPU reads (g_mutex held).
bool PlacePicture() {
  if (g_address) return true;
  if (g_picture.empty()) return false;
  auto* memory = rex::system::kernel_state()->memory();
  const uint32_t block = memory->SystemHeapAlloc(uint32_t(g_picture.size()), 4096, rex::memory::kSystemHeapPhysical);
  if (!block) return false;
  // The heap is asked for the physical address: this block's view stands 0x1000 off its pages.
  const uint32_t physical = memory->GetPhysicalAddress(block);
  if (physical == UINT32_MAX) {
    memory->SystemHeapFree(block);
    return false;
  }
  std::memcpy(memory->TranslatePhysical(physical), g_picture.data(), g_picture.size());
  // The renderer may still have an older texture's bytes of this place (memory the game freed) and doesn't see a write
  // through TranslatePhysical: told as xfile.cpp does after reading a file.
  memory->TriggerPhysicalMemoryCallbacks(rex::thread::global_critical_region::AcquireDirect(), block, uint32_t(g_picture.size()), true,
                                         true);
  g_address = physical;
  g_picture = {};
  return true;
}

// Marks or restores one portrait (g_mutex held); false when something else stands there now.
bool Apply(uint8_t* base, Portrait& p, bool wanted) {
  const FetchWords ours = portal::WithPicture(p.was, g_address, g_width, g_height);
  if (!There(p.fetch) || Read(base, p.fetch) != (p.marked ? ours : p.was)) return false;
  if (wanted == p.marked) return true;
  Put(base, p.fetch, wanted ? ours : p.was);
  p.marked = wanted;
  REXLOG_INFO("Soul Gem mark: {} {}", p.gem, wanted ? "has a question mark" : "shows its Skylander again");
  return true;
}

}  // namespace

void SetGemQuestionMark(int width, int height, std::vector<uint8_t> rgba) {
  if (width <= 0 || height <= 0 || width % 64 || rgba.size() != size_t(width) * height * 4) return;
  portal::FlipRows(rgba, width);
  std::lock_guard lock(g_mutex);
  if (g_address || !g_picture.empty()) return;
  g_picture = std::move(rgba);
  g_width = uint32_t(width);
  g_height = uint32_t(height);
}

void GemTextureMade(uint8_t* base, uint32_t fetch_constant, uint32_t width, uint32_t height, const std::string& gem) {
  std::lock_guard lock(g_mutex);
  std::erase_if(g_portraits, [&](const Portrait& p) { return p.fetch == fetch_constant; });
  Portrait p{fetch_constant, Read(base, fetch_constant), false, gem};
  if (!portal::IsPicture(p.was, width, height)) {
    REXLOG_WARN("Soul Gem mark: {}'s texture isn't as expected, left alone", gem);
    return;
  }
  if (g_portraits.size() >= 64) {
    // First those whose place the game has reused; one that still stands gets its portrait back before it is forgotten.
    std::erase_if(g_portraits, [&](Portrait& old) { return !Apply(base, old, old.marked); });
    if (g_portraits.size() >= 64) {
      Apply(base, g_portraits.front(), false);
      g_portraits.erase(g_portraits.begin());
    }
  }
  g_portraits.push_back(std::move(p));
  if (run::GemsAreRandom() && PlacePicture()) Apply(base, g_portraits.back(), true);
}

void GemMarkFrame(uint8_t* base) {
  using Clock = std::chrono::steady_clock;
  static bool last = false;
  static Clock::time_point next{};
  const bool wanted = run::GemsAreRandom();
  const Clock::time_point now = Clock::now();
  if (wanted == last && now < next) return;
  last = wanted;
  next = now + std::chrono::seconds(1);
  std::lock_guard lock(g_mutex);
  if (g_portraits.empty() || (wanted && !PlacePicture())) return;
  std::erase_if(g_portraits, [&](Portrait& p) { return !Apply(base, p, wanted); });
}

}  // namespace skylanders
