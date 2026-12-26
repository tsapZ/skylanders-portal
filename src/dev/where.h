// Where the player is, for problem reports. A game reports its level and player 1's position from
// its own thread (every frame is fine); the log gets a "Where:" line once a new level has its
// player, every five minutes of play when the player moved, at a crash and with a problem note. So
// a player's log says where a problem happened, and a test run can go back there without the
// player's save.

#pragma once

#include <cstdint>
#include <string>
#include <string_view>

namespace skylanders::dev {

// The level's name and, if the level has a player yet, player 1's position (x, y, z as the game
// keeps them).
void ReportPlace(const std::string& level, bool has_player, float x, float y, float z);

// "Level_014 at -10.71 -2.04 22.70", "Level_014 (no player)", or empty before the first report.
// Safe from any thread, also at a crash.
std::string PlaceText();

// The level of the last report ("Level_014"), or empty before the first. Any thread.
std::string CurrentLevel();

// How often a level began so far: goes up when a report names another level than the last one with a name, so coming back
// to a level is seen although its name is the same, and when the game says that the level starts again. Any thread.
uint32_t LevelVisits();

// The same level begins once more: started again from the pause menu or after everybody fell, also at its checkpoint, or
// left for a title that reports no level. No report shows that, so the game tells it, once for each start, with a word on
// how it knows (for the log). A respawn, a swap or a join is no start. The next "Where:" line comes as in a new level.
// From the thread that calls ReportPlace. Nothing before the first level.
void LevelStartedAgain(const char* why);

// Whether the last report had player 1 in a level (not the title, its menus or a load). Any thread, cheap (the
// co-op guest's pad stays mute without it: portal_menu_input.cpp).
bool HasPlayer();

// Called with player 1's position at every report that has one, on the thread that calls ReportPlace: every frame of play,
// so keep it short (portal_rex/save_net.cpp). One, set before the game runs.
void SetPlayWatcher(void (*watcher)(float x, float y, float z));

// Logs the "Where:" line now, with the reason ("crash", "problem note"); nothing before the first
// report.
void LogPlace(const char* why);

// For a game that names its level after the level archive it opened last (Swap Force,
// SuperChargers, Imaginators keep each level in one archive): `name_of` turns a path the game
// opened ("game:\archives\Level_503.pak") into the level's name, or "" for any other file. Called
// for every file the game opens (the SDK's rex::filesystem open observer), on the thread that
// opened it (through portal_rex/file_watch.h, which shares that observer). Set it once, before the
// game runs.
void WatchLevelArchives(std::string (*name_of)(std::string_view path));

// The same for a level archive the game opens inside another archive, which no file open names (Imaginators' title
// update keeps Level_515 and Level_516 in update.pak, 2026-12-15): the game's own path for it, from a hook where the
// game builds that path; WatchLevelArchives' `name_of` decides as for a file. Any thread.
void NoteArchiveOpened(std::string_view path);

// The level of the last level archive the game opened ("" before the first), for ReportPlace.
std::string ArchiveLevel();

// Whether `level` is the level now and has its player: in a game with WatchLevelArchives a player first seen
// after that level's archive opened (the old level's player is still reported while the new archive loads),
// elsewhere CurrentLevel() == level. Any thread (the input script's "waitfor level:<name>").
bool LevelReady(const std::string& level);

// For a game that sees each player once a frame without knowing which one is player 1 (the
// per-player checks of Swap Force, SuperChargers and Imaginators): `who` the player's object, its
// position, and whether that is relative to something it stands in or on (a vehicle). The first
// of the players reported in the last half second counts as player 1; its reports go to
// ReportPlace with ArchiveLevel() as the level, from a second after it came. From the game's
// thread.
void ReportPlayerFrame(uint32_t who, float x, float y, float z, bool relative);

}  // namespace skylanders::dev
