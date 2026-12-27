// A player's own figure file and the copy of a real toy of the same figure, side by side (Core of Light #342): which files
// are such copies, which figures have both, and which of the two a kept choice means. No ReXGlue dependency, so it is
// unit-tested (tests/own_beside_toy_test.cpp); the portal menu's library and the swap wheel both go by it.

#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::portal {

struct SkylanderInfo;

// Whether a figure file is the copy of a toy that stood on the real portal: it is in the folder "real" of the figures
// folder, or it was moved out of there and still has the toy's serial number in its name ("Spyro 44332211.dump",
// "Spyro 44332211 before.dump"). Every other file is the player's own.
bool IsToyCopy(const std::filesystem::path& file, uint32_t uid, const std::filesystem::path& figures_dir);

enum class FileSide {
  kOnly,  // the figure's files are all of one side: one entry for them all, as before
  kOwn,   // the player's own, and there is a toy's copy too
  kToy,   // a toy's copy, and the player has one of their own too
};

struct SideFile {
  const SkylanderInfo* sky = nullptr;  // the figure's entry; nullptr: one that isn't told apart
  bool toy = false;                    // IsToyCopy
};
// The side of each file, in the same order.
std::vector<FileSide> SidesOf(const std::vector<SideFile>& files);

// What the player chose, as it is kept with the version's name (menu_favourites.h PickedVersion): "Spyro [own]" or
// "Spyro [toy]" where there are both, else only "Spyro", as before.
std::string PickedName(std::string_view name, FileSide side);

enum class PickFit {
  kNo,
  kVersion,  // the version, but kept before there were two sides: the one played last
  kExact,
};
// Whether the kept choice `picked` is the version `name` on this side. With one side only, both marks mean it: the other
// file is gone.
PickFit FitsPick(std::string_view picked, std::string_view name, FileSide side);

// How the file of one side was played, to find the one played last.
struct SidePlay {
  bool played = false;  // a game ever kept something on it
  int64_t changed = 0;  // the file's time, any unit
};
// The second was played after the first. One never played comes after one that was, whatever its date.
bool PlayedLater(const SidePlay& first, const SidePlay& second);

}  // namespace skylanders::portal
