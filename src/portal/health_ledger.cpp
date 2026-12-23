#include "portal/health_ledger.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <system_error>

namespace skylanders::portal::run {
namespace {

// The file: kFirst, a line per Skylander "<serial, 8 hex digits> <millionths left> <game>", kLast. Millionths and not a decimal
// number: no comma or point to get wrong.
constexpr std::string_view kFirst = "health=1\n";
constexpr std::string_view kLast = "end\n";
constexpr double kWhole = 1'000'000;

struct Line {
  uint32_t serial = 0;
  uint32_t millionths = 0;
  std::string_view game;
};

template <typename T>
bool Number(std::string_view text, int base, T& out) {
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out, base);
  return !text.empty() && error == std::errc() && end == text.data() + text.size();
}

std::optional<Line> ParseLine(std::string_view text) {
  const size_t first = text.find(' ');
  const size_t second = first == std::string_view::npos ? first : text.find(' ', first + 1);
  if (second == std::string_view::npos) return std::nullopt;
  Line line;
  line.game = text.substr(second + 1);
  if (!Number(text.substr(0, first), 16, line.serial) || !line.serial) return std::nullopt;
  if (!Number(text.substr(first + 1, second - first - 1), 10, line.millionths) || line.millionths > uint32_t(kWhole)) {
    return std::nullopt;
  }
  return line;
}

// The lines between the first and the last one of a whole text; none for any other.
template <typename F>
void ForEachLine(std::string_view text, F&& take) {
  if (!IsWholeHealthText(text)) return;
  text.remove_prefix(kFirst.size());
  text.remove_suffix(kLast.size());
  while (!text.empty()) {
    const size_t end = text.find('\n');
    take(text.substr(0, end));
    text.remove_prefix(end + 1);  // every line has its end: IsWholeHealthText
  }
}

}  // namespace

int32_t HealthPoints(double left, int32_t max) {
  if (left <= 0 || max <= 0) return 0;
  return std::clamp(int32_t(std::lround(left * max)), 1, max);
}

int32_t AllowedHealth(int32_t wanted, int32_t max, double left) { return std::min(wanted, HealthPoints(left, max)); }

std::optional<double> HealthLedger::Left(std::span<const uint32_t> serials) const {
  std::optional<double> left;
  for (const uint32_t serial : serials) {
    const auto it = left_.find(serial);  // 0 is never in it
    if (it != left_.end()) left = std::min(left.value_or(1), it->second);
  }
  return left;
}

bool HealthLedger::Lost(std::span<const uint32_t> serials, double share) {
  if (!(share < 1)) return false;  // so that a NaN from the game counts as nothing lost
  share = std::max(share, 0.0);
  bool changed = false;
  for (const uint32_t serial : serials) {
    if (!serial) continue;
    const auto [it, added] = left_.emplace(serial, share);
    if (!added && it->second <= share) continue;
    it->second = share;
    changed = true;
  }
  return changed;
}

bool HealthLedger::Back(std::span<const uint32_t> serials) {
  bool changed = false;
  for (const uint32_t serial : serials) {
    const auto it = left_.find(serial);
    if (it == left_.end() || it->second >= kHealthFloor) continue;
    it->second = kHealthFloor;
    changed = true;
  }
  return changed;
}

size_t HealthLedger::LevelChanged() {
  size_t raised = 0;
  for (auto& [serial, left] : left_) {
    if (left >= kHealthFloor) continue;
    left = kHealthFloor;
    ++raised;
  }
  return raised;
}

bool IsWholeHealthText(std::string_view text) {
  if (!text.starts_with(kFirst)) return false;
  text.remove_prefix(kFirst.size());
  return text == kLast || (text.ends_with(kLast) && text[text.size() - kLast.size() - 1] == '\n');
}

void HealthLedger::Load(std::string_view text, std::string_view game) {
  left_.clear();
  ForEachLine(text, [&](std::string_view raw) {
    const std::optional<Line> line = ParseLine(raw);
    if (line && line->game == game) left_[line->serial] = line->millionths / kWhole;
  });
}

std::string HealthLedger::Save(std::string_view before, std::string_view game) const {
  std::string out(kFirst);
  ForEachLine(before, [&](std::string_view raw) {
    const std::optional<Line> line = ParseLine(raw);
    // A line this version can't read stays too, it may be a newer one's.
    if (!line || line->game != game) out.append(raw).push_back('\n');
  });
  for (const auto& [serial, left] : left_) {
    char number[32];
    std::snprintf(number, sizeof(number), "%08X %u ", unsigned(serial), unsigned(std::lround(left * kWhole)));
    out.append(number).append(game).push_back('\n');
  }
  return out.append(kLast);
}

}  // namespace skylanders::portal::run
