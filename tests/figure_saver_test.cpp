// figure_saver: what a figure file didn't take is kept, tried again, and never lands on something newer.

#include <filesystem>
#include <fstream>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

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
#ifdef _WIN32
  // Held so that it couldn't even be read: put back from a backup since, that stays; not changed, it takes what was kept.
  for (const bool restored : {false, true}) {
    Place place;
    FigureSaver saver;
    const HANDLE held = CreateFileW(place.file.c_str(), GENERIC_READ, 0, nullptr, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);
    CHECK(!LoadFigureFile(place.file));
    CHECK(!saver.Save(place.file, Filled(2), 1, nullptr, start));
    CHECK(saver.Unsaved(place.file) == Filled(2));
    CHECK(saver.TryAgain(start + 5s).empty());
    CloseHandle(held);
    if (restored) {
      CHECK(SaveFigureFileAtomic(place.file, Filled(9)));
      fs::last_write_time(place.file, fs::last_write_time(place.file) + 1s);  // the test is quicker than the system's clock
    }
    CHECK(saver.Unsaved(place.file).has_value() == !restored);
    CHECK(saver.TryAgain(start + 60s).size() == (restored ? 0u : 1u));
    CHECK(LoadFigureFile(place.file) == Filled(restored ? 9 : 2));
    CHECK(!saver.Unsaved(place.file));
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
  // Two games with one figure (review 2, 8): the state this one doesn't know goes to the backups before it is written over.
  {
    Place place;
    const fs::path backups = place.dir / "Backups" / "Spyro";
    FigureSaver saver([&](const fs::path&) { return backups; });
    const auto copies = [&] {
      std::vector<FigureData> held;
      for (const fs::path& file : ListFigureBackups(backups)) held.push_back(LoadFigureFile(file).value_or(FigureData{}));
      return held;  // the newest first
    };
    saver.Loaded(place.file, Filled(1));
    CHECK(saver.Save(place.file, Filled(2), 1, nullptr, start));
    CHECK(saver.Save(place.file, Filled(3), 1, nullptr, start));
    CHECK(copies().empty());  // all of it this game's own
    CHECK(saver.TakeChangedElsewhere().empty());

    CHECK(SaveFigureFileAtomic(place.file, Filled(50)));  // the other game
    CHECK(saver.Save(place.file, Filled(4), 1, nullptr, start + 1s));
    CHECK(LoadFigureFile(place.file) == Filled(4));
    CHECK(copies() == std::vector<FigureData>{Filled(50)});
    CHECK(saver.TakeChangedElsewhere() == std::vector<fs::path>{place.file});
    CHECK(saver.TakeChangedElsewhere().empty());
    CHECK(saver.TakeQuiet(start + 1s, true).size() == 2);  // the copy goes onto the disk as well

    // It goes on: its newer state takes the copy's place, and the player isn't told again.
    CHECK(SaveFigureFileAtomic(place.file, Filled(51)));
    CHECK(saver.Save(place.file, Filled(5), 1, nullptr, start + 2min));
    CHECK(copies() == std::vector<FigureData>{Filled(51)});
    CHECK(saver.TakeChangedElsewhere().empty());
    // Much later it can be somebody else.
    CHECK(SaveFigureFileAtomic(place.file, Filled(60)));
    CHECK(saver.Save(place.file, Filled(6), 1, nullptr, start + 30min));
    CHECK(copies().size() == 2 && copies()[0] == Filled(60) && copies()[1] == Filled(51));
    CHECK(saver.TakeChangedElsewhere().size() == 1);

    // Restored and put on again, or written by this program's other writer: known, so no copy.
    CHECK(SaveFigureFileAtomic(place.file, Filled(70)));
    saver.Loaded(place.file, Filled(70));
    CHECK(saver.Save(place.file, Filled(7), 1, nullptr, start + 31min));
    CHECK(saver.Put(place.file, Filled(71), start + 31min));
    CHECK(saver.Save(place.file, Filled(8), 1, nullptr, start + 31min));
    CHECK(copies().size() == 2);
    // The other game wrote just what this one has: nothing to keep.
    CHECK(SaveFigureFileAtomic(place.file, Filled(9)));
    CHECK(saver.Save(place.file, Filled(9), 1, nullptr, start + 32min));
    CHECK(copies().size() == 2);
    CHECK(saver.TakeChangedElsewhere().empty());
  }
  // The other state can't be put aside: nothing is written over it, and this game's is kept until it can.
  {
    Place place;
    const fs::path backups = place.dir / "Backups";
    std::ofstream(backups) << "a file where the folder belongs";
    FigureSaver saver([&](const fs::path&) { return backups; });
    saver.Loaded(place.file, Filled(1));
    CHECK(SaveFigureFileAtomic(place.file, Filled(50)));
    SaveError failure;
    CHECK(!saver.Save(place.file, Filled(2), 1, &failure, start));
    CHECK(failure.what != SaveFailure::kNone);
    CHECK(LoadFigureFile(place.file) == Filled(50));
    CHECK(saver.Unsaved(place.file) == Filled(2));
    CHECK(saver.TryAgain(start, true).empty());
    CHECK(LoadFigureFile(place.file) == Filled(50));
    CHECK(saver.TakeChangedElsewhere().empty());
    fs::remove(backups);
    CHECK(saver.TryAgain(start, true).size() == 1);
    CHECK(LoadFigureFile(place.file) == Filled(2));
    CHECK(ListFigureBackups(backups).size() == 1);
    CHECK(saver.TakeChangedElsewhere().size() == 1);
  }
  // Refused, and restored or edited by the time it can be written: the file stays, this game's own state is in the backups.
  for (const bool put_on_again : {false, true}) {
    Place place;
    const fs::path backups = place.dir / "Backups";
    std::ofstream(backups) << "a file where the folder belongs";
    FigureSaver saver([&](const fs::path&) { return backups; });
    saver.Loaded(place.file, Filled(1));
    CHECK(SaveFigureFileAtomic(place.file, Filled(50)));
    CHECK(!saver.Save(place.file, Filled(2), 1, nullptr, start));
    fs::remove(backups);
    CHECK(SaveFigureFileAtomic(place.file, Filled(60)));
    CHECK(!saver.Unsaved(place.file));
    if (put_on_again) {
      saver.Loaded(place.file, Filled(60));
    } else {
      CHECK(saver.TryAgain(start, true).empty());
    }
    CHECK(LoadFigureFile(place.file) == Filled(60));
    const auto copies = ListFigureBackups(backups);
    CHECK(copies.size() == 1 && LoadFigureFile(copies[0]) == Filled(2));
    CHECK(saver.TryAgain(start, true).empty());
    CHECK(ListFigureBackups(backups).size() == 1);
  }
  // A file nobody told it about: kept all the same, but no word that somebody changed it.
  {
    Place place;
    const fs::path backups = place.dir / "Backups";
    FigureSaver saver([&](const fs::path&) { return backups; });
    CHECK(saver.Save(place.file, Filled(2), 1, nullptr, start));
    CHECK(ListFigureBackups(backups).size() == 1);
    CHECK(saver.TakeChangedElsewhere().empty());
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
