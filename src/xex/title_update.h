#pragma once

// A game's title update (2026-12-14, Skylanders Imaginators 1.1.0: two new levels). An update changes the game's code,
// and a recompiled build carries the code it was made from, so the update has its own exe: built from a checkout whose
// rom\ holds the update's default.xexp beside its base disc's default.xex (cmake/game_xex.cmake UPDATES). The player
// puts the update's files (default.xexp and its archives\) into update\ beside rom\, never into rom\: the SDK applies
// a default.xexp next to the disc at every start, also in the exe made without the update, which it breaks.
//
// The disc list (SKYLANDERS_XEX_SHA256) carries "update=<exe>@<base SHA-256>@<update SHA-256>" per update exe, and the
// update's own exe also "own_update=<update SHA-256>". The exe made from the disc alone starts the update's exe
// (sibling_build.h) when the update folder's default.xexp is that update and the disc is its base; the update's exe
// mounts the update folder as update: (--update_data_root), where the SDK finds the patch.
//
// The update folder: --update_data_root when it is set, else update\ beside rom\ (TitleUpdateFolder). Every check below
// takes the folder the run mounts or would mount (code review 2026-12-15: the checks looked beside rom\ while the SDK
// mounted --update_data_root).

#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::xex {

struct TitleUpdateEntry {
  std::string exe;            // its file name beside this exe (".exe" on Windows already added)
  std::string base_sha256;    // the disc's default.xex it patches
  std::string update_sha256;  // its default.xexp
};

// The "update=" entries of a disc list; malformed ones are left out.
std::vector<TitleUpdateEntry> TitleUpdates(std::string_view list);

// This build's own update ("own_update="), lowercase; empty for a build made from the disc alone.
std::string OwnTitleUpdate(std::string_view list);

// Where the player puts the update's files: update\ beside the rom folder.
std::filesystem::path TitleUpdateFolder(const std::filesystem::path& rom);

struct TitleUpdateChoice {
  std::string exe;      // the update's exe to start instead of playing here; empty: play here
  std::string note;     // for the log: what the folder holds and why it is or isn't used; empty without a default.xexp
  std::string problem;  // for the player, and the game stops: the folder is mounted (`mounted`) and holds an update
                        // this exe can't hand over, which the SDK would apply to this exe's code
};

// For a build made from the disc alone: the update folder's default.xexp is an update the list has an exe for, made
// for this disc (`xex_sha256`: the disc's default.xex, VerifyXex's actual_sha256) and not this exe itself (`own_exe`:
// this exe's file name). Any other update there is named in the note and the game plays without it; when the folder
// is mounted (--update_data_root given), that is a problem instead.
TitleUpdateChoice ChooseTitleUpdate(const std::filesystem::path& update_folder, std::string_view xex_sha256,
                                    std::string_view list, std::string_view own_exe, bool mounted);

// For an update's own exe: what keeps it from running (no default.xexp in the update folder, another update there, a
// disc it isn't made for, a build whose own update isn't among its entries), as a message for the player; empty when
// all is right. `game` names the game for the message.
std::string OwnTitleUpdateProblem(const std::filesystem::path& update_folder, std::string_view xex_sha256,
                                  std::string_view list, std::string_view game);

// For every build: a default.xexp in the rom folder, as a message for the player; empty without one, or when it is
// this build's own update. The SDK applies a patch beside the disc's default.xex to whatever exe runs (user_module.cpp),
// and recompiled code matches only the exe it was made from: the update there breaks the game without its own exe.
std::string RomTitleUpdateProblem(const std::filesystem::path& rom, std::string_view list, bool german = false);

}  // namespace skylanders::xex
