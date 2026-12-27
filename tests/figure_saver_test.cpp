// figure_saver: what a figure file didn't take is kept, tried again, and never lands on something newer.

#include <filesystem>

#include "portal/figure_saver.h"
#include "test_util.h"

using namespace skylanders::portal;
using namespace std::chrono_literals;
namespace fs = std::filesystem;

namespace {

FigureData Filled(uint8_t value) {
  FigureData data{};
  data.fill(value);
  return data;
}

// A file that can't be written, on every system: its folder isn't there. "Free" again: the folder comes back.
struct Place {
  fs::path dir = fs::temp_directory_path() / "skylanders_figure_saver_test";
  fs::path away = fs::temp_directory_path() / "skylanders_figure_saver_test_away";
  fs::path file = dir / "Spyro.dump";
  Place() {
    Clear();
    fs::create_directories(dir);
    CHECK(SaveFigureFileAtomic(file, Filled(1)));
  }
  ~Place() { Clear(); }
  void Clear() {
    std::error_code ec;
    fs::remove_all(dir, ec);
    fs::remove_all(away, ec);
  }
  void Block() { fs::rename(dir, away); }
  void Free() { fs::rename(away, dir); }
};

}  // namespace

int main() {
  const FigureSaver::Clock::time_point start = FigureSaver::Clock::time_point{} + 100h;
  {
    Place place;
    FigureSaver saver;
    CHECK(!saver.Busy());
    CHECK(saver.Save(place.file, Filled(2), 1, nullptr, start));
    CHECK(!saver.Unsaved(place.file));
    CHECK(saver.Busy());  // not yet on the disk for certain
    CHECK(saver.TakeQuiet(start + 1s).empty());
    CHECK(saver.TakeQuiet(start + 2s) == std::vector<fs::path>{place.file});
    CHECK(!saver.Busy());
  }
  // Refused: the newest state is kept, given out, and written when the file can be written again.
  {
    Place place;
    FigureSaver saver;
    place.Block();
    SaveError failure;
    CHECK(!saver.Save(place.file, Filled(2), 1, &failure, start));
    CHECK(failure.what != SaveFailure::kNone);
    CHECK(!saver.Save(place.file, Filled(3), 1, nullptr, start + 100ms));
    CHECK(saver.Unsaved(place.file) == Filled(3));
    CHECK(saver.TryAgain(start + 5s).empty());
    CHECK(saver.Unsaved(place.file) == Filled(3));
    place.Free();
    CHECK(saver.TryAgain(start + 6s).empty());  // its next time is 2 s after the last one
    CHECK(saver.TryAgain(start + 6s, true) == std::vector<fs::path>{place.file});
    CHECK(LoadFigureFile(place.file) == Filled(3));
    CHECK(!saver.Unsaved(place.file));
    CHECK(saver.TakeQuiet(start + 6s, true).size() == 1);
    CHECK(!saver.Busy());
  }
  // A save that works meanwhile is the newest: nothing older comes after it.
  {
    Place place;
    FigureSaver saver;
    place.Block();
    CHECK(!saver.Save(place.file, Filled(2), 1, nullptr, start));
    place.Free();
    CHECK(saver.Save(place.file, Filled(4), 1, nullptr, start + 1s));
    CHECK(saver.TryAgain(start + 9s, true).empty());
    CHECK(LoadFigureFile(place.file) == Filled(4));
  }
#ifdef _WIN32
  // Read-only, so what it held is known. Put back from a backup or edited meanwhile: that stays.
  {
    Place place;
    FigureSaver saver;
    fs::permissions(place.file, fs::perms::owner_write | fs::perms::group_write | fs::perms::others_write, fs::perm_options::remove);
    if (!saver.Save(place.file, Filled(2), 1, nullptr, start)) {  // Windows 11 replaces a read-only file all the same
      fs::permissions(place.file, fs::perms::owner_write, fs::perm_options::add);
      CHECK(SaveFigureFileAtomic(place.file, Filled(9)));
      CHECK(saver.TryAgain(start + 5s).empty());
      CHECK(LoadFigureFile(place.file) == Filled(9));
      CHECK(!saver.Busy());
    }
  }
#endif
  // Deleted by the player: not made anew.
  {
    Place place;
    FigureSaver saver;
    place.Block();
    CHECK(!saver.Save(place.file, Filled(2), 1, nullptr, start));
    place.Free();
    fs::remove(place.file);
    CHECK(saver.TryAgain(start + 5s).empty());
    CHECK(!fs::exists(place.file));
  }
  // What it flushes: a file that is there, and no harm for one that isn't.
  {
    Place place;
    CHECK(FlushFigureFile(place.file));
    CHECK(LoadFigureFile(place.file) == Filled(1));
    CHECK(!FlushFigureFile(place.dir / "none.dump"));
    CHECK(!fs::exists(place.dir / "none.dump"));
  }
  return Finish("figure_saver");
}
