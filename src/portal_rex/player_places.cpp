#include "portal_rex/player_places.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <mutex>
#include <optional>
#include <string>

#include <rex/cvar.h>

#include "portal/screen_place.h"
#include "portal_rex/portal_menu.h"

REXCVAR_DECLARE(std::string, portal_swap_wheel_buttons);
REXCVAR_DECLARE(std::string, portal_swap_row);

namespace skylanders {
namespace {

using Clock = std::chrono::steady_clock;
// A point older than this isn't in the picture any more (a film, a level loading, the Skylander taken off).
constexpr auto kFresh = std::chrono::milliseconds(200);

struct Spot {
  ScreenPoint point;
  Clock::time_point at{};
};

std::mutex g_mutex;
std::optional<portal::Matrix> g_camera;  // view x projection
Clock::time_point g_camera_at{};
Spot g_spots[4];

}  // namespace

bool PlayerPlacesWanted() {
  // The settings are strings: looked at every 64th call only.
  static std::atomic<uint32_t> calls{0};
  static std::atomic<bool> wanted{false};
  if (calls.fetch_add(1, std::memory_order_relaxed) % 64 == 0) {
    wanted.store(!REXCVAR_GET(portal_swap_wheel_buttons).empty() || !REXCVAR_GET(portal_swap_row).empty(),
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

void NotePlayerPlace(uint32_t user, float x, float y, float z) {
  if (user >= std::size(g_spots)) return;
  const auto now = Clock::now();
  std::lock_guard lock(g_mutex);
  if (!g_camera || now - g_camera_at > kFresh) return;
  if (const auto at = portal::OnScreen(*g_camera, x, y, z)) g_spots[user] = {{(*at)[0], (*at)[1]}, now};
}

void UsePlayerPlaces() {
  SetPlayerScreenPoint([](uint32_t user) -> std::optional<ScreenPoint> {
    if (user >= std::size(g_spots)) return std::nullopt;
    std::lock_guard lock(g_mutex);
    if (Clock::now() - g_spots[user].at > kFresh) return std::nullopt;
    return g_spots[user].point;
  });
}

}  // namespace skylanders
