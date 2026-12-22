#pragma once

#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>

namespace skylanders::portal {

// The picture of a player's own Imaginator (Core of Light #296: every creation crystal had its crystal's picture on the
// card). Imaginators leaves the portrait it draws for its health bar, by the crystal's number; one the player puts there
// goes before it. All in the figures folder, since an Imaginator belongs to the profile like its crystal.

// The game's: <figures>/Imaginators/<number>.png.
inline std::filesystem::path GameImaginatorPicture(const std::filesystem::path& figures, uint32_t uid) {
  char name[16];
  std::snprintf(name, sizeof(name), "%08X.png", unsigned(uid));
  return figures / "Imaginators" / name;
}

// A name (UTF-8) as a file name: the signs Windows doesn't take become '_', "" when nothing is left of it.
inline std::string PictureFileName(std::string_view name) {
  std::string out;
  for (const char c : name) {
    const bool taken = static_cast<unsigned char>(c) < 32 || std::string_view("\\/:*?\"<>|").find(c) != std::string_view::npos;
    out += taken ? '_' : c;
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  return out;
}

// The one to show, "" when there is none: the player's own next to the figure file ("Fire Knight 0.png"), the player's
// own by the Imaginator's name (<figures>/Imaginators/<name>.png, also for a real crystal, which has no file), the game's.
inline std::filesystem::path FindImaginatorPicture(const std::filesystem::path& figures, const std::filesystem::path& file,
                                                   std::string_view nickname, uint32_t uid) {
  std::error_code ec;
  if (!file.empty()) {
    std::filesystem::path own = file;
    own.replace_extension(".png");
    if (std::filesystem::is_regular_file(own, ec)) return own;
  }
  if (const std::string name = PictureFileName(nickname); !name.empty()) {
    const std::filesystem::path own = figures / "Imaginators" / std::filesystem::path(std::u8string(name.begin(), name.end()) + u8".png");
    if (std::filesystem::is_regular_file(own, ec)) return own;
  }
  std::filesystem::path game = GameImaginatorPicture(figures, uid);
  if (uid && std::filesystem::is_regular_file(game, ec)) return game;
  return {};
}

}  // namespace skylanders::portal
