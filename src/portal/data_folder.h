#pragma once

// The one folder the Skylanders games keep their data in (the owner's call, 2026-10-24): by default
// Documents\Skylanders, or the folder picked in Core of Light, with
//
//   Figures\  Pictures\  Textures\     shared by every game
//   Spyro's Adventure\  Giants\  ...   each game's saves, achievements and shader cache
//
// Before, each game had a folder of its own in Documents (Documents\ssarecomp, ...). A game or the
// launcher copies that over once; the old folder stays, with a note in it, until the launcher has
// asked whether it may go. No ReXGlue here: the launcher uses it as well as the games.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <string>
#include <string_view>

namespace skylanders {

// Documents (the shell's known folder, so a moved Documents folder counts).
std::filesystem::path DocumentsFolder();
// Pictures (the shell's known folder; on Linux the desktop's, user-dirs.dirs); empty if there is none.
std::filesystem::path PicturesFolder();
// A folder out of the text of a user-dirs.dirs, by its name there ("XDG_PICTURES_DIR"); empty when it isn't named, names
// no whole path, or is the home folder itself, which stands for "none" there.
std::string XdgFolder(std::string_view dirs, std::string_view name, const std::string& home);
// Documents\Skylanders.
std::filesystem::path DefaultDataFolder();
// Where a picked data folder is written down for every game: %APPDATA%\Skylanders\data-folder.txt,
// one line, UTF-8. Not there: the default.
std::filesystem::path DataFolderPointer();
// Portable data (Core of Light #47, a stick that goes from PC to PC): the folder of the running
// executable or one up to three folders above it (a game in <Core of Light>\Games\<game>) that
// holds kPortableMarker; empty if none. Its data folder is "Skylanders" in it, whatever the drive.
// Not portable.txt: that one marks Core of Light's ZIP (#46), whose data stays in Documents.
inline constexpr const char* kPortableMarker = "portable-data.txt";
std::filesystem::path PortableFolder();
// The folder the program itself is in; empty when it can't be told.
std::filesystem::path ProgramFolder();
// The data folder: the portable one, else the pointer's, else Documents\Skylanders.
std::filesystem::path DataFolder();
// Writes the pointer (or removes it for the default folder); false if it couldn't.
bool SetDataFolder(const std::filesystem::path& folder);

// A game's folder in the data folder, by its name ("Spyro's Adventure", "Giants", "Swap Force",
// "Trap Team", "SuperChargers", "Imaginators"), and whether a folder name is one of them.
bool IsGameFolderName(const std::filesystem::path& name);
// The game folder's name for a game's executable name ("ssarecomp" -> "Spyro's Adventure"); empty
// for one it doesn't know.
std::string_view GameFolderForExe(std::string_view exe_name);

// The folder with Figures, Pictures and Textures for a game's user data: the data folder for a game
// folder in it (Documents\Skylanders\Giants -> Documents\Skylanders, also a profile's
// ...\Profiles\<id>\Giants -> ...\Profiles\<id>); else, as before, "Skylanders" next to it
// (Documents\giantsrecomp -> Documents\Skylanders; a test copy keeps its own).
std::filesystem::path SharedBase(const std::filesystem::path& user_data_root);

// The note a copy leaves in the old folder (its first line is the new folder).
inline constexpr const char* kMovedNote = "MOVED_TO.txt";

struct CopyResult {
  bool ok = false;
  size_t files = 0;
  uintmax_t bytes = 0;
  std::string error;  // UTF-8, empty when ok
};
// The data folder claim's lock file on Linux (one_copy.cpp): made in the folder before anything is copied there.
inline constexpr const char* kClaimLock = ".one_copy.lock";
// Whether `folder` is still to be filled: not there, or holding nothing but the claim's lock file (Linux; code
// review 2026-12-15: the claim made the folder first, and every copy into it was skipped).
bool UnusedFolder(const std::filesystem::path& folder);
// Copies every file under `from` to `to`, which must be unused (UnusedFolder): first into `to` + ".partial",
// renamed to `to` once each file is there with its size, so `to` is either complete or absent. A `to` holding the
// claim's lock (Linux) is copied into directly and emptied again but for the lock when the copy fails. Lock files
// under `from` aren't copied; a `to` inside `from` is refused.
// `on_file` (optional) hears each file before it is copied, for a progress display.
CopyResult CopyFolderVerified(const std::filesystem::path& from, const std::filesystem::path& to,
                              const std::function<void(const std::filesystem::path&)>& on_file = {});
// Whether each file under `old_dir` is under `new_dir` too (before the old one may be deleted), and none is newer than the one there: a
// game that ran during the copy, or an older version of it, may have gone on saving in the old place.
bool AllFilesThere(const std::filesystem::path& old_dir, const std::filesystem::path& new_dir);
// Leaves the note in `old_dir` that it was copied to `new_dir`.
void WriteMovedNote(const std::filesystem::path& old_dir, const std::filesystem::path& new_dir);

}  // namespace skylanders
