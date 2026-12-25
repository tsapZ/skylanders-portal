#pragma once

// Shared progress: all versions of one Skylander (Series 1 and 2, LightCore, Legendary, ...) have the same level, gold,
// basic upgrades and Heroic Challenges; each picks and buys its own upgrade path. The plain part, figure bytes in and figure bytes out: it opens no
// file, knows no portal and is not wired into the games yet.
//
// Shared, and how two figures come together:
//   - XP: the higher total. It never goes down in play.
//   - Gold: the first time the higher amount, after that what each figure gained or spent since the last merge. The higher
//     amount every time would give back what was just spent.
//   - Upgrades: every basic one any of them has, and the Soul Gem's.
//   - Path and the upgrades on it: each version's own, bought with the gold they share (the players' wish, 2026-12-25: the
//     versions' Wow Pows go with different paths). SharedRules::one_path shares them too: then the path is the one a figure
//     changed to since the last merge, else the one the versions had, the first time the one of the figure with the most XP
//     (Spyro's Adventure never lets go of a path, so a figure hardly played must not turn the one the player has raised),
//     and its upgrades are all that any of them has, both paths'.
//   - Heroic Challenges: every one of Spyro's Adventure's 32 that any of them has done, a bit each. Giants keeps its own
//     somewhere else on the figure, not found yet: those stay each figure's own.
//   - Wow Pow: only between figures of one year, as each year's figure has its own (Spyro's Series 2 "Fireslam", Series 3
//     "Magical Worm"; read from the games' character files 2026-12-24: twelve characters have two or three).
// Everything else on a figure stays its own: hat, nickname (SharedRules), owner, play time, dates, hero points, the element
// collection and the accolade rank.

#include <array>
#include <cstddef>
#include <cstdint>
#include <optional>
#include <span>

#include "portal/portal_device.h"

namespace skylanders::portal {

// Questions the players may still answer otherwise, one switch each: change the value here, and the help text in
// portal_rex/shared_progress_play.cpp says what it says.
struct SharedRules {
  // SuperChargers' eight remakes with a moveset of their own (Super Shot Stealth Elf, Hurricane Jet-Vac, ...: the table in
  // the .cpp). false: each is a Skylander of its own. true: a version of the one it remakes, for level and gold only, as
  // its upgrades are others.
  bool remakes_are_versions = false;
  // Hat and nickname. false: each figure keeps its own. true: the one changed last goes to all versions.
  bool hat_and_nickname = false;
  // The upgrade path. false: each figure has its own and buys the upgrades on it. true: one for all versions.
  bool one_path = false;
};
inline constexpr SharedRules kSharedRules{};

// The Skylander a toy id shares its progress as: Spyro for his own id, Dark Spyro's and Legendary Spyro's; a Swapper's
// halves are one each. nullopt for all that is left alone: an id the catalog doesn't know, vehicles (other fields),
// traps, items, and Imaginators' Senseis and creation crystals (their data is signed).
std::optional<uint16_t> SharedCharacter(uint16_t id, const SharedRules& rules = kSharedRules);

// Only with SharedRules::hat_and_nickname, else empty.
struct SharedLook {
  std::array<uint8_t, 4> hats{};  // Spyro's Adventure's, Giants', Swap Force's and SuperChargers' place on the figure
  std::array<uint8_t, 0x20> nickname{};

  bool operator==(const SharedLook&) const = default;
};

struct SharedProgress {
  uint32_t xp = 0;  // all games' parts together
  uint16_t gold = 0;
  uint8_t path = 0;         // 0 none chosen yet, 1 the first, 2 the second; the group's is 0 without SharedRules::one_path
  uint16_t upgrades = 0;    // the basic ones and the Soul Gem, as the game's upgrade bits
  std::array<uint8_t, 2> path_upgrades{};  // each path's, from bit 0
  uint16_t wow_pows = 0;    // bit n: the Wow Pow of the figures of year n (0 Spyro's Adventure, 1 Giants, ...)
  uint32_t heroic = 0;      // Spyro's Adventure's Heroic Challenges, a bit each; 0 for a later Skylander
  SharedLook look;

  bool operator==(const SharedProgress&) const = default;
};

enum class SharedState {
  kOk,
  kNeverPlayed,   // no save data yet: nothing to give, but it gets the others' progress
  kNotShared,     // SharedCharacter has none for it, or it isn't the same Skylander as the others
  kDamaged,       // save data without a whole area by the games' checksums: left alone
  kCryptoFailed,  // the crypto provider failed: nothing is known about it
};

// As the XP of SharedMember::seen: the figure gives nothing, whatever it holds, until it has been given the shared progress.
inline constexpr uint32_t kGivesNothing = 0xFFFFFFFF;

// Whether `p` has all the XP and all the upgrades `of` has.
bool HasAll(const SharedProgress& p, const SharedProgress& of);

// What a figure has of it, from its newest whole save areas; `progress`, and its play time in `seconds`, are only set for kOk.
SharedState ReadSharedProgress(const FigureData& data, SharedProgress& progress,
                               const SharedRules& rules = kSharedRules, uint32_t* seconds = nullptr);

struct SharedMember {
  FigureData data{};
  // On a portal: what it has counts, but its bytes are never changed. The game writes it from its own memory.
  bool on_portal = false;
  // What it had after the last merge; nullopt for a figure that wasn't in one. The caller keeps it between merges, and the
  // play time it had then.
  std::optional<SharedProgress> seen;
  uint32_t seen_seconds = 0;

  // Set by MergeSharedProgress.
  SharedState state = SharedState::kNotShared;
  bool changed = false;  // `data` is new and has to be saved
};

// Brings the versions of one Skylander together. `group`: what the last merge returned, nullopt for the first. `played`: the
// figure just played (the one taken off), if the caller knows; its path goes first. Returns what they share now, with the
// members' `data`, `seen`, `state` and `changed` set. nullopt, with nobody's `data` or `seen` changed, when there is nothing
// to share or the crypto provider fails.
//
// A figure whose XP went down since the last merge was reset in the game or is an older file. It gives nothing and gets the
// shared progress back. So does one with the same XP (all are at a level cap) that has less play time, less gold or fewer
// upgrades than then, and no new upgrade: an older file, not one that spent something. Less play time alone says nothing:
// Spyro's Adventure starts it anew on a figure it sees for the first time.
//
// Its own path a figure gets back too, from `seen`: no game takes one away but by a reset. Only a Skylander started over
// (kGivesNothing, and the shared XP is less than it has) begins without one, as the gold for it isn't spent any more.
//
// The values go into every whole save area, the older one too, so whichever the game takes holds them, and all of the
// area's checksums are made new. An area that isn't whole stays as it is. A figure that needs the second pair of areas
// (more than Spyro's Adventure's 33000 XP, the other path's upgrades, a Wow Pow) and has none gets its first one, as Giants
// makes it. A figure that has everything already isn't touched.
std::optional<SharedProgress> MergeSharedProgress(std::span<SharedMember> members,
                                                  const std::optional<SharedProgress>& group = std::nullopt,
                                                  std::optional<size_t> played = std::nullopt,
                                                  const SharedRules& rules = kSharedRules);

}  // namespace skylanders::portal
