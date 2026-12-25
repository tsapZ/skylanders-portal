#pragma once

// The names of the photo mode's pictures (portal_rex/photo_mode.cpp). Unit-tested (tests/photo_file_test.cpp).

#include <ctime>
#include <filesystem>
#include <string>
#include <string_view>

namespace skylanders::portal {

// "Spyro's Adventure - Dragon's Peak - 2026-12-24 12.05.33.png": the game, the level (left out when it isn't known) and
// the time, UTF-8, without anything a file name can't hold on Windows.
std::string PhotoFileName(std::string_view game, std::string_view level, const std::tm& when);

// `name` in `folder`, with " (2)" and so on before the ending while the name is taken; empty after a hundred.
std::filesystem::path FreePhotoPath(const std::filesystem::path& folder, const std::string& name);

}  // namespace skylanders::portal
