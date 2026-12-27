#include "portal/swap_wheel.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <tuple>

namespace skylanders::portal {

namespace {
constexpr float kPi = 3.14159265358979f;
constexpr float kReach = 0.5f;    // how far out the stick must be to choose
constexpr float kExtra = 6.0f;    // degrees past the border before the current place is left
constexpr float kPlace = 360.0f / kWheelSlots;

// By name whatever its letters' case, an Imaginator's is as the player typed it; then by key, so the order is always one.
bool ByName(const WheelFigure& a, const WheelFigure& b) {
  const auto small = [](unsigned char c) { return c >= 'A' && c <= 'Z' ? c + 32 : int(c); };
  const auto less = [&](unsigned char x, unsigned char y) { return small(x) < small(y); };
  if (std::lexicographical_compare(a.name.begin(), a.name.end(), b.name.begin(), b.name.end(), less)) return true;
  if (std::lexicographical_compare(b.name.begin(), b.name.end(), a.name.begin(), a.name.end(), less)) return false;
  return a.key < b.key;
}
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

std::vector<WheelPage> WheelPages(const std::vector<WheelFigure>& figures) {
  std::map<int, std::map<std::string, WheelFigure>> groups;  // group -> character -> who stands for it
  for (const WheelFigure& figure : figures) {
    if (figure.key.empty()) continue;
    const auto [it, first] = groups[figure.group].try_emplace(figure.character, figure);
    if (first) continue;
    WheelFigure& best = it->second;
    const uint64_t used = std::max(best.used, figure.used);  // the character's, whichever version it was
    const auto rank = [](const WheelFigure& f) { return std::make_tuple(f.picked, f.free, f.changed); };
    if (rank(figure) > rank(best) || (rank(figure) == rank(best) && figure.key < best.key)) best = figure;
    best.used = used;
  }
  std::vector<WheelPage> pages;
  for (const auto& [group, characters] : groups) {
    std::vector<WheelFigure> in;
    for (const auto& [character, figure] : characters) in.push_back(figure);
    std::sort(in.begin(), in.end(),
              [](const WheelFigure& a, const WheelFigure& b) { return a.used != b.used ? a.used > b.used : ByName(a, b); });
    const size_t most = size_t(kWheelSlots) * size_t(group >= kWheelExtras ? kWheelExtraPages : 1);
    if (in.size() > most) in.resize(most);
    std::sort(in.begin(), in.end(), ByName);
    for (size_t i = 0; i < in.size(); ++i) {
      if (i % kWheelSlots == 0) pages.push_back({group, {}});
      pages.back().slots[i % kWheelSlots] = in[i].key;
    }
  }
  return pages;
}

int TurnPage(int page, int by, int pages) {
  if (pages <= 1) return 0;
  return ((page + by) % pages + pages) % pages;
}

}  // namespace skylanders::portal
