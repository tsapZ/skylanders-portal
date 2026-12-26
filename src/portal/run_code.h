#pragma once
// A run's settings as a short code to share (the owner, 2026-12-26): "COL-7K2M9-QX4TB-1". Who puts it in plays by the same
// rules, on wish with the same luck too. The code has the settings of the page "Game mode" and nothing else, no player, no
// figure and no save. Plain text work without the menu or the settings, so it is unit-tested (tests/run_code_test.cpp); the
// portal menu and the launcher use the same functions.
//
// Made to last: every setting has a number of its own, for good, and a code names only what differs from the value the
// setting had when it got its number. So an old code still means the same in a version with more settings, and a new code
// with a setting this version doesn't know says so (RunCode::unknown) instead of quietly being another challenge.

#include <cstdint>
#include <optional>
#include <string>
#include <string_view>

#include "portal/run_logic.h"

namespace skylanders::portal::run {

struct RunCode {
  // Every setting of kModeSettings with its value, the ones the code doesn't name at the value it leaves them at.
  ModeValues values;
  // RunState::seed, who is in which Soul Gem; 0: the run draws its own.
  uint32_t seed = 0;
  // Settings of a newer version in it: the run would not be the one that was shared.
  int unknown = 0;
};

// The code for `values` (names of kModeSettings; others are left out). `seed` 0: without the same luck.
std::string MakeRunCode(const ModeValues& values, uint32_t seed = 0);

// The run `text` says. Capitals or not, with or without the dashes, O for 0 and I or L for 1, spaces or quotation marks
// around it: as people copy it out of a chat. Nothing for a code with a mistake in it (its last letters check the others),
// a text without a code, or a value no version has.
std::optional<RunCode> ReadRunCode(std::string_view text);

}  // namespace skylanders::portal::run
