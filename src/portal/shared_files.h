#pragma once

// Shared progress (shared_progress.h) with the figure files: which files are versions of one Skylander, what each had the last
// time, and the change itself.
//
// Only the file about to go on a portal is changed, never another one: the others count with what is in them, and get the
// progress when it is their turn. So a version nobody plays keeps its bytes, and nothing changes behind a game's back.
//
// shared_progress.txt, next to the figures and so one for each profile and all six games, holds per Skylander what its
// versions share and per file what it had when it was last counted. Without it the next time is like the first: nothing is
// lost, but gold spent since can come back. The order of a change, so a crash or power cut in between counts no gold twice:
//   1. a copy of the file: before its first change ever into Backups\Shared progress (never deleted), before every other
//      one into Backups\Shared progress changes (the last ten; not into Backups\Figures, where they would push out the
//      older ones a game made)
//   2. the note: what it has now and what it is to have
//   3. the file, replaced in one step
//   4. the note: what it has
// A note left at 2 is settled at the next change, by which of the two the file holds. When 3 fails the note goes back to
// what the file has. Notes that are damaged stop the sharing until the player deletes them, as nobody knows any more who was
// left out on purpose.

#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <vector>

#include "portal/figures_folder_use.h"
#include "portal/portal_device.h"
#include "portal/shared_progress.h"

namespace skylanders::portal {

// What is in shared_progress.txt.
struct SharedNotes {
  struct File {
    uint16_t character = 0;
    uint32_t uid = 0;                       // the toy's serial number: another figure under the same name is a new one
    std::optional<SharedProgress> counted;  // what it had when it was last counted; nothing: never played then
    std::optional<SharedProgress> target;   // what it was about to get, when that wasn't confirmed
    bool left_out = false;                  // it keeps its own progress (LeaveOutOfSharedProgress)
    uint32_t seconds = 0;                   // its play time then: an older file has less (MergeSharedProgress)
  };
  std::map<uint16_t, SharedProgress> characters;
  std::map<std::string, File> files;  // by the path under the figures folder, UTF-8 with "/"
};
// nullopt for the notes of a newer version, which are left alone, and with `damaged` set for a text that isn't whole.
std::optional<SharedNotes> ParseSharedNotes(std::string_view text, bool* damaged = nullptr);
std::string SharedNotesText(const SharedNotes& notes);
std::filesystem::path SharedNotesFile(const std::filesystem::path& figures_dir);

// Whether a file can take part: a figure file under the figures folder, but not the copy of a real toy. Those are in the
// folder "real", and wherever they are moved their name ends in the toy's serial number. Nor a file without a whole tag
// (IsWholeTag).
bool IsSharedFile(const std::filesystem::path& file, const FigureData& data, const std::filesystem::path& figures_dir);

// The folder of a file's copy from before its first change: as FigureBackupDir, in Backups\Shared progress.
std::filesystem::path SharedFirstCopyDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir);
// The folder of its copies from before the later changes, the newest kFigureBackups: Backups\Shared progress changes.
std::filesystem::path SharedChangeCopyDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir);
// The copies of a figure, for a list to restore from. The first one is found by the figure's serial number and id, so also
// after its file was renamed or moved.
struct SharedCopies {
  std::filesystem::path first;                 // empty: never changed
  std::vector<std::filesystem::path> changes;  // newest first
};
SharedCopies ListSharedCopies(const std::filesystem::path& file, const std::filesystem::path& figures_dir);

enum class ShareResult {
  kNothing,    // no Skylander that shares, no other version of it, or no progress yet
  kUpToDate,   // it has everything already
  kChanged,    // it got the others' progress
  kLeftOut,    // it keeps its own progress
  kInUse,      // it is on the portal
  kOtherGame,  // another game runs on the same figures (or the folder's locks don't work)
  kNoCopy,     // no copy could be made before the change
  kFailed,     // a file couldn't be read or written; the figure is as it was
  kNotesDamaged,  // shared_progress.txt is damaged: nothing is shared until it is deleted
};

struct ShareReport {
  ShareResult result = ShareResult::kNothing;
  std::optional<SharedProgress> before, now;  // of the figure; `before` empty for one never played
  size_t versions = 0;                        // files that count, it included
  std::optional<FigureData> written;          // kChanged: the file's new bytes, for the portal
};

struct ShareOptions {
  std::filesystem::path figures_dir;
  // The files on this game's portal, those whose last write is still on its way to the file included.
  std::vector<std::filesystem::path> in_use;
  SharedRules rules = kSharedRules;
};

// Brings `file`, which is about to go on the portal, up to what its Skylander's versions share, and counts what they gained
// and spent since the last time. `use` is this game's place in the folder. Reads every figure file of the folder whose time
// or size changed since the last look (LoadFigureFileKept). One thread at a time.
ShareReport ShareInto(const std::filesystem::path& file, FiguresFolderUse& use, const ShareOptions& options);

// A figure restored from a backup keeps what the backup had: it neither gives nor gets until it is taken back in, and then
// comes in as a new one does. Nothing happens, and true comes back, when there are no notes yet or it isn't a figure that
// shares. False: the notes couldn't be written. `also_first`: also when there are no notes yet (a game with the setting on:
// the figure would else get the others' progress the first time).
bool LeaveOutOfSharedProgress(const std::filesystem::path& file, FiguresFolderUse& use,
                              const std::filesystem::path& figures_dir, bool also_first = false);
// The same for a program that isn't a game (the launcher): `files` of one figures folder, right after it put back, reset or
// replaced them. It takes a place in the folder only for that long. `also_first`: true when a game that uses this folder has
// portal_shared_progress on; without it nothing is made in a folder that has no notes. False: at least one of them couldn't
// be left out.
bool LeaveOutOfSharedProgress(std::span<const std::filesystem::path> files, const std::filesystem::path& figures_dir,
                              bool also_first = false);
bool TakeBackIntoSharedProgress(const std::filesystem::path& file, FiguresFolderUse& use,
                                const std::filesystem::path& figures_dir);
bool IsLeftOutOfSharedProgress(const std::filesystem::path& file, const std::filesystem::path& figures_dir);
// Whether this figure's Skylander has shared progress already, left out or not.
bool IsSharedSkylander(const std::filesystem::path& file, const std::filesystem::path& figures_dir);
// Start over for one Skylander: what this figure has is the shared progress from now on, also where it is less. The other
// versions give nothing more and get it as they go on, except those left out. Only the notes change here; every file has
// its copy made as always. False: not a figure that shares, or the notes couldn't be written.
bool ShareOnlyThis(const std::filesystem::path& file, FiguresFolderUse& use, const std::filesystem::path& figures_dir,
                   const SharedRules& rules = kSharedRules);

// For the menus: the figures as they would be on the portal. `files` holds every figure file with its bytes; those that share
// get the bytes ShareInto would give them. Nothing is written.
struct SharedView {
  std::filesystem::path path;
  FigureData data{};
  bool changed = false;
};
void ShowShared(std::span<SharedView> files, const std::filesystem::path& figures_dir,
                const SharedRules& rules = kSharedRules);

}  // namespace skylanders::portal
