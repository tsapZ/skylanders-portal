// photo_file: the photo mode's file names.

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>
#include <thread>
#include <vector>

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

  // Two at the same time: the second one starts before the first one's file is there.
  auto put = [](const fs::path& path) {
    std::ofstream(path) << "p";
    return fs::exists(path);
  };
  const std::vector<fs::path> here{folder / "two"};
  fs::path outer, inner;
  CHECK(SavePhoto(here, name, [&](const fs::path& path) {
          outer = path;
          CHECK(SavePhoto(here, name, [&](const fs::path& other) {
                  inner = other;
                  return put(other);
                }) == 0);
          return put(path);
        }) == 0);
  CHECK(outer != inner && fs::exists(outer) && fs::exists(inner));
  std::vector<std::thread> writers;
  for (int k = 0; k < 8; ++k) writers.emplace_back([&] { SavePhoto(here, name, put); });
  for (std::thread& writer : writers) writer.join();
  CHECK(std::distance(fs::directory_iterator(here[0]), fs::directory_iterator()) == 10);

  // A folder that can't be made, one that takes no file, then one that does. A name that failed is free again.
  put(folder / "file");
  const std::vector<fs::path> folders{fs::path(), folder / "file" / "photos", folder / "refuses", folder / "takes"};
  auto refused = [&](const fs::path& path) { return path.parent_path() != folder / "refuses" && put(path); };
  CHECK(SavePhoto(folders, name, refused) == 3);
  CHECK(SavePhoto(std::vector<fs::path>{folders[1], folders[2]}, name, refused) == -1);
  CHECK(!FreePhotoPath(folder / "refuses", name).stem().u8string().ends_with(u8")"));

  // What a game that was ended in the middle left behind, and what isn't ours.
  const fs::path left = folder / "left";
  fs::create_directories(left);
  const std::string hex = "0123456789abcdef0123456789abcdef";
  const std::string mine = "png-" + hex + ".tmp", fresh = "png-f" + hex.substr(1) + ".tmp";
  for (const std::string& file : {mine, fresh, std::string("png-holiday.tmp"), "png-" + hex.substr(1) + "x.tmp", std::string("old.png")}) {
    put(left / file);
    if (file != fresh) fs::last_write_time(left / file, fs::file_time_type::clock::now() - std::chrono::hours(2));
  }
  CHECK(RemoveUnfinishedPhotos(left) == 1);
  CHECK(!fs::exists(left / mine) && fs::exists(left / fresh));
  CHECK(std::distance(fs::directory_iterator(left), fs::directory_iterator()) == 4);
  CHECK(RemoveUnfinishedPhotos(folder / "nowhere") == 0);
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
