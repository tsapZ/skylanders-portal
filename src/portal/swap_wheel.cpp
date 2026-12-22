#include "portal/swap_wheel.h"

#include <algorithm>
#include <cmath>

namespace skylanders::portal {

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr float kReach = 0.5f;    // how far out the stick must be to choose
constexpr float kExtra = 6.0f;    // degrees past the border before the current place is left
constexpr float kPlace = 360.0f / kWheelSlots;
}  // namespace

WheelSlots FillWheel(const WheelSlots& before, const std::vector<std::string>& pinned,
                     const std::vector<std::string>& recent) {
  // Who gets in: pins first, then the newest, each once.
  std::vector<std::string> in;
  for (const auto* list : {&pinned, &recent}) {
    for (const std::string& entry : *list) {
      if (in.size() == size_t(kWheelSlots)) break;
      if (!entry.empty() && std::find(in.begin(), in.end(), entry) == in.end()) in.push_back(entry);
    }
  }
  WheelSlots slots;
  std::vector<std::string> placed;
  for (int i = 0; i < kWheelSlots; ++i) {
    const std::string& entry = before[i];
    if (std::find(in.begin(), in.end(), entry) == in.end()) continue;
    if (std::find(placed.begin(), placed.end(), entry) != placed.end()) continue;
    slots[i] = entry;
    placed.push_back(entry);
  }
  for (const std::string& entry : in) {
    if (std::find(placed.begin(), placed.end(), entry) != placed.end()) continue;
    *std::find(slots.begin(), slots.end(), std::string()) = entry;
  }
  return slots;
}

std::optional<int> PointAt(float x, float y, std::optional<int> current) {
  if (std::sqrt(x * x + y * y) < kReach) return current;
  float angle = std::atan2(x, y) * 180.0f / kPi;  // 0 at the top, clockwise
  if (angle < 0) angle += 360.0f;
  if (current) {
    float off = std::fabs(angle - float(*current) * kPlace);
    off = std::min(off, 360.0f - off);
    if (off <= kPlace / 2 + kExtra) return current;
  }
  return int(std::lround(angle / kPlace)) % kWheelSlots;
}

}  // namespace skylanders::portal
