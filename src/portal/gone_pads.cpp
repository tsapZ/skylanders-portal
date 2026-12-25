#include "portal/gone_pads.h"

#include <algorithm>

namespace skylanders::portal {

namespace {
constexpr size_t kMost = 32;  // nobody unplugs more; the oldest goes first
}  // namespace

void GonePads::Gone(const std::string& model, uint32_t order, const PadChoice& choice, int64_t now) {
  if (pads_.size() >= kMost) pads_.erase(pads_.begin());
  pads_.push_back({model, order, choice, now});
}

std::optional<PadChoice> GonePads::Back(const std::string& model, uint32_t order, int64_t now,
                                        std::span<const uint32_t> taken) {
  const auto same = [&model](const Pad& pad) { return pad.model == model; };
  const auto first = std::find_if(pads_.begin(), pads_.end(), same);
  if (first == pads_.end()) return std::nullopt;
  if (std::any_of(pads_.begin(), pads_.end(), [&](const Pad& pad) { return same(pad) && pad.choice != first->choice; })) {
    // Nobody can tell which of them this is, now or when the next one comes: none of them comes back silent.
    for (Pad& pad : pads_) {
      if (same(pad) && pad.choice.not_playing) pad.choice = {};
    }
  }
  auto back = std::find_if(pads_.begin(), pads_.end(), [&](const Pad& pad) { return same(pad) && pad.order == order; });
  if (back == pads_.end()) back = first;
  const Pad pad = *back;
  pads_.erase(back);

  const auto plays = [taken](uint32_t user) { return std::find(taken.begin(), taken.end(), user) != taken.end(); };
  if (pad.choice.not_playing) {
    return now - pad.gone_at <= kAsideFor && plays(0) ? std::optional(pad.choice) : std::nullopt;
  }
  if (!pad.choice.user) return std::nullopt;
  const uint32_t user = *pad.choice.user;
  return !plays(user) && (user == 0 || plays(0)) ? std::optional(pad.choice) : std::nullopt;
}

std::optional<uint32_t> UserForNewPad(uint32_t slot_user, std::span<const PlayingPad> others) {
  const auto on = [others](uint32_t user) {
    return std::find_if(others.begin(), others.end(), [user](const PlayingPad& pad) { return pad.user == user; });
  };
  const auto there = on(slot_user);
  if (there == others.end()) return std::nullopt;
  if (on(0) == others.end()) return 0;
  if (there->by_first_press && on(there->slot_user) == others.end()) return there->slot_user;
  return std::nullopt;
}

}  // namespace skylanders::portal
