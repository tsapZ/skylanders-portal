#include "portal/soul_gem_view.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <string>
#include <utility>

#include "portal/figure_catalog.h"

namespace skylanders::portal {
namespace {

bool AllDigits(const std::string& s, size_t from) {
  return from < s.size() && std::all_of(s.begin() + std::ptrdiff_t(from), s.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// The save folder's name as a short label: "Skylanders - Slot 4" (Spyro's Adventure) -> "Slot 4", the part after the
// last " - "; "Save_Slot_2" (Trap Team) -> "Slot 2".
std::string ShortLabel(const std::string& label) {
  const size_t dash = label.rfind(" - ");
  std::string out = dash == std::string::npos ? label : label.substr(dash + 3);
  std::replace(out.begin(), out.end(), '_', ' ');
  if (out.rfind("Save ", 0) == 0) out.erase(0, 5);
  return out;
}

// Slots in their order: "Slot 2" before "Slot 10" (by the trailing number when the rest is the same), the shared
// options entry first.
bool SlotBefore(const SoulGemViewSlot& a, const SoulGemViewSlot& b) {
  if (a.shared != b.shared) return a.shared;
  auto split = [](const std::string& s) {
    size_t digits = s.size();
    while (digits > 0 && s[digits - 1] >= '0' && s[digits - 1] <= '9') --digits;
    const std::string number = s.substr(digits);
    return std::pair<std::string, unsigned long long>(
        s.substr(0, digits), number.empty() || number.size() > 18 ? 0 : std::stoull(number));
  };
  const auto [pa, na] = split(a.label);
  const auto [pb, nb] = split(b.label);
  if (pa != pb) return pa < pb;
  if (na != nb) return na < nb;
  return a.label < b.label;
}

}  // namespace

int SoulGemSlotNumber(const std::string& folder) {
  const size_t at = folder.rfind('_');
  if (at != std::string::npos && folder.size() - at <= 4 && AllDigits(folder, at + 1)) {
    const int number = std::atoi(folder.c_str() + at + 1);
    auto game_is = [&](const char* game) {
      const size_t length = std::strlen(game);
      if (at < length) return false;
      for (size_t i = 0; i < length; ++i) {
        const char c = folder[at - length + i];
        if ((c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c) != game[i]) return false;
      }
      return true;
    };
    return game_is("SUPERCHARGERS") || game_is("IMAGINATORS") ? number + 1 : number;
  }
  // Spyro's Adventure: "Skylanders - Slot 4".
  const std::string label = ShortLabel(folder);
  if (label.size() > 5 && label.size() <= 8 && label.rfind("Slot ", 0) == 0 && AllDigits(label, 5)) {
    return std::atoi(label.c_str() + 5);
  }
  return 0;
}

// Toy id 0 is a real one (Whirlwind): `has_toy` says whether the name was found. Swap Force's swappers are two figures
// in the catalog ("Boom Jet Top", "Boom Jet Bottom"): the top half's picture.
SoulGemSkylander SoulGemFigure(const std::string& name) {
  SoulGemSkylander out{name, 0, 0, false};
  for (const std::string& look : {name, name + " Top"}) {
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (sky.name != look) continue;
      if (sky.variant == 0) return {name, sky.id, 0, true};
      if (!out.has_toy) out = {name, sky.id, sky.variant, true};
    }
    if (out.has_toy) return out;
  }
  return out;
}

SoulGemView BuildSoulGemView(const SoulGemCache& cache) {
  SoulGemView out;
  for (const std::string& name : cache.all) out.all.push_back(SoulGemFigure(name));
  out.known = !out.all.empty();
  auto index = [&](const std::string& name) -> int {
    for (size_t i = 0; i < out.all.size(); ++i) {
      if (out.all[i].name == name) return int(i);
    }
    return -1;
  };
  for (const SoulGemSlot& slot : cache.slots) {
    SoulGemViewSlot view;
    view.label = ShortLabel(slot.label);
    view.shared = slot.label.find("OPTIONS") != std::string::npos;
    view.number = SoulGemSlotNumber(slot.label);
    view.found.assign(out.all.size(), 0);
    // The plain finds first, then the "one of two" lines: a pair whose gem a plain line already has counts no more.
    for (const std::string& gem : slot.gems) {
      if (gem.find('|') != std::string::npos) continue;
      if (const int i = index(gem); i >= 0 && view.found[size_t(i)] == 0) {
        view.found[size_t(i)] = 1;
        ++view.count;
      }
    }
    for (const std::string& gem : slot.gems) {
      const size_t bar = gem.find('|');
      if (bar == std::string::npos) continue;
      bool any = false, known = false;
      for (const std::string& name : {gem.substr(0, bar), gem.substr(bar + 1)}) {
        if (const int i = index(name); i >= 0) {
          if (view.found[size_t(i)] == 1) known = true;
          any = true;
        }
      }
      if (!any || known) continue;
      for (const std::string& name : {gem.substr(0, bar), gem.substr(bar + 1)}) {
        if (const int i = index(name); i >= 0) view.found[size_t(i)] = 2;
      }
      ++view.count;
    }
    out.slots.push_back(std::move(view));
  }
  std::stable_sort(out.slots.begin(), out.slots.end(), SlotBefore);
  return out;
}

}  // namespace skylanders::portal
