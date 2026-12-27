#pragma once
// The files of a run (soul_gem_run.txt, nuzlocke_run.txt, game_mode.txt, health_run.txt), next to the profile's figures and
// shared by all six games. Any thread.

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>

#include "portal/write_watch.h"

namespace skylanders::run {

// A file next to the figures of this profile, "" without a figures folder.
std::filesystem::path ProfileFile(std::string_view name);

// The whole file, nothing when it isn't there or can't be read.
std::optional<std::string> ReadAll(const std::filesystem::path& path);

// Writes `text` as `path` through a temporary file; false when it wasn't kept. Up to 0.3 s when another program holds the file
// (`tries`, 0.1 s apart).
bool Replace(const std::filesystem::path& path, const std::string& text, int tries = 3);

// The message for the player, from any thread: what couldn't be written for a while, or that it is written after all.
enum class ProgressFile { kRun, kHealth };
void TellWriting(ProgressFile file, portal::WriteWatch::Say say);

// The copy of a run file, made before it is written again: a power cut can leave the file itself empty or cut off.
std::filesystem::path CopyOf(const std::filesystem::path& path);

}  // namespace skylanders::run
