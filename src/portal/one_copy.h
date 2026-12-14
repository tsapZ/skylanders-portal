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

// Claims `data_folder` for this process and keeps the claim until the process ends. A second claim of the same
// folder, from another process or from this one, finds it taken.
OneCopyClaim ClaimDataFolder(const std::filesystem::path& data_folder);

}  // namespace skylanders
