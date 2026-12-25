#include "portal/guest_library.h"

#include <algorithm>
#include <filesystem>
#include <unordered_map>

namespace skylanders::portal {

namespace {

// The chase figure a file of this name is, as for the player's own files. The list has the name without its ending, cut
// to the field's size: only plain letters, the names looked for have no others and a cut one would be no text any more.
const SkylanderInfo* ChaseTwinNamed(const NetworkGuestFigure& figure) {
  const bool plain = std::all_of(figure.name.begin(), figure.name.end(),
                                 [](char c) { return static_cast<unsigned char>(c) >= 0x20 && static_cast<unsigned char>(c) < 0x7F; });
  if (figure.name.empty() || !plain) return nullptr;
  return ChaseTwinOfFile(std::filesystem::path(figure.name + ".dump"), figure.id, figure.variant);
}

}  // namespace

std::vector<GuestLibraryFigure> GuestLibraryOf(const std::vector<NetworkGuestFigure>& list) {
  std::vector<GuestLibraryFigure> out;
  out.reserve(list.size());
  std::unordered_map<const SkylanderInfo*, uint32_t> seen;
  for (const NetworkGuestFigure& figure : list) {
    const SkylanderInfo* sky = FindSkylander(figure.id, figure.variant);
    if (!sky) continue;
    if (const SkylanderInfo* twin = ChaseTwinNamed(figure)) sky = twin;
    out.push_back({figure, sky, seen[sky]++});
  }
  return out;
}

int64_t PlayedOrder(const std::optional<FigureStats>& stats) {
  if (!stats || !stats->last_played) return 0;
  const FigureDate& d = *stats->last_played;
  return (((int64_t(d.year) * 16 + d.month) * 32 + d.day) * 32 + d.hour) * 64 + d.minute;
}

}  // namespace skylanders::portal
