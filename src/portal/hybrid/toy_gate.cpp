#include "portal/hybrid/toy_gate.h"

#include <algorithm>
#include <iterator>
#include <utility>

#include "portal/figure_file.h"
#include "portal/figure_info.h"

namespace skylanders::portal {

bool LacksHalf(SwapperHalf half, const std::vector<SwapperHalf>& on) {
  if (half == SwapperHalf::kNone || std::find(on.begin(), on.end(), half) != on.end()) return false;
  return std::any_of(on.begin(), on.end(), [](SwapperHalf other) { return other != SwapperHalf::kNone; });
}

std::optional<size_t> LeadOf(const std::vector<SwapperHalf>& on) {
  const auto find = [&](SwapperHalf half) { return std::find(on.begin(), on.end(), half); };
  if (const auto whole = find(SwapperHalf::kNone); whole != on.end()) return size_t(whole - on.begin());
  const auto top = find(SwapperHalf::kTop);
  if (top == on.end() || find(SwapperHalf::kBottom) == on.end()) return std::nullopt;
  return size_t(top - on.begin());
}

std::vector<size_t> InTheWay(SwapperHalf half, const std::vector<SwapperHalf>& on) {
  std::vector<size_t> gone;
  for (size_t i = 0; i < on.size(); ++i) {
    if (half == SwapperHalf::kNone || on[i] == SwapperHalf::kNone || on[i] == half) gone.push_back(i);
  }
  return gone;
}

std::optional<uint32_t> PlayerOfToy(SwapperHalf half, const FiguresOn& on) {
  for (uint32_t player = 0; half != SwapperHalf::kNone && player < on.size(); ++player) {
    if (std::any_of(on[player].begin(), on[player].end(),
                    [&](SwapperHalf other) { return other != SwapperHalf::kNone && other != half; })) {
      return player;
    }
  }
  for (uint32_t player = 0; player < on.size(); ++player) {
    if (on[player].empty()) return player;
  }
  return std::nullopt;
}

std::optional<uint32_t> PlayerOfToy(SwapperHalf half, const FiguresOn& on, const std::vector<ToyTaken>& taken,
                                    const std::optional<ToyMenu>& menu) {
  if (menu && std::none_of(taken.begin(), taken.end(), [&](const ToyTaken& t) {
        return t.player == menu->player && t.since >= menu->since;
      })) {
    return menu->player;
  }
  for (uint32_t player = 0; player < on.size(); ++player) {
    if (LacksHalf(half, on[player])) return player;
  }
  for (uint32_t player = 0; player < on.size(); ++player) {
    if (on[player].empty() &&
        std::none_of(taken.begin(), taken.end(), [&](const ToyTaken& t) { return t.player == player; })) {
      return player;
    }
  }
  return std::nullopt;
}

std::optional<uint32_t> ToyGate::PlayerOf(uint32_t uid) const {
  for (const auto& [placing, seen] : seen_) {
    if (seen.uid == uid && seen.admitted) return seen.player;
  }
  return std::nullopt;
}

void ToyGate::Tell(const std::vector<Member*>& members, Member& member, const std::string& why) {
  if (member.seen->told) return;
  const bool said = std::any_of(members.begin(), members.end(),
                                [&](const Member* m) { return m->seen->told && m->seen->why == why; });
  member.seen->told = true;
  member.seen->why = why;
  if (said) return;
  if (!why.empty()) rules_.say(*member.sky, why);
}

// Which halves belong together: the ones that did before, then the two of one Skylander, then in the order they came.
void ToyGate::Pair(std::vector<Member>& halves) {
  for (Member& m : halves) {
    if (m.seen->partner && !seen_.contains(m.seen->partner)) m.seen->partner = 0;  // lifted off
  }
  for (const bool same_only : {true, false}) {
    for (Member& top : halves) {
      if (top.seen->partner || GetSwapperHalf(*top.sky) != SwapperHalf::kTop) continue;
      for (Member& bottom : halves) {
        if (bottom.seen->partner || GetSwapperHalf(*bottom.sky) != SwapperHalf::kBottom) continue;
        if (same_only && CharacterName(*top.sky) != CharacterName(*bottom.sky)) continue;
        top.seen->partner = bottom.toy->placing;
        bottom.seen->partner = top.toy->placing;
        break;
      }
    }
  }
}

void ToyGate::JudgeOne(std::vector<Member*>& members, std::vector<ToyTaken>& taken, Clock::time_point now) {
  const auto keep_out = [&](bool also_in_game, bool refused = true) {
    for (Member* m : members) {
      if (m->toy->in_game && !also_in_game) continue;
      m->answer = ToyAnswer::kOut;
      m->seen->admitted = false;
      if (refused) m->seen->refused = true;
    }
  };
  // The team's size and the rest until the level ends only stop a toy that comes in.
  for (Member* m : members) m->answer = ToyAnswer::kIn;

  // Whose it is, from the first time: a locked toy, or one the team has no room for, isn't the second player's because
  // the first one has put on another Skylander meanwhile.
  std::optional<uint32_t> player;
  for (const Member* m : members) {
    if (!player) player = m->seen->player;
  }
  const auto held = std::find_if(members.begin(), members.end(), [](const Member* m) { return !m->toy->in_game; });
  std::optional<uint32_t> asked;
  for (const Member* m : members) {
    if (!asked && rules_.asked && !m->toy->in_game && !m->seen->admitted) asked = rules_.asked(*m->toy, *m->sky);
  }
  if (asked) player = asked;
  if (!player && held != members.end()) player = rules_.player(*(*held)->sky, taken);
  for (Member* m : members) m->seen->player = player;

  bool read_all = false;
  for (Member* m : members) {
    std::string why;
    const Lock lock = rules_.locked(*m->toy, *m->sky, why);
    if (lock == Lock::kLocked) {
      keep_out(true);
      Tell(members, *m, why);
      return;
    }
    if (lock == Lock::kReadAll && !m->toy->in_game) {
      m->answer = ToyAnswer::kReadAll;
      read_all = true;
    }
  }
  if (read_all) {
    for (Member* m : members) {
      if (!m->toy->in_game && m->answer == ToyAnswer::kIn) m->answer = ToyAnswer::kOut;
    }
    return;
  }

  std::vector<Member*> comes;
  std::copy_if(members.begin(), members.end(), std::back_inserter(comes),
               [](const Member* m) { return !m->toy->in_game && !m->seen->admitted; });
  if (comes.empty()) return;

  for (Member* m : comes) {
    std::string why;
    if (!rules_.rests(*m->sky, why)) continue;
    keep_out(false);
    Tell(members, *m, why);
    return;
  }

  Member& lead = *members.front();
  const bool lone_half = members.size() == 1 && GetSwapperHalf(*lead.sky) != SwapperHalf::kNone;
  if (std::string why; rules_.team_full(*player, *lead.sky, why)) {
    const bool sure = !lone_half || now - lead.seen->since >= kHalfWait;
    keep_out(false, sure);
    if (sure) Tell(members, lead, why);
    return;
  }

  // Allowed now, and refused before: not next to the Skylander its player has on, nor under an open menu.
  const bool was_refused = std::any_of(comes.begin(), comes.end(), [](const Member* m) { return m->seen->refused; });
  if (was_refused && !asked && rules_.busy(*player, *comes.front()->sky)) {
    keep_out(false);
    return;
  }

  for (Member* m : comes) {
    m->seen->admitted = true;
    m->seen->admitted_at = now;
    m->seen->refused = false;
    m->seen->told = false;  // refused again later (a new run): said again
  }
  taken.push_back({*player, now});
  // A lone half can't be played; it counts with its other half.
  if (!lone_half) rules_.joined(*player, *lead.sky);
}

std::vector<ToyVerdict> ToyGate::Judge(const std::vector<RealToy>& toys, Clock::time_point now) {
  std::erase_if(seen_, [&](const auto& entry) {
    return std::none_of(toys.begin(), toys.end(), [&](const RealToy& toy) { return toy.placing == entry.first; });
  });
  std::vector<ToyTaken> taken;  // players with a toy let in, also one the game has: the menu may not know of it yet
  const bool more_to_read = std::any_of(toys.begin(), toys.end(), [](const RealToy& toy) { return !toy.ready; });
  std::vector<Member> members;
  std::vector<ToyVerdict> verdicts;
  for (const RealToy& toy : toys) {
    if (!toy.ready) continue;
    const SkylanderInfo* sky = FindSkylander(ReadFigureId(toy.data), ReadFigureVariant(toy.data));
    // A figure the catalog doesn't know, an item, a companion: as from the menu, no rule for it.
    if (!sky || rules_.extra(*sky)) {
      std::string why;
      const bool locked = sky && rules_.extra_locked && rules_.extra_locked(*sky, why);
      verdicts.push_back({toy.real_slot, toy.placing, locked ? ToyAnswer::kOut : ToyAnswer::kIn});
      if (locked && !std::exchange(seen_[toy.placing].told, true) && !why.empty()) rules_.say(*sky, why);
      continue;
    }
    const auto [it, fresh] = seen_.try_emplace(toy.placing);
    if (fresh) {
      it->second.since = now;
      it->second.uid = uint32_t(toy.data[0]) | uint32_t(toy.data[1]) << 8 | uint32_t(toy.data[2]) << 16 |
                       uint32_t(toy.data[3]) << 24;
    }
    if (it->second.admitted && it->second.player) taken.push_back({*it->second.player, it->second.admitted_at});
    members.push_back({&toy, sky, &it->second, ToyAnswer::kOut});
  }
  // In the order they were put on.
  std::sort(members.begin(), members.end(),
            [](const Member& a, const Member& b) { return a.toy->placing < b.toy->placing; });
  Pair(members);
  for (Member& m : members) {
    std::vector<Member*> one{&m};
    if (!m.seen->partner) {
      // A half on its own while another toy is being read: that may be its other half, and be refused.
      if (more_to_read && !m.toy->in_game && !m.seen->admitted && GetSwapperHalf(*m.sky) != SwapperHalf::kNone) continue;
    } else {
      const auto other = std::find_if(members.begin(), members.end(),
                                      [&](const Member& o) { return o.toy->placing == m.seen->partner; });
      if (other == members.end()) {  // taken off the game's portal and being read again: with it, not before it
        m.as_before = true;
        continue;
      }
      if (other < members.begin() + (&m - members.data())) continue;  // judged with its other half
      if (GetSwapperHalf(*m.sky) == SwapperHalf::kTop) {
        one.push_back(&*other);
      } else {
        one.insert(one.begin(), &*other);
      }
    }
    JudgeOne(one, taken, now);
  }
  for (const Member& m : members) {
    if (!m.as_before) verdicts.push_back({m.toy->real_slot, m.toy->placing, m.answer});
  }
  return verdicts;
}

}  // namespace skylanders::portal
