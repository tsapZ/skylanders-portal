#include "portal/figures_folder_use.h"

#include <thread>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <unistd.h>
#endif

namespace skylanders::portal {

namespace {

// Two bytes far behind the end of the file: Windows refuses to read a locked byte, and a backup program copies the file.
constexpr int kPlace = 0, kNotes = 1;
constexpr long long kFirstByte = 0x40000000;

}  // namespace

FiguresFolderUse::FiguresFolderUse(const std::filesystem::path& figures_dir) {
  if (figures_dir.empty()) return;
  path_ = figures_dir / "shared_progress.lock";
  Join(std::chrono::seconds(2));
}

bool FiguresFolderUse::Open() {
  if (path_.empty()) return false;
#ifdef _WIN32
  if (file_) return true;
  const HANDLE file = CreateFileW(path_.c_str(), GENERIC_READ | GENERIC_WRITE,
                                  FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_ALWAYS,
                                  FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  file_ = file;
#else
  if (file_ < 0) file_ = open(path_.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (file_ < 0) return false;
#endif
  return true;
}

bool FiguresFolderUse::Join(std::chrono::milliseconds wait) {
  if (!joined_) joined_ = Open() && Lock(kPlace, false, wait);
  return joined_;
}

FiguresFolderUse::~FiguresFolderUse() {
#ifdef _WIN32
  if (file_) CloseHandle(file_);
#else
  if (file_ >= 0) close(file_);
#endif
}

bool FiguresFolderUse::Lock(int which, bool exclusive, std::chrono::milliseconds wait) {
  const auto until = std::chrono::steady_clock::now() + wait;
  for (;;) {
#ifdef _WIN32
    if (!file_) return false;
    OVERLAPPED at{};
    at.Offset = DWORD(kFirstByte + which);
    if (LockFileEx(file_, LOCKFILE_FAIL_IMMEDIATELY | (exclusive ? LOCKFILE_EXCLUSIVE_LOCK : 0), 0, 1, 0, &at)) return true;
    if (GetLastError() != ERROR_LOCK_VIOLATION && GetLastError() != ERROR_IO_PENDING) return false;
#elif defined(F_OFD_SETLK)
    // Locks of the open file, not of the process: closing some other handle on the file doesn't end them.
    if (file_ < 0) return false;
    struct flock lock{};
    lock.l_type = exclusive ? F_WRLCK : F_RDLCK;
    lock.l_whence = SEEK_SET;
    lock.l_start = kFirstByte + which;
    lock.l_len = 1;
    if (fcntl(file_, F_OFD_SETLK, &lock) == 0) return true;
    if (errno != EAGAIN && errno != EACCES && errno != EINTR) return false;
#else
    (void)which;
    (void)exclusive;
    return false;
#endif
    if (std::chrono::steady_clock::now() >= until) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
}

void FiguresFolderUse::Unlock(int which) {
#ifdef _WIN32
  if (!file_) return;
  OVERLAPPED at{};
  at.Offset = DWORD(kFirstByte + which);
  UnlockFileEx(file_, 0, 1, 0, &at);
#elif defined(F_OFD_SETLK)
  if (file_ < 0) return;
  struct flock lock{};
  lock.l_type = F_UNLCK;
  lock.l_whence = SEEK_SET;
  lock.l_start = kFirstByte + which;
  lock.l_len = 1;
  fcntl(file_, F_OFD_SETLK, &lock);
#else
  (void)which;
#endif
}

bool FiguresFolderUse::LockNotes(std::chrono::milliseconds wait) { return Lock(kNotes, true, wait); }
void FiguresFolderUse::UnlockNotes() { Unlock(kNotes); }

bool FiguresFolderUse::Alone() {
  if (!joined_) return false;
  // Windows doesn't turn a shared lock into an exclusive one, so the place is given up for a moment. Only the program with
  // the notes locked asks for it alone, so nobody does so in between.
  Unlock(kPlace);
  if (Lock(kPlace, true, std::chrono::milliseconds(0))) return true;
  joined_ = Lock(kPlace, false, std::chrono::seconds(2));
  return false;
}

void FiguresFolderUse::AllowOthers() {
  Unlock(kPlace);
  joined_ = Lock(kPlace, false, std::chrono::seconds(2));
}

}  // namespace skylanders::portal
