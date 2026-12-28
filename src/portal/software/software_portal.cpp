#include "portal/software/software_portal.h"

#include <algorithm>
#include <system_error>
#include <initializer_list>

#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_info.h"

namespace skylanders::portal {

namespace {

// A new figure shows as "added" for this many status reports before it settles to "ready".
constexpr int kAddedReports = 8;

// A Swapper's second half within the first of these after the other one goes on with it; later than that it waits until the
// second is over (AnnounceOrHoldLocked).
constexpr auto kHalvesTogether = std::chrono::milliseconds(30);
constexpr auto kHalvesApart = std::chrono::milliseconds(500);

SwapperHalf HalfOf(const FigureData& data) {
  const SkylanderInfo* sky = FindSkylander(ReadFigureId(data), ReadFigureVariant(data));
  return sky ? GetSwapperHalf(*sky) : SwapperHalf::kNone;
}

Report MakeReport(std::initializer_list<uint8_t> bytes) {
  Report r{};
  std::copy(bytes.begin(), bytes.end(), r.begin());
  return r;
}

}  // namespace

namespace {
struct WriteEvent {
  int slot;
  WrittenFigure data;
  std::optional<std::filesystem::path> source;
};
}  // namespace

void SoftwarePortal::Write(const Report& in) {
  std::optional<WriteEvent> written;
  std::function<void(int, const WrittenFigure&, const std::optional<std::filesystem::path>&)> callback;
  {
    std::lock_guard<std::mutex> lock(mu_);
    switch (in[0]) {
      case 'R':  // ready
        replies_.push_back({MakeReport({0x52, 0x02, 0x1B})});
        break;
      case 'A': {  // activate (argument != 0) or deactivate (argument == 0)
        const bool activate = in[1] != 0;
        if (activate && !active_) {
          // Figures are announced when the portal goes from inactive to active. The game repeats
          // 'A 01' about every 10 seconds while it is already active; announcing again then made
          // every figure look taken off and put straight back.
          for (Slot& s : slots_) {
            if (s.present) AnnounceLocked(s);
          }
        } else if (!activate) {
          for (Slot& s : slots_) {
            if (s.swap_pending) ApplySwapLocked(s);  // nobody watches: the swap happens at once
            s.state = SlotState::kEmpty;  // figures stay; just not reported
            s.arriving = false;
            s.announce_at.reset();
            s.gone_look.reset();
          }
        }
        active_ = activate;
        replies_.push_back({MakeReport({0x41, in[1], 0xFF, 0x77})});
        break;
      }
      case 'M': {  // audio firmware version: says whether the portal has a speaker
        PortalAudioSink* sink = audio_sink_.load();
        replies_.push_back({sink ? MakeReport({0x4D, in[1], kAudioCapableVersion[0],
                                               kAudioCapableVersion[1]})
                                 : MakeReport({0x4D, in[1], 0x00, 0x19})});
        break;
      }
      case 'J':  // Trap Team portal sync: acknowledged with a bare 4A report
        replies_.push_back({MakeReport({0x4A})});
        break;
      case 'Q': {  // read one block of a figure
        const uint8_t slot = in[1] & 0x0F;
        const uint8_t block = in[2];
        Report out = MakeReport({0x51, slot, block});
        Slot& s = slots_[slot];
        if (s.present && !s.arriving && !s.announce_at && block < kBlockCount) {
          if (!s.read_at) s.read_at = std::chrono::steady_clock::now();
          if (s.loading && !s.known.test(block)) {
            // Not read from the real toy yet: the reply waits for it (FillBlock).
            replies_.push_back({out, slot, block, std::chrono::steady_clock::now()});
            break;
          }
          out[1] |= 0x10;
          std::copy_n(s.data.begin() + block * kBlockSize, kBlockSize, out.begin() + 3);
          if (research_log_) {
            research_log_("read", slot, block, &s.data[block * kBlockSize], kBlockSize);
          }
        }
        replies_.push_back({out});
        break;
      }
      case 'W': {  // write one block of a figure
        const uint8_t slot = in[1] & 0x0F;
        const uint8_t block = in[2];
        Report out = MakeReport({0x57, slot, block});
        Slot& s = slots_[slot];
        if (s.present && !s.arriving && !s.announce_at && block < kBlockCount) {
          out[1] |= 0x10;
          s.written_at = std::chrono::steady_clock::now();
          std::copy_n(in.begin() + 3, kBlockSize, s.data.begin() + block * kBlockSize);
          if (research_log_) {
            research_log_("write", slot, block, &s.data[block * kBlockSize], kBlockSize);
          }
          if (s.loading) {
            // The game's own version of the block: the toy's, still to come, doesn't replace it.
            s.known.set(block);
            AnswerWaitsLocked(slot, block);
          }
          // A loading copy's writes aren't saved: its file gets the whole copy (FinishLoading).
          written = WriteEvent{static_cast<int>(slot),
                               WrittenFigure{s.data, s.loading ? s.known : std::bitset<kBlockCount>{}.set()},
                               s.loading ? std::optional<std::filesystem::path>{} : s.source};
        }
        replies_.push_back({out});
        break;
      }
      default:
        // 'S' and 'V' (status is answered by idle reads), the LED commands 'C' and 'L', and
        // anything unknown: no reply.
        break;
    }
    // Copy the callback out while still locked; invoke it after unlocking below, since it may do
    // file I/O and must never run with the portal's lock held.
    if (written) callback = on_write_;
    if (written && callback && written->source) saving_.push_back(*written->source);
  }
  if (!written || !callback) return;
  callback(written->slot, written->data, written->source);
  if (!written->source) return;
  std::lock_guard<std::mutex> lock(mu_);
  if (const auto it = std::find(saving_.begin(), saving_.end(), *written->source); it != saving_.end()) saving_.erase(it);
}

std::vector<std::filesystem::path> SoftwarePortal::FilesInUse() const {
  std::lock_guard<std::mutex> lock(mu_);
  std::vector<std::filesystem::path> files = saving_;
  for (const Slot& s : slots_) {
    if (s.present && s.source) files.push_back(*s.source);
    if (s.swap_pending && s.next_source) files.push_back(*s.next_source);
  }
  return files;
}

Report SoftwarePortal::Read() {
  std::lock_guard<std::mutex> lock(mu_);
  if (!replies_.empty()) {
    Reply& front = replies_.front();
    if (front.wait_slot >= 0) {
      // Busy reading, as a real portal is: nothing to give yet (an empty report).
      if (std::chrono::steady_clock::now() - front.since < kReadHoldLimit) return Report{};
      // The block didn't come in time: a read that failed, which the game asks again.
      front.wait_slot = -1;
    }
    const Report r = front.report;
    replies_.pop_front();
    return r;
  }
  return StatusReportLocked();
}

void SoftwarePortal::AnswerWaitsLocked(int slot, int block) {
  const Slot& s = slots_[slot];
  for (Reply& r : replies_) {
    if (r.wait_slot != slot || (block >= 0 && r.wait_block != block)) continue;
    if (s.present && (!s.loading || s.known.test(size_t(r.wait_block)))) {
      r.report[1] |= 0x10;
      std::copy_n(s.data.begin() + size_t(r.wait_block) * kBlockSize, kBlockSize, r.report.begin() + 3);
    }
    r.wait_slot = -1;
  }
}

void SoftwarePortal::EndLoadingLocked(int slot) {
  Slot& s = slots_[slot];
  if (!s.loading) return;
  for (Reply& r : replies_) {
    if (r.wait_slot == slot) r.wait_slot = -1;  // without the figure flag: no figure there
  }
  s.loading = false;
  s.known.reset();
}

bool SoftwarePortal::StillLeavingLocked(const Slot& s) const {
  const uint32_t looks = looks_.load(std::memory_order_relaxed);
  if (!looks) return false;
  return s.state == SlotState::kRemoving || (s.gone_look && looks - *s.gone_look < kGoneLooks);
}

Report SoftwarePortal::StatusReportLocked() {
  for (Slot& s : slots_) {
    if (active_ && s.announce_at && std::chrono::steady_clock::now() >= *s.announce_at) AnnounceLocked(s);
  }
  uint32_t states = 0;
  if (active_) {
    for (int i = 0; i < kMaxFigures; ++i) {
      // The other half of a Swapper may have gone on meanwhile: this one is late then, and may have to wait for that too.
      if (slots_[i].arriving) AnnounceOrHoldLocked(slots_[i]);
      states |= static_cast<uint32_t>(slots_[i].state) << (2 * i);
    }
  }
  Report r = MakeReport({0x53, static_cast<uint8_t>(states), static_cast<uint8_t>(states >> 8),
                         static_cast<uint8_t>(states >> 16), static_cast<uint8_t>(states >> 24),
                         counter_++, static_cast<uint8_t>(active_ ? 1 : 0)});
  // Advance transitions once they have been reported.
  for (Slot& s : slots_) {
    if (s.state == SlotState::kAdded) {
      if (--s.reports_left <= 0) s.state = SlotState::kReady;
    } else if (s.state == SlotState::kRemoving) {
      s.state = SlotState::kEmpty;
      s.gone_look = looks_.load(std::memory_order_relaxed);
      if (s.swap_pending) ApplySwapLocked(s);  // the old figure was reported as removing: now the new one
    }
  }
  return r;
}

void SoftwarePortal::HoldSwapperHalves(bool on) {
  std::lock_guard<std::mutex> lock(mu_);
  hold_halves_ = on;
}

void SoftwarePortal::AnnounceOrHoldLocked(Slot& s) {
  const SwapperHalf half = hold_halves_ ? HalfOf(s.data) : SwapperHalf::kNone;
  if (half != SwapperHalf::kNone) {
    const auto now = std::chrono::steady_clock::now();
    for (const Slot& o : slots_) {
      if (&o == &s || !o.present || o.swap_pending || o.arriving || o.announce_at) continue;
      const SwapperHalf other = HalfOf(o.data);
      if (other == SwapperHalf::kNone || other == half) continue;
      const auto since = now - o.added_at;
      if (since <= kHalvesTogether || since >= kHalvesApart) continue;
      if (s.state != SlotState::kRemoving) s.state = SlotState::kEmpty;  // the figure before is still to be reported as gone
      s.arriving = false;  // AnnounceLocked looks at that again
      s.added_at = o.added_at + kHalvesApart;
      s.read_at.reset();
      s.announce_at = s.added_at;
      return;
    }
  }
  AnnounceLocked(s);
}

void SoftwarePortal::AnnounceLocked(Slot& s) {
  s.announce_at.reset();
  s.arriving = StillLeavingLocked(s);
  if (s.arriving) return;  // the next status reports look again
  s.gone_look.reset();
  s.state = SlotState::kAdded;
  s.reports_left = kAddedReports;
  s.added_at = std::chrono::steady_clock::now();
  s.read_at.reset();
}

void SoftwarePortal::ApplySwapLocked(Slot& s) {
  EndLoadingLocked(static_cast<int>(&s - slots_.data()));
  s.swap_pending = false;
  s.present = true;
  s.written_at.reset();
  s.data = s.next_data;
  s.source = std::move(s.next_source);
  s.next_data = FigureData{};
  s.next_source.reset();
  s.announce_at.reset();
  if (active_) {
    AnnounceOrHoldLocked(s);
  } else {
    s.state = SlotState::kEmpty;
  }
}

namespace {

// The same file under two spellings (relative and absolute, other case) counts as the same.
bool SameFigureFile(const std::filesystem::path& a, const std::filesystem::path& b) {
  if (a == b) return true;
  std::error_code ec;
  const bool same = std::filesystem::equivalent(a, b, ec);
  return !ec && same;
}

}  // namespace

bool SoftwarePortal::PlaceFigure(int slot, const FigureData& data,
                                 std::optional<std::filesystem::path> source) {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  return PlaceLocked(slot, data, std::move(source));
}

bool SoftwarePortal::PlaceLoadingFigure(int slot, const FigureData& data,
                                        const std::bitset<kBlockCount>& known,
                                        std::optional<std::filesystem::path> source) {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  Slot& s = slots_[slot];
  if (s.present || s.swap_pending || !PlaceLocked(slot, data, std::move(source))) return false;
  s.loading = !known.all();
  s.known = s.loading ? known : std::bitset<kBlockCount>{};
  return true;
}

bool SoftwarePortal::FillBlock(int slot, int block, std::span<const uint8_t> bytes) {
  if (slot < 0 || slot >= kMaxFigures || block < 0 || block >= int(kBlockCount) || bytes.size() < kBlockSize) {
    return false;
  }
  std::lock_guard<std::mutex> lock(mu_);
  Slot& s = slots_[slot];
  if (!s.present || !s.loading || s.known.test(size_t(block))) return false;
  std::copy_n(bytes.begin(), kBlockSize, s.data.begin() + size_t(block) * kBlockSize);
  s.known.set(size_t(block));
  AnswerWaitsLocked(slot, block);
  return true;
}

std::optional<int> SoftwarePortal::WantedBlock(int slot) const {
  std::lock_guard<std::mutex> lock(mu_);
  for (const Reply& r : replies_) {
    if (r.wait_slot == slot) return r.wait_block;
  }
  return std::nullopt;
}

bool SoftwarePortal::IsLoading(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  return slots_[slot].present && slots_[slot].loading;
}

std::optional<WrittenFigure> SoftwarePortal::Loading(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return std::nullopt;
  std::lock_guard<std::mutex> lock(mu_);
  const Slot& s = slots_[slot];
  if (!s.present || !s.loading) return std::nullopt;
  return WrittenFigure{s.data, s.known};
}

bool SoftwarePortal::FinishLoading(int slot, const FigureData& saved) {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  Slot& s = slots_[slot];
  if (!s.present || !s.loading || !s.known.all() || s.data != saved) return false;
  s.loading = false;
  s.known.reset();
  return true;
}

bool SoftwarePortal::PlaceLocked(int slot, const FigureData& data, std::optional<std::filesystem::path> source) {
  // One file, one slot: two slots on the same file save over each other, and one of them loses its
  // progress (Core of Light #60, TheBiemGamer). The menus show such a figure as taken; this catches
  // every other way in. The same slot again (a swap to the same file) is fine.
  if (source) {
    for (int other = 0; other < kMaxFigures; ++other) {
      const Slot& o = slots_[other];
      if (other != slot && o.present && o.source && SameFigureFile(*o.source, *source)) return false;
      if (other != slot && o.swap_pending && o.next_source && SameFigureFile(*o.next_source, *source)) return false;
    }
  }
  Slot& s = slots_[slot];
  // A swap while the game watches: writes it still sends for the old figure (right after a villain
  // capture, say) would land in the new figure's file (Core of Light #60, TheBiemGamer). The old one
  // is reported as removing for one status report first, its writes still going to its own file.
  // One the game hasn't been told of yet just gives way.
  if (active_ && s.present && !s.arriving && !s.announce_at) {
    s.swap_pending = true;
    s.next_data = data;
    s.next_source = std::move(source);
    s.state = SlotState::kRemoving;
    return true;
  }
  EndLoadingLocked(slot);  // a loading copy replaced while the game isn't watching
  s.swap_pending = false;
  s.next_source.reset();
  s.present = true;
  s.written_at.reset();
  s.data = data;
  s.source = std::move(source);
  s.announce_at.reset();
  if (active_) {
    AnnounceOrHoldLocked(s);
  } else {
    s.state = SlotState::kEmpty;  // shown as added once the game activates the portal
  }
  return true;
}

bool SoftwarePortal::StillLeaving(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  const Slot& s = slots_[slot];
  return active_ && !s.present && StillLeavingLocked(s);
}

bool SoftwarePortal::RemoveFigure(int slot) {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  Slot& s = slots_[slot];
  if (!s.present) return false;
  EndLoadingLocked(slot);
  s.present = false;
  s.data = FigureData{};
  s.source.reset();
  s.swap_pending = false;
  s.next_data = FigureData{};
  s.next_source.reset();
  if (s.arriving || s.announce_at) {
    s.arriving = false;  // the game never knew it, and the one before it is on its way out already
    s.announce_at.reset();
    return true;
  }
  s.state = active_ ? SlotState::kRemoving : SlotState::kEmpty;
  return true;
}

bool SoftwarePortal::HasFigure(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  return slots_[slot].present;
}

bool SoftwarePortal::FiguresSettled(std::chrono::milliseconds after_read, std::chrono::milliseconds unread_limit,
                                    std::chrono::steady_clock::time_point now) const {
  std::lock_guard<std::mutex> lock(mu_);
  if (!active_) return false;  // nobody watches: what is on now is announced all at once later
  for (const Slot& s : slots_) {
    if (s.swap_pending || s.arriving || s.announce_at) return false;
    if (!s.present) continue;
    if (s.read_at ? now - *s.read_at < after_read : now - s.added_at < unread_limit) return false;
  }
  return true;
}

void SoftwarePortal::SetWriteCallback(
    std::function<void(int, const WrittenFigure&, const std::optional<std::filesystem::path>&)>
        callback) {
  std::lock_guard<std::mutex> lock(mu_);
  on_write_ = std::move(callback);
}

void SoftwarePortal::SetResearchLogCallback(
    std::function<void(const char*, int, int, const uint8_t*, size_t)> callback) {
  std::lock_guard<std::mutex> lock(mu_);
  research_log_ = std::move(callback);
}

bool SoftwarePortal::FigureOnFor(int slot, std::chrono::milliseconds time,
                                 std::chrono::steady_clock::time_point now) const {
  if (slot < 0 || slot >= kMaxFigures) return false;
  std::lock_guard<std::mutex> lock(mu_);
  const Slot& s = slots_[slot];
  return s.present && !s.swap_pending && !s.arriving && !s.announce_at && now - s.added_at >= time;
}

std::optional<FigureData> SoftwarePortal::Figure(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return std::nullopt;
  std::lock_guard<std::mutex> lock(mu_);
  if (!slots_[slot].present) return std::nullopt;
  return slots_[slot].data;
}

std::optional<std::chrono::steady_clock::time_point> SoftwarePortal::LastWrite(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return std::nullopt;
  std::lock_guard<std::mutex> lock(mu_);
  if (!slots_[slot].present) return std::nullopt;
  return slots_[slot].written_at;
}

std::optional<std::filesystem::path> SoftwarePortal::Source(int slot) const {
  if (slot < 0 || slot >= kMaxFigures) return std::nullopt;
  std::lock_guard<std::mutex> lock(mu_);
  if (!slots_[slot].present) return std::nullopt;
  return slots_[slot].source;
}

void SoftwarePortal::SetAudioSink(PortalAudioSink* sink) { audio_sink_.store(sink); }

void SoftwarePortal::WriteAudio(std::span<const int16_t> pcm) {
  if (PortalAudioSink* sink = audio_sink_.load()) sink->Submit(pcm);
}

}  // namespace skylanders::portal
