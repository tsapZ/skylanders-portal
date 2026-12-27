#pragma once

#include <chrono>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <mutex>
#include <optional>
#include <utility>
#include <vector>

#include "portal/figure_file.h"

namespace skylanders::portal {

// Writes what a game saves to its figures into their files, and keeps what a file didn't take, as when a virus scanner or a
// cloud folder holds it: that is tried again until it is in the file, and it is the figure's state until then
// (research review 2, 2026-12-27: the next cancel in the menu put the older state of the file back on the portal).
//
// A second game with the same figure, or a cloud folder, can change the file while this game has the figure in its memory. Each
// save writes the whole figure, so the other one's gold and level were gone. So before a save the file is compared with what this
// game last read from it or wrote into it, and a state that is neither goes to the figure's backups first. What stays: two
// programs that write within the same millisecond.
// Any thread.
class FigureSaver {
 public:
  using Clock = std::chrono::steady_clock;

  // `backup_dir`: where a file's backups are (FigureBackupDir). Without it nothing is compared and nothing is put there.
  explicit FigureSaver(std::function<std::filesystem::path(const std::filesystem::path& file)> backup_dir = {})
      : backup_dir_(std::move(backup_dir)) {}

  // The game has the figure as `file` holds it now, `data`.
  void Loaded(const std::filesystem::path& file, const FigureData& data);
  // `data` as the file, whatever is in it: for a writer of this program that has looked at the file itself (the real portal's bridge).
  bool Put(const std::filesystem::path& file, const FigureData& data, Clock::time_point now);
  // The files somebody else changed since the last call, each with one of the two states among its backups now. Not again
  // while the same one goes on writing.
  std::vector<std::filesystem::path> TakeChangedElsewhere();

  // As SaveFigureFileAtomic. False: the data is kept. That is also so when somebody else's state in the file couldn't be put aside.
  bool Save(const std::filesystem::path& file, const FigureData& data, int tries, SaveError* failure, Clock::time_point now);
  // What `file` should hold and doesn't yet.
  std::optional<FigureData> Unsaved(const std::filesystem::path& file) const;
  // Tries each kept one once whose time has come, or all of them (`all`), and returns the files that hold their data now. A file
  // somebody else changed since is left as it is and its kept data goes to the backups; one that is gone is not made anew.
  std::vector<std::filesystem::path> TryAgain(Clock::time_point now, bool all = false);
  // The files saved since the last call that got nothing new for kQuiet, or all of them (`all`): their bytes can still be only in
  // the system's memory (FlushFigureFile).
  std::vector<std::filesystem::path> TakeQuiet(Clock::time_point now, bool all = false);
  // Whether TryAgain or TakeQuiet still has something to do.
  bool Busy() const;

  static constexpr std::chrono::milliseconds kQuiet{1500};
  static constexpr std::chrono::seconds kFirstWait{1}, kLongestWait{16};
  // Two games that both go on saving a figure would fill its ten backups in a minute and push the older ones out. The other
  // game's next state has all of its last one, so within this time it takes that copy's place.
  static constexpr std::chrono::minutes kSameOther{5};

 private:
  using Stamp = std::pair<std::filesystem::file_time_type, std::uintmax_t>;
  struct Kept {
    FigureData data;
    std::optional<FigureData> before;  // what the file held when it refused, if it could be read
    std::optional<Stamp> stamp;        // else its time and size then
    Clock::time_point next;
    std::chrono::seconds wait;
  };
  struct Aside {
    std::filesystem::path copy;
    Clock::time_point last;
  };
  static std::optional<Stamp> StampOf(const std::filesystem::path& file);
  // Whether somebody else wrote the file since it refused `kept`; `held`: what is in it now.
  static bool ChangedSince(const Kept& kept, const std::filesystem::path& file, const std::optional<FigureData>& held);
  bool Write(const std::filesystem::path& file, const FigureData& data, int tries, SaveError* failure, Clock::time_point now);
  std::filesystem::path NewCopy(const std::filesystem::path& file, const FigureData& data, Clock::time_point now,
                                SaveError* failure);

  const std::function<std::filesystem::path(const std::filesystem::path&)> backup_dir_;
  mutable std::mutex mutex_;  // held while a file is written: an older state never lands on a newer one
  std::map<std::filesystem::path, Kept> kept_;
  std::map<std::filesystem::path, Clock::time_point> saved_;
  std::map<std::filesystem::path, FigureData> known_;  // what this program last read from the file or wrote into it
  std::map<std::filesystem::path, Aside> aside_;       // the copy of what somebody else wrote
  std::vector<std::filesystem::path> changed_elsewhere_;
};

}  // namespace skylanders::portal
