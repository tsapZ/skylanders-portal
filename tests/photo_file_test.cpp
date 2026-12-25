// photo_file: the photo mode's file names.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "portal/data_folder.h"
#include "portal/photo_file.h"
#include "test_util.h"

using namespace skylanders::portal;
namespace fs = std::filesystem;

int main() {
  std::tm when{};
  when.tm_year = 126, when.tm_mon = 11, when.tm_mday = 24, when.tm_hour = 12, when.tm_min = 5, when.tm_sec = 33;
  CHECK(PhotoFileName("Spyro's Adventure", "Dragon's Peak", when) ==
        "Spyro's Adventure - Dragon's Peak - 2026-12-24 12.05.33.png");
  CHECK(PhotoFileName("Spyro's Adventure", "", when) == "Spyro's Adventure - 2026-12-24 12.05.33.png");
  // What Windows doesn't take in a name, and a dot at the end.
  CHECK(PhotoFileName("Giants", "Kaos: the / end?..", when) == "Giants - Kaos the end - 2026-12-24 12.05.33.png");
  CHECK(PhotoFileName("Giants", " ?*", when) == "Giants - 2026-12-24 12.05.33.png");
  // Other letters stay, and a very long name is never cut in the middle of one.
  const std::string island = "\xC3\x96llachen-Insel";
  CHECK(PhotoFileName("Giants", island, when) == "Giants - " + island + " - 2026-12-24 12.05.33.png");
  std::string many = "x";
  while (many.size() < 200) many += "\xC3\x96";
  const std::string cut = PhotoFileName("Giants", many, when);
  CHECK(cut.size() == std::string("Giants - ").size() + 79 + std::string(" - 2026-12-24 12.05.33.png").size());

  // Two pictures in the same second.
  const fs::path folder =
      fs::temp_directory_path() / ("photo_file_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  fs::create_directories(folder);
  const std::string name = PhotoFileName("Giants", island, when);
  const fs::path first = FreePhotoPath(folder, name);
  CHECK(!first.empty() && first.parent_path() == folder);
  std::ofstream(first) << "a";
  const fs::path second = FreePhotoPath(folder, name);
  CHECK(!second.empty() && second != first);
  CHECK(second.stem().u8string().ends_with(u8" (2)"));
  std::ofstream(second) << "b";
  CHECK(FreePhotoPath(folder, name).stem().u8string().ends_with(u8" (3)"));
  fs::remove_all(folder);

  // The Pictures folder a Linux desktop names (user-dirs.dirs).
  using skylanders::XdgFolder;
  const std::string dirs =
      "# comment\nXDG_MUSIC_DIR=\"$HOME/Musik\"\n XDG_PICTURES_DIR=\"$HOME/Bilder\"\nXDG_VIDEOS_DIR=\"/mnt/films\"\n";
  CHECK(XdgFolder(dirs, "XDG_PICTURES_DIR", "/home/a") == "/home/a/Bilder");
  CHECK(XdgFolder(dirs, "XDG_VIDEOS_DIR", "/home/a") == "/mnt/films");
  CHECK(XdgFolder(dirs, "XDG_DESKTOP_DIR", "/home/a").empty());
  CHECK(XdgFolder("XDG_PICTURES_DIR=\"$HOME/\"\n", "XDG_PICTURES_DIR", "/home/a").empty());  // "none", in its words
  CHECK(XdgFolder("XDG_PICTURES_DIR=\"Bilder\"\n", "XDG_PICTURES_DIR", "/home/a").empty());  // it has to be a whole path
  return Finish("photo_file");
}
