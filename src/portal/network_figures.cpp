#include "portal/network_figures.h"

#include <algorithm>
#include <atomic>
#include <cstring>
#include <iterator>

#include "portal/figure_file.h"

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

std::optional<std::vector<NetworkGuestFigure>> ReadNetworkGuestList(NetworkFiguresBlock& block,
                                                                    NetworkFiguresLongBlock* whole) {
  const uint32_t before = Load(block.list_sequence);
  if (before & 1) return std::nullopt;
  if (Load(block.magic) != kNetworkFiguresMagic || Load(block.version) != kNetworkFiguresVersion) return std::nullopt;
  const uint32_t count = std::min<uint32_t>(Load(block.list_count), kGuestListMax);
  const uint32_t more =
      whole && count == kGuestListMax ? std::min<uint32_t>(Load(whole->more_count), kGuestListMore) : 0;
  std::vector<NetworkGuestFigure> list;
  list.reserve(count + more);
  for (uint32_t i = 0; i < count + more; ++i) {
    NetworkFigureEntry entry;
    std::memcpy(&entry, i < count ? &block.list[i] : &whole->more[i - count], sizeof entry);
    NetworkGuestFigure figure;
    figure.index = static_cast<int32_t>(i);
    figure.id = entry.id;
    figure.variant = entry.variant;
    size_t n = 0;
    while (n < kGuestNameSize && entry.name[n]) ++n;
    figure.name.assign(entry.name, n);
    list.push_back(std::move(figure));
  }
  std::atomic_thread_fence(std::memory_order_acquire);
  if (Load(block.list_sequence) != before) return std::nullopt;
  return list;
}

std::optional<FigureData> ReadNetworkGuestData(NetworkFiguresDataBlock& block, const NetworkGuestFigure& figure) {
  if (figure.index < 0 || size_t(figure.index) >= std::size(block.has)) return std::nullopt;
  const uint32_t before = Load(block.data_sequence);
  if ((before & 1) || !std::atomic_ref<uint8_t>(block.has[figure.index]).load(std::memory_order_acquire)) return std::nullopt;
  FigureData data;
  std::memcpy(data.data(), block.data[figure.index], kFigureSize);
  std::atomic_thread_fence(std::memory_order_acquire);
  if (Load(block.data_sequence) != before) return std::nullopt;
  if (ReadFigureId(data) != figure.id || ReadFigureVariant(data) != figure.variant) return std::nullopt;
  return data;
}

void WriteNetworkGuestPick(NetworkFiguresBlock& block, int32_t index) {
  std::atomic_ref<int32_t>(block.pick_index).store(index, std::memory_order_relaxed);
  std::atomic_ref<uint32_t>(block.pick_sequence).fetch_add(1, std::memory_order_release);
}

void WriteNetworkFigureBack(NetworkFiguresBlock& block, const FigureData& data) {
  // Odd while the bytes change, so an add-on copying them meanwhile sees it and copies again (code
  // review 2026-12-14: with only a count after the copy, a second write during the add-on's copy
  // reached the guest's file torn). The first count is a full barrier, before the bytes.
  std::atomic_ref<uint32_t> sequence(block.written_sequence);
  sequence.fetch_add(1, std::memory_order_seq_cst);
  std::memcpy(block.written, data.data(), kFigureSize);
  sequence.fetch_add(1, std::memory_order_release);
}

int32_t FindGuestFigure(const std::vector<NetworkGuestFigure>& list, uint16_t id, uint16_t variant,
                        const std::string* name, int32_t hint) {
  auto fits = [&](const NetworkGuestFigure& figure) {
    return figure.id == id && figure.variant == variant && (!name || figure.name == *name);
  };
  for (const NetworkGuestFigure& figure : list) {
    if (figure.index == hint && fits(figure)) return hint;
  }
  for (const NetworkGuestFigure& figure : list) {
    if (fits(figure)) return figure.index;
  }
  return -1;
}

bool SameFigure(const FigureData& a, const FigureData& b) {
  return std::memcmp(a.data(), b.data(), kFixedBytes) == 0;
}

}  // namespace skylanders::portal
