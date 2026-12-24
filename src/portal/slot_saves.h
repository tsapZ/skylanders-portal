#pragma once
// The slot saves in a game's user data: <user data>\<profile>\<title id>\00000001\<slot>\<slot>.xsg.
//
// Imaginators keeps each photo of a slot's album as a save folder of its own beside the slot's,
// IMAGINATORS_<slot>_ALBM_<number> (its code's "%s_%d_ALBM_%02d", at most 20 a slot, 300 KB each). They are no slots:
// taken for one, each photo stood in the Soul Gem overview as a slot without gems, and was read as a save. No ReXGlue.

#include <algorithm>
#include <filesystem>
#include <string>
#include <string_view>
#include <system_error>
#include <vector>

namespace skylanders::portal {

// Whether a save folder is a photo of an Imaginators slot's album ("IMAGINATORS_0_ALBM_13").
inline bool IsPhotoFolder(std::string_view folder) {
  constexpr std::string_view kPhoto = "_ALBM_";
  const size_t at = folder.rfind(kPhoto);
  if (at == std::string_view::npos || at == 0) return false;
  const std::string_view number = folder.substr(at + kPhoto.size());
  return !number.empty() && std::all_of(number.begin(), number.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// The slots' files of every profile, without the options file and the photos. Never throws a file system error: it
// runs on the save watcher's thread (a range-for's ++ on a directory_iterator throws when the walk fails).
inline std::vector<std::filesystem::path> SlotSaves(const std::filesystem::path& user_data, std::string_view title_id) {
  namespace fs = std::filesystem;
  std::vector<fs::path> out;
  std::error_code ec;
  for (fs::directory_iterator profile(user_data, ec), end; !ec && profile != end; profile.increment(ec)) {
    std::error_code ec2;
    for (fs::directory_iterator slot(profile->path() / title_id / "00000001", ec2), send; !ec2 && slot != send;
         slot.increment(ec2)) {
      const fs::path folder = slot->path().filename();
      const std::u8string u8 = folder.u8string();  // string() throws for a name the ANSI code page can't hold
      const std::string name(u8.begin(), u8.end());
      if (name.find("OPTIONS") != std::string::npos || IsPhotoFolder(name)) continue;
      fs::path file = slot->path() / folder;
      file += ".xsg";
      std::error_code ec3;
      if (fs::is_regular_file(file, ec3)) out.push_back(std::move(file));
    }
  }
  return out;
}

}  // namespace skylanders::portal
