#pragma once

// One copy of a game per data folder. A problem report (Core of Light #241, 2026-12-13) had Spyro's Adventure
// running twice at once on the same saves, one copy started by the launcher and one from elsewhere; nothing stopped
// it. Two copies write the same save files over each other, both open a USB portal and both play sound. The claim
// lasts as long as the process holds it: on Windows a named object that ends with its last handle, on Linux a flock
// that ends with its file.

#include <cstdint>
#include <filesystem>
#include <string>

namespace skylanders {

// The name a data folder's claim goes by: the same for every spelling of one folder ("/" or "\", "." and ".."
// parts, a trailing separator, on Windows upper or lower case in ASCII letters), different for different folders.
std::string OneCopyName(const std::filesystem::path& data_folder);

struct OneCopyClaim {
  // This process holds the folder now. Also true when the claim could not be made at all (no named object, no lock
  // file): the game runs then, as it did before the claim existed.
  bool ours = true;
  // The process that holds it, when another one does (Windows; 0 when it isn't known yet, or when that copy runs
  // with more rights and its claim can't be read).
  uint32_t other_pid = 0;
  // Windows: the holder runs with more rights (as administrator), its claim can't be opened: no process id, so no
  // window to look for either (code review 2026-12-14).
  bool denied = false;
};

// Claims `data_folder` for this process and keeps the claim until the process ends (or ReleaseDataFolders). A
// second claim of the same folder, from another process or from this one, finds it taken.
OneCopyClaim ClaimDataFolder(const std::filesystem::path& data_folder);

// Gives up every claim this process holds, for good: a later ClaimDataFolder here claims nothing and says "ours".
// For a game that hands over to its other build's exe (xex/sibling_build.h) and only waits for it from then on: that
// exe claims the folder itself. Found 2026-12-14: SuperChargers' French / Dutch / Nordic exe met the claim of the
// exe that started it, waited 30 s for it to end (it was waiting for the new one) and ended with "already running".
void ReleaseDataFolders();

struct DataFolderHolder {
  // A process holds the folder: a copy of the game runs on it.
  bool held = false;
  // That process, when it can be read (0: it runs with more rights, or it is writing its claim this moment).
  uint32_t pid = 0;
};

// Who holds `data_folder`, without claiming it and without making the folder. For Core of Light before a start
// (2026-12-14): a game already running on that folder is brought to the front instead of starting a copy that would
// only hand over to it and end. On Linux the look takes a shared lock for a moment; a copy starting in that moment
// finds the folder taken and takes it at its next try, a quarter second later (one_copy_guard).
DataFolderHolder FindDataFolderHolder(const std::filesystem::path& data_folder);

}  // namespace skylanders
