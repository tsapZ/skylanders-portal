#include "portal/twin_pads.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <cstdlib>
#include <vector>

namespace skylanders::portal {

namespace {

// Not the Guide button: the SDL driver leaves it out unless a setting asks for it, and a touchpad press counts as one.
constexpr uint16_t kCompared = uint16_t(~0x0400u);

bool FarApart(const TwinPads::State& a, const TwinPads::State& b) {
  const auto axis = [](int16_t x, int16_t y) { return std::abs(int(x) - int(y)) > 16384; };
  const auto trigger = [](uint8_t x, uint8_t y) { return std::abs(int(x) - int(y)) > 128; };
  return axis(a.lx, b.lx) || axis(a.ly, b.ly) || axis(a.rx, b.rx) || axis(a.ry, b.ry) || trigger(a.lt, b.lt) ||
         trigger(a.rt, b.rt);
}

}  // namespace

void TwinPads::StartAgain(Pair& pair, bool different) {
  pair.unsure = different;
  pair.differ_since = pair.stick_since = -1;
  pair.longest = 0;
  pair.long_frame = false;
  pair.presses[0].fill(0);
  pair.presses[1].fill(0);
  pair.own = 0;
}

bool TwinPads::SticksApart(Pair& pair, const Pad& first, const Pad& second, int64_t now) {
  if (!FarApart(first.state, second.state)) {
    pair.stick_since = -1;
    return false;
  }
  if (pair.stick_since < 0) pair.stick_since = now;
  return now - pair.stick_since > kStickApart;
}

bool TwinPads::Watch(Pair& pair, const Pad& first, const Pad& second, int64_t now) {
  const auto start_over = [&pair] {
    pair.matches = 0;
    pair.match_buttons = 0;
  };
  if (SticksApart(pair, first, second, now)) {
    pair.apart_before = true;
    start_over();
  }
  if (first.state.buttons != second.state.buttons) {
    if (pair.differ_since < 0) pair.differ_since = now;
    if (now - pair.differ_since > kApart) {
      pair.apart_before = true;
      start_over();
    }
    return false;
  }
  if (pair.differ_since >= 0) {
    pair.longest = std::max(pair.longest, now - pair.differ_since);
    pair.differ_since = -1;
  }
  if (first.state.buttons) return false;  // a press counts once it is let go on both
  uint32_t count = 0;
  uint16_t buttons = 0;
  for (size_t bit = 0; bit < 16; ++bit) {
    const uint8_t n = pair.presses[0][bit];
    count += n;
    if (n) buttons |= uint16_t(1u << bit);
  }
  const bool agree = pair.presses[0] == pair.presses[1] && !pair.unsure && pair.longest <= kTogether;
  const bool long_frame = pair.long_frame;
  StartAgain(pair, false);
  if (!agree) {
    start_over();
    return false;
  }
  if (!count || long_frame) return false;
  pair.matches += count;
  pair.match_buttons |= buttons;
  const int different = std::popcount(pair.match_buttons);
  return pair.apart_before ? pair.matches >= 10 && different >= 3
                           : (pair.matches >= 4 && different >= 2) || pair.matches >= 7;
}

bool TwinPads::OwnInput(Pair& pair, const Pad& left_out, uint16_t fresh, const Pad& kept, int64_t now) {
  if (SticksApart(pair, left_out, kept, now)) return true;
  for (size_t bit = 0; bit < 16; ++bit) {
    const uint16_t mask = uint16_t(1u << bit);
    if (fresh & mask) {
      pair.own |= mask;
      pair.own_at[bit] = now;
    }
    if (!(pair.own & mask)) continue;
    // The other pad has the button down, or had it a moment ago: a copy that lags.
    if ((kept.state.buttons & mask) ||
        ((kept.ever_pressed & mask) && kept.pressed_at[bit] >= pair.own_at[bit] - kLatePress)) {
      pair.own &= uint16_t(~mask);
    } else if (kept.read_at - pair.own_at[bit] >= kOwnPress) {
      return true;
    }
  }
  return false;
}

bool TwinPads::Read(uint64_t id, const State& state, int64_t now) {
  const auto [it, is_new] = pads_.try_emplace(id);
  Pad& pad = it->second;
  const bool gap = is_new || now - pad.read_at > kStale;
  const bool long_frame = now - pad.read_at > kLongFrame;
  const uint16_t buttons = state.buttons & kCompared;
  const uint16_t fresh = gap ? uint16_t(0) : uint16_t(buttons & ~pad.state.buttons);
  pad.state = state;
  pad.state.buttons = buttons;
  pad.read_at = now;
  pad.ever_pressed |= fresh;
  for (size_t bit = 0; bit < 16; ++bit) {
    if (fresh & (1u << bit)) pad.pressed_at[bit] = now;
  }
  bool changed = false;
  uint64_t back = 0;  // a left out pad that turned out to be one of its own
  for (auto& [other_id, other] : pads_) {
    if (other_id == id) continue;
    const bool is_first = id < other_id;
    Pair& pair = pairs_[is_first ? Key{id, other_id} : Key{other_id, id}];
    if (gap || now - other.read_at > kStale) {
      StartAgain(pair, buttons != other.state.buttons);
      continue;
    }
    pair.long_frame = pair.long_frame || long_frame;
    for (size_t bit = 0; bit < 16; ++bit) {
      uint8_t& presses = pair.presses[is_first ? 0 : 1][bit];
      if ((fresh & (1u << bit)) && presses < 255) ++presses;
    }
    if (pair.same) {
      if (pad.copy_of == other_id && OwnInput(pair, pad, fresh, other, now)) back = id;
      if (other.copy_of == id && OwnInput(pair, other, 0, pad, now)) back = other_id;
    } else if (Watch(pair, is_first ? pad : other, is_first ? other : pad, now)) {
      pair.same = true;
      changed = true;
    }
  }
  if (!back) return changed;
  for (auto& [key, pair] : pairs_) {
    if (key.first != back && key.second != back) continue;
    pair.same = false;
    pair.apart_before = true;
    pair.matches = 0;
    pair.match_buttons = 0;
    StartAgain(pair, true);
  }
  return true;
}

void TwinPads::Settle(std::span<const uint64_t> ranked) {
  std::vector<uint64_t> playing;
  for (const uint64_t id : ranked) {
    uint64_t copy_of = 0;
    for (const uint64_t other : playing) {
      const auto pair = pairs_.find(id < other ? Key{id, other} : Key{other, id});
      if (pair != pairs_.end() && pair->second.same) {
        copy_of = other;
        break;
      }
    }
    if (!copy_of) playing.push_back(id);
    if (const auto pad = pads_.find(id); pad != pads_.end()) pad->second.copy_of = copy_of;
  }
}

uint64_t TwinPads::CopyOf(uint64_t id) const {
  const auto pad = pads_.find(id);
  return pad == pads_.end() ? 0 : pad->second.copy_of;
}

bool TwinPads::AnyLeftOut() const {
  return std::any_of(pads_.begin(), pads_.end(), [](const auto& pad) { return pad.second.copy_of != 0; });
}

void TwinPads::Connected(std::span<const uint64_t> ids) {
  const auto gone = [ids](uint64_t id) { return std::find(ids.begin(), ids.end(), id) == ids.end(); };
  std::erase_if(pads_, [&](const auto& pad) { return gone(pad.first); });
  std::erase_if(pairs_, [&](const auto& pair) { return gone(pair.first.first) || gone(pair.first.second); });
  for (auto& [id, pad] : pads_) {
    if (pad.copy_of && gone(pad.copy_of)) pad.copy_of = 0;
  }
}

void TwinPads::Clear() {
  pads_.clear();
  pairs_.clear();
}

void PlacePads(std::span<PadPlace> pads) {
  uint64_t taken = 0;  // bit n: slot n
  const auto bit = [](uint32_t slot) { return slot < 64 ? uint64_t(1) << slot : uint64_t(0); };
  for (const PadPlace& pad : pads) {
    if (pad.in_play && !pad.left_out) taken |= bit(pad.slot);
  }
  uint32_t left_out = 0;
  for (PadPlace& pad : pads) {
    if (pad.left_out) {
      ++left_out;
      pad.slot = pad.order;
      continue;
    }
    if (pad.in_play) continue;
    pad.slot = pad.order - std::min(left_out, pad.order);
    while (taken & bit(pad.slot)) ++pad.slot;
    taken |= bit(pad.slot);
  }
}

std::string PadIdText(const std::string& guid) {
  // Two hex digits a byte: bus 0-1, a checksum 2-3, vendor 4-5, zero, product 8-9, zero, version, the driver's letter 14.
  if (guid.size() != 32 ||
      !std::all_of(guid.begin(), guid.end(), [](unsigned char c) { return std::isxdigit(c) != 0; })) {
    return "no USB id";
  }
  const auto byte = [&guid](size_t n) { return uint32_t(std::strtoul(guid.substr(n * 2, 2).c_str(), nullptr, 16)); };
  const uint32_t bus = byte(0) | byte(1) << 8;
  // Without a vendor the bytes from 4 on are the name's.
  const bool ids = (byte(4) || byte(5)) && !byte(6) && !byte(7) && !byte(10) && !byte(11);
  std::string out;
  if (ids) {
    const std::string hex = guid.substr(10, 2) + guid.substr(8, 2) + ":" + guid.substr(18, 2) + guid.substr(16, 2);
    for (const char c : hex) out += char(std::toupper(static_cast<unsigned char>(c)));
  } else {
    out = "no USB id";
  }
  const uint32_t driver = byte(14);
  if (driver == 'x') return out + ", XInput";
  if (driver == 'r') return out + ", Raw Input";
  if (bus == 3) return out + ", USB";
  if (bus == 5) return out + ", Bluetooth";
  if (bus == 0xFF) return out + ", virtual";
  return out;
}

}  // namespace skylanders::portal
