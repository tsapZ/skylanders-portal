#pragma once
// "No healing": how much health each Skylander has left, kept across levels (portal_rex/no_healing.h puts it to work).
// Plain logic, no menu, no settings, no ReXGlue: unit-tested in tests/health_ledger_test.cpp.
//
// The entry is a share of the Skylander's maximum (0 to 1) and stays one: it is never made from the points again, so a
// maximum that grows and shrinks (level-up, hat) or a game that rounds doesn't move it. Only a loss lowers it. The key is the
// toy's serial number, so two copies of one character count apart; a swapper has two, one per half, and the lower entry counts,
// so changing a half heals nobody.
//
// The way back: at every level change whoever has less than a quarter gets a quarter, the fallen ones too. Then falling on
// purpose is never better than staying alive, and nobody is ever stuck.

#include <cstddef>
#include <cstdint>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>

namespace skylanders::portal::run {

// What a level change brings everybody up to.
constexpr double kHealthFloor = 0.25;

// The points `left` of `max` stands for: rounded, but at least 1 for anybody not fallen.
int32_t HealthPoints(double left, int32_t max);
// The health to set when the game wants `wanted` of `max`: never more than `left` allows.
int32_t AllowedHealth(int32_t wanted, int32_t max, double left);

// One game's Skylanders. Not thread-safe.
class HealthLedger {
 public:
  // The share left of the Skylander with these serial numbers (0: no number, left out); nothing when it never lost any.
  std::optional<double> Left(std::span<const uint32_t> serials) const;

  // It has `share` of its maximum left. True when that changed an entry; a higher share than known changes nothing.
  bool Lost(std::span<const uint32_t> serials, double share);

  // The game lets a fallen one stand up again within a level (its own second life): it gets a quarter, too. True when it had
  // less. Who is fallen stays the game's word; without this it would stand there with no health.
  bool Back(std::span<const uint32_t> serials);

  // Another level starts: how many got a quarter back.
  size_t LevelChanged();

  size_t size() const { return left_.size(); }

  // The file has all games' lines. Load takes `game`'s, Save gives `before` back with `game`'s lines replaced and the other
  // games' kept. A text that isn't whole (cut off, or something else) counts as empty in both.
  void Load(std::string_view text, std::string_view game);
  std::string Save(std::string_view before, std::string_view game) const;

 private:
  std::map<uint32_t, double> left_;  // sorted, so the file only changes where something changed
};

// Whether a health file came through whole: its first line and its last one are there.
bool IsWholeHealthText(std::string_view text);

}  // namespace skylanders::portal::run
