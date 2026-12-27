#pragma once

#include <chrono>
#include <filesystem>
#include <map>
#include <mutex>
#include <optional>
#include <vector>

#include "portal/figure_file.h"

namespace skylanders::portal {

// Writes what a game saves to its figures into their files, and keeps what a file didn't take, as when a virus scanner or a
// cloud folder holds it: that is tried again until it is in the file, and it is the figure's state until then
// (research review 2, 2026-12-27: the next cancel in the menu put the older state of the file back on the portal).
// Any thread.
class FigureSaver {
 public:
  using Clock = std::chrono::steady_clock;

  // As SaveFigureFileAtomic. False: the data is kept.
  bool Save(const std::filesystem::path& file, const FigureData& data, int tries, SaveError* failure, Clock::time_point now);
  // What `file` should hold and doesn't yet.
  std::optional<FigureData> Unsaved(const std::filesystem::path& file) const;
  // Tries each kept one once whose time has come, or all of them (`all`), and returns the files that hold their data now. A file
  // somebody else changed since is left as it is and its kept data goes; one that is gone is not made anew.
  std::vector<std::filesystem::path> TryAgain(Clock::time_point now, bool all = false);
  // The files saved since the last call that got nothing new for kQuiet, or all of them (`all`): their bytes can still be only in
  // the system's memory (FlushFigureFile).
  std::vector<std::filesystem::path> TakeQuiet(Clock::time_point now, bool all = false);
  // Whether TryAgain or TakeQuiet still has something to do.
  bool Busy() const;

  static constexpr std::chrono::milliseconds kQuiet{1500};
  static constexpr std::chrono::seconds kFirstWait{1}, kLongestWait{16};

 private:
  struct Kept {
    FigureData data;
    std::optional<FigureData> before;  // what the file held when it refused, if it could be read
    Clock::time_point next;
    std::chrono::seconds wait;
  };
  mutable std::mutex mutex_;  // held while a file is written: an older state never lands on a newer one
  std::map<std::filesystem::path, Kept> kept_;
  std::map<std::filesystem::path, Clock::time_point> saved_;
};

}  // namespace skylanders::portal
