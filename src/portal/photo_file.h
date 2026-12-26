#pragma once

// The names of the photo mode's pictures (portal_rex/photo_mode.cpp). Unit-tested (tests/photo_file_test.cpp).

#include <ctime>
#include <filesystem>
#include <functional>
#include <span>
#include <string>
#include <string_view>

namespace skylanders::portal {

// "Spyro's Adventure - Dragon's Peak - 2026-12-24 12.05.33.png": the game, the level (left out when it isn't known) and
// the time, UTF-8, without anything a file name can't hold on Windows.
std::string PhotoFileName(std::string_view game, std::string_view level, const std::tm& when);

// `name` in `folder`, with " (2)" and so on before the ending while the name is taken; empty after a hundred.
std::filesystem::path FreePhotoPath(const std::filesystem::path& folder, const std::string& name);

// Has `write` make the picture `name` in the first of `folders` where that works (the folder is made): a Pictures folder that
// is there may still refuse files. Which one it was, or -1. Two pictures written at the same time never get the same name.
// Any thread.
int SavePhoto(std::span<const std::filesystem::path> folders, const std::string& name,
              const std::function<bool(const std::filesystem::path&)>& write);

// Takes away the unfinished files (WritePng's "png-<32 hex digits>.tmp") that a game which was ended in the middle left in
// `folder`, when they are more than an hour old. How many.
int RemoveUnfinishedPhotos(const std::filesystem::path& folder);

}  // namespace skylanders::portal
