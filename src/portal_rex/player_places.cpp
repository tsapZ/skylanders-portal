#include "portal_rex/player_places.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <functional>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include <rex/cvar.h>

#include "portal/object_toy.h"
#include "portal/screen_place.h"
#include "portal_rex/player_menu.h"
#include "portal_rex/portal_menu.h"

REXCVAR_DECLARE(std::string, portal_swap_wheel_buttons);
REXCVAR_DECLARE(std::string, portal_swap_wheel_beside_buttons);
REXCVAR_DECLARE(std::string, portal_swap_row);

namespace skylanders {
namespace {

using Clock = std::chrono::steady_clock;
// A point older than this isn't in the picture any more (a film, a level loading, the Skylander taken off).
constexpr auto kFresh = std::chrono::milliseconds(200);

struct Spot {
  ScreenPoint point;
  Clock::time_point at{};
  uint32_t toy = 0;  // g_figures only; from kUnnamed on a Skylander whose name tells no toy
};
constexpr uint32_t kUnnamed = 0x80000000;

std::mutex g_mutex;
std::optional<portal::Matrix> g_camera;  // view x projection
Clock::time_point g_camera_at{};
Spot g_players[4];
Spot g_figures[8];  // four players, a swap in between: the oldest makes room

// g_mutex held.
std::optional<ScreenPoint> InPicture(Clock::time_point now, float x, float y, float z) {
  if (!g_camera || now - g_camera_at > kFresh) return std::nullopt;
  const auto at = portal::OnScreen(*g_camera, x, y, z);
  if (!at) return std::nullopt;
  return ScreenPoint{(*at)[0], (*at)[1]};
}

std::optional<ScreenPoint> PlaceOf(uint32_t user) {
  const uint32_t player = PlayerIndexOfUser(user);
  const std::vector<uint16_t> toys = ToysOfPlayer(user);
  const auto is_on = [&](uint32_t toy) {
    return std::any_of(toys.begin(), toys.end(), [&](uint16_t t) { return t == toy || portal::FolderToy(t) == toy; });
  };
  std::lock_guard lock(g_mutex);
  const auto now = Clock::now();
  if (player < std::size(g_players) && now - g_players[player].at <= kFresh) return g_players[player].point;
  for (const Spot& spot : g_figures) {
    if (now - spot.at <= kFresh && is_on(spot.toy)) return spot.point;
  }
  // The one Skylander that couldn't be told by its name; with two of them nobody knows whose is whose.
  const Spot* unnamed = nullptr;
  for (const Spot& spot : g_figures) {
    if (toys.empty() || spot.toy < kUnnamed || now - spot.at > kFresh) continue;
    if (unnamed) return std::nullopt;
    unnamed = &spot;
  }
  return unnamed ? std::optional(unnamed->point) : std::nullopt;
}

}  // namespace

bool PlayerPlacesWanted() {
  // The settings are strings: looked at every 64th call only.
  static std::atomic<uint32_t> calls{0};
  static std::atomic<bool> wanted{false};
  if (calls.fetch_add(1, std::memory_order_relaxed) % 64 == 0) {
    wanted.store(!REXCVAR_GET(portal_swap_wheel_buttons).empty() || !REXCVAR_GET(portal_swap_wheel_beside_buttons).empty() ||
                     !REXCVAR_GET(portal_swap_row).empty(),
                 std::memory_order_relaxed);
  }
  return wanted.load(std::memory_order_relaxed);
}

void NoteGameCamera(const float* view, const float* projection) {
  portal::Matrix v, p;
  std::copy_n(view, v.size(), v.begin());
  std::copy_n(projection, p.size(), p.begin());
  const portal::Matrix both = portal::Times(v, p);
  std::lock_guard lock(g_mutex);
  g_camera = both;
  g_camera_at = Clock::now();
}

void NotePlayerPlace(uint32_t player, float x, float y, float z) {
  if (player >= std::size(g_players)) return;
  const auto now = Clock::now();
  std::lock_guard lock(g_mutex);
  if (const auto point = InPicture(now, x, y, z)) g_players[player] = {*point, now};
}

void NotePlayerAboard(uint32_t player) {
  if (player >= std::size(g_players)) return;
  std::lock_guard lock(g_mutex);
  g_players[player] = {ScreenPoint{0.5f, 0.5f, false}, Clock::now()};
}

void NoteFigurePlace(std::string_view name, float x, float y, float z) {
  const auto known = portal::ToyOfObjectName(name);
  if (!known && (name.empty() || (name[0] >= '0' && name[0] <= '9'))) return;  // Trap Team's villains
  const uint32_t toy = known ? *known : kUnnamed | uint32_t(std::hash<std::string_view>{}(name));
  const auto now = Clock::now();
  std::lock_guard lock(g_mutex);
  const auto point = InPicture(now, x, y, z);
  if (!point) return;
  Spot* place = &g_figures[0];
  for (Spot& spot : g_figures) {
    if (spot.toy == toy) {
      place = &spot;
      break;
    }
    if (spot.at < place->at) place = &spot;
  }
  *place = {*point, now, toy};
}

FigureMatch MatchFigure(std::string_view name, uint32_t user) {
  const std::vector<uint16_t> toys = ToysOfPlayer(user);
  if (toys.empty() || name.empty()) return FigureMatch::kNo;
  const auto known = portal::ToyOfObjectName(name);
  if (!known) return name[0] >= '0' && name[0] <= '9' ? FigureMatch::kNo : FigureMatch::kPerhaps;
  const bool on = std::any_of(toys.begin(), toys.end(),
                              [&](uint16_t t) { return t == *known || portal::FolderToy(t) == *known; });
  return on ? FigureMatch::kYes : FigureMatch::kNo;
}

void UsePlayerPlaces() {
  SetPlayerScreenPoint(&PlaceOf);
}

}  // namespace skylanders
