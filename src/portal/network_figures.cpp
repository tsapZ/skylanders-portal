#include "portal/network_figures.h"

#include <atomic>
#include <cstring>

namespace skylanders::portal {

namespace {

// The block is shared with another process: the counters are read and written as atomics, the
// figure bytes in between are plain copies ordered by them.
uint32_t Load(uint32_t& field) {
  return std::atomic_ref<uint32_t>(field).load(std::memory_order_acquire);
}

constexpr size_t kFixedBytes = 2 * kBlockSize;  // blocks 0 and 1

}  // namespace

std::optional<NetworkFigureRequest> ReadNetworkFigureRequest(NetworkFiguresBlock& block) {
  const uint32_t before = Load(block.sequence);
  if (before & 1) return std::nullopt;
  NetworkFigureRequest request;
  const uint32_t magic = Load(block.magic);
  const uint32_t version = Load(block.version);
  request.request = Load(block.request);
  request.present = Load(block.present) == 1;
  std::memcpy(request.figure.data(), block.figure, kFigureSize);
  std::atomic_thread_fence(std::memory_order_acquire);
  if (Load(block.sequence) != before) return std::nullopt;
  if (magic != kNetworkFiguresMagic || version != kNetworkFiguresVersion) return std::nullopt;
  return request;
}

void WriteNetworkFigureBack(NetworkFiguresBlock& block, const FigureData& data) {
  std::memcpy(block.written, data.data(), kFigureSize);
  std::atomic_ref<uint32_t>(block.written_sequence).fetch_add(1, std::memory_order_release);
}

bool SameFigure(const FigureData& a, const FigureData& b) {
  return std::memcmp(a.data(), b.data(), kFixedBytes) == 0;
}

}  // namespace skylanders::portal
