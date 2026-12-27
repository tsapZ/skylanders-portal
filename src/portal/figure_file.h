#pragma once

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "portal/portal_device.h"

namespace skylanders::portal {

// Reads a raw figure dump: exactly kFigureSize (1024) bytes, 64 blocks of 16. Returns nullopt if the
// path is not a regular file or its size is anything else. The file is only read, never modified.
std::optional<FigureData> LoadFigureFile(const std::filesystem::path& path);

// The same for a list of all figure files, whose time and size the folder's listing gave already: a file that has both as
// at the last reading is not opened again. Opening is what takes long: the portal menu read some 600 files twice every
// time it came up, 3.5 s on a PC that was busy with other things (a virus scanner looks at each). A file written in the
// last seconds is always read: a USB stick's times are only good to 2 s. Any thread.
std::optional<FigureData> LoadFigureFileKept(const std::filesystem::path& path, std::filesystem::file_time_type mtime,
                                             std::uintmax_t size);

// Atomically writes `data` to `path`: writes to a temporary file next to it, then renames the
// temporary file over `path`. A crash or power loss mid-save leaves the original file untouched
// rather than a half-written one. Returns false, and leaves `path` unchanged, if either step fails
// (for example the parent directory does not exist); the temporary file is cleaned up either way.
// Another program may have `path` open for a moment (a sync tool, a virus scanner): the rename is
// tried again for about 0.2 s then. `failure` (may be null) gets what went wrong.
enum class SaveFailure {
  kNone,
  kFolder,    // no new file can be made in the folder (Windows' Controlled folder access, no rights, no such folder)
  kFull,      // the disk is full
  kReadOnly,  // `path` is read-only (Windows 11 replaces it all the same)
  kInUse,     // `path` can't be replaced, most likely open in another program
};
struct SaveError {
  SaveFailure what = SaveFailure::kNone;
  int code = 0;  // the system's error number, for the log
};
// `tries`: how often the replacing is tried, 50 ms apart, while another program has the file open. `on_disk`: the bytes are
// on the disk before the file is replaced, so a power cut can't leave a file of zeros. Not for what a game writes in play:
// it saves several times a second and stands meanwhile, and a hard disk takes 10 to 30 ms for it.
bool SaveFigureFileAtomic(const std::filesystem::path& path, const FigureData& data, SaveError* failure = nullptr,
                          int tries = 5, bool on_disk = false);

// Waits until what was written to `path` is on the disk, for a file SaveFigureFileAtomic wrote without `on_disk`. Takes a while on
// a hard disk: not on the game's thread. Another save can replace the file meanwhile.
bool FlushFigureFile(const std::filesystem::path& path);

// Whether a file's name makes it a figure file, any case: ".dump" (ours), ".sky" (RPCS3's, Dolphin's
// and Cemu's virtual figures, the same 1 KB of toy data; Core of Light #88), ".bin" (a raw NFC
// dump) or ".dmp" (dump tools' other name for the raw 1 KB; Core of Light Discussions #79). Core of
// Light counts the same files through this function. The size is checked where the file is read
// (LoadFigureFile): a .dmp of any other size (a crash dump) is no figure.
bool IsFigureFileName(const std::filesystem::path& path);

// Backups of figure files, so a bad write or a mistake doesn't cost a figure's progress (level,
// gold, upgrades live in the file). The folder of `file`'s backups: Backups\Figures next to the
// figures folder in use (`figures_dir`; normally the data folder's Figures, a test's own copy in a
// scripted run), followed by the file's path under it without ".dump" (Giants\Tree Rex), another
// kind with its extension in brackets (Giants\Tree Rex (sky)), so "Tree Rex.dump" and "Tree Rex.sky"
// side by side keep their own backups; or Backups\Figures\Other\<name> for a file elsewhere. Outside
// the figures folder on purpose: the portal menu reads every figure-sized file under it.
inline constexpr int kFigureBackups = 10;
std::filesystem::path FigureBackupDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir);
// The local date and time as the copies are named after, without an extension: "2026-11-02 15-04-05".
std::string FigureBackupName();
// Copies `file` as it is now into `backup_dir` as <name> (default: the local date and time,
// "2026-11-02 15-04-05.dump") and deletes the oldest copies there beyond `keep`, never the new one: with a clock that
// went back it sorts before the others. A negative `keep`: all stay. Returns the copy's path, or empty when `file` doesn't
// exist or the copy failed. Never throws.
std::filesystem::path BackUpFigureFile(const std::filesystem::path& file, const std::filesystem::path& backup_dir,
                                       int keep = kFigureBackups, std::string_view name = {});
// Whether the copy `a` was made before `b`, by their file names: the time, then the number of one made in the same second
// ("<time>.dump", "<time> (2).dump", ...). Compared as plain text the second would come before the first.
bool OlderFigureBackup(const std::filesystem::path& a, const std::filesystem::path& b);
// The copies in `backup_dir`, newest first (OlderFigureBackup): only *.dump files of exactly
// kFigureSize bytes. Empty when the folder doesn't exist. Never throws.
std::vector<std::filesystem::path> ListFigureBackups(const std::filesystem::path& backup_dir);
// Puts the copy `backup` back as `file`: reads it first (false, nothing changed, if it isn't a
// figure file), then backs up `file` as it is now into `backup_dir` (BackUpFigureFile, so the
// restore can be undone; false, nothing changed, if that fails), then writes the copy's bytes over
// `file` with SaveFigureFileAtomic. A `file` that doesn't exist is just written. Backing up may
// delete the oldest copy, which can be `backup` itself: its bytes are in `file` then. Never throws.
bool RestoreFigureBackup(const std::filesystem::path& backup, const std::filesystem::path& file,
                         const std::filesystem::path& backup_dir);

// Reads the Skylander id / variant a figure's bytes encode: little-endian uint16 at a fixed
// offset (0x10 for id, 0x1C for variant). Never fails -- any 1024-byte figure has these bytes.
uint16_t ReadFigureId(const FigureData& data);
uint16_t ReadFigureVariant(const FigureData& data);
// Whether the checksum over the toy's own blocks (0 and 1: serial, id, variant) is right, as on every real toy and every
// made one. 1024 zeros, a file after a power cut, would else be a Whirlwind (id 0).
bool IsWholeTag(const FigureData& data);

// Builds a blank, valid figure for `id`/`variant`: correct manufacturer bytes, id, variant, CRC,
// and Mifare sector-trailer access bits (see docs/architecture.md, "Figures"). The 4-byte serial is normally
// random; the explicit-serial overload exists so callers (tests) can get a deterministic result.
FigureData CreateBlankFigure(uint16_t id, uint16_t variant);
FigureData CreateBlankFigure(uint16_t id, uint16_t variant, std::array<uint8_t, 4> serial);

// Returns a path under `dir` for `name` that does not currently exist: "<name>.dump", or
// "<name> (2).dump", "<name> (3).dump", ... on collision. Never creates `dir`, the returned path,
// or anything else -- it only picks a name.
std::filesystem::path UniqueFigurePath(const std::filesystem::path& dir, std::string_view name);

}  // namespace skylanders::portal
