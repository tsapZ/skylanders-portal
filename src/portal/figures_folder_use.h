#pragma once

// Which programs use one figures folder at the same moment. A game holds its place in it as long as it runs, so a change to a
// figure file that isn't on this game's own portal can wait while another game runs: that one may have the figure on its
// portal, and would save it from its memory over the change. The file shared_progress.lock in the folder is empty; the
// system gives its locks back when a program ends, however it ends.

#include <chrono>
#include <filesystem>

namespace skylanders::portal {

class FiguresFolderUse {
 public:
  // Takes a place in the folder, waiting up to two seconds for a change another program makes just now.
  explicit FiguresFolderUse(const std::filesystem::path& figures_dir);
  ~FiguresFolderUse();
  FiguresFolderUse(const FiguresFolderUse&) = delete;
  FiguresFolderUse& operator=(const FiguresFolderUse&) = delete;

  // Tries again to take the place when the last try failed (another program had the folder to itself for longer): without
  // one the other games take themselves for alone. Also when the folder wasn't there yet (made later, or on a drive that
  // was plugged in later). Joined().
  bool Join(std::chrono::milliseconds wait);
  // False when the folder can't be written or its file system has no locks: nothing is known about other games then.
  bool Joined() const { return joined_; }

  // The one program that may write the folder's notes (shared_progress.txt) now. False when another one holds it longer
  // than `wait`.
  bool LockNotes(std::chrono::milliseconds wait);
  void UnlockNotes();
  // With the notes locked: whether nobody else has a place in the folder, and nobody can take one until AllowOthers.
  bool Alone();
  void AllowOthers();

 private:
  bool Open();
  bool Lock(int which, bool exclusive, std::chrono::milliseconds wait);
  void Unlock(int which);

  std::filesystem::path path_;  // the lock file; empty without a folder
#ifdef _WIN32
  void* file_ = nullptr;
#else
  int file_ = -1;
#endif
  bool joined_ = false;
};

}  // namespace skylanders::portal
