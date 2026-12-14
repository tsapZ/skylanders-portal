#include "portal/one_copy.h"

#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <mutex>
#include <system_error>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#else
#include <cerrno>
#include <fcntl.h>
#include <sys/file.h>
#include <unistd.h>
#endif

namespace skylanders {

namespace fs = std::filesystem;

namespace {
// The claims this process holds (ReleaseDataFolders gives them up): Windows the mapping handle and its view, Linux
// the locked descriptor.
std::mutex g_claims_mutex;
#if defined(_WIN32)
std::vector<std::pair<HANDLE, void*>> g_claims;
#else
std::vector<int> g_claims;
#endif
std::atomic<bool> g_released{false};
}  // namespace

std::string OneCopyName(const fs::path& data_folder) {
  std::error_code ec;
  fs::path path = fs::absolute(data_folder, ec);
  if (ec) path = data_folder;
  // Links and junctions resolved where the folder exists, so a folder reached two ways is one folder.
  const fs::path canonical = fs::weakly_canonical(path, ec);
  if (!ec) path = canonical;
  const std::u8string u8 = path.lexically_normal().generic_u8string();
  std::string text(reinterpret_cast<const char*>(u8.data()), u8.size());
  while (text.size() > 1 && text.back() == '/') text.pop_back();
#if defined(_WIN32)
  // Windows folders don't tell case apart; letters beyond ASCII keep theirs (a rare second spelling there only
  // costs the check, never the game).
  for (char& c : text) {
    if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
  }
#endif
  // FNV-1a, 64 bits: a short name for the object, the same in every build.
  uint64_t hash = 14695981039346656037ull;
  for (const unsigned char c : text) {
    hash ^= c;
    hash *= 1099511628211ull;
  }
  char name[48];
  std::snprintf(name, sizeof(name), "SkylandersRecomp-%016llx", static_cast<unsigned long long>(hash));
  return name;
}

OneCopyClaim ClaimDataFolder(const fs::path& data_folder) {
  OneCopyClaim claim;
  // Handed over to another exe (ReleaseDataFolders): that one holds the folder now; nothing more is claimed here,
  // also not by KeepOneCopy's restart thread, which waits for "ours".
  if (g_released) return claim;
#if defined(_WIN32)
  // A named file mapping of four bytes: it is the claim (it lives as long as one of its handles does, handles are
  // not inherited by the processes a game starts) and it holds the first copy's process id for the second one.
  // "Local\": one per Windows session, as the data folder belongs to the user signed in.
  const std::string name = "Local\\" + OneCopyName(data_folder);
  const std::wstring wide(name.begin(), name.end());
  HANDLE mapping = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(DWORD), wide.c_str());
  if (!mapping) {
    // Access denied: the object is there, made by a copy with more rights (run as administrator, the launcher
    // elevated); its process id can't be read (code review 2026-12-13). Anything else: no claim possible, run.
    if (GetLastError() == ERROR_ACCESS_DENIED) {
      claim.ours = false;
      claim.denied = true;
    }
    return claim;
  }
  const bool taken = GetLastError() == ERROR_ALREADY_EXISTS;
  auto* pid = static_cast<volatile DWORD*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(DWORD)));
  if (!taken) {
    if (pid) *pid = GetCurrentProcessId();
    // The handle and the view stay open until the process ends (or ReleaseDataFolders): that is the claim.
    std::lock_guard lock(g_claims_mutex);
    g_claims.emplace_back(mapping, const_cast<DWORD*>(pid));
    return claim;
  }
  claim.ours = false;
  if (pid) {
    claim.other_pid = *pid;
    UnmapViewOfFile(const_cast<DWORD*>(pid));
  }
  CloseHandle(mapping);
  return claim;
#else
  // A lock file in the folder, flock'ed: a second open of it (another process, or this one through another open)
  // can't take the lock while the first holds it. O_CLOEXEC: F4's restart starts the game anew with fork and exec,
  // and an inherited descriptor would hold the lock for the new game against itself.
  std::error_code ec;
  fs::create_directories(data_folder, ec);
  const fs::path file = data_folder / ".one_copy.lock";
  const int fd = ::open(file.c_str(), O_RDWR | O_CREAT | O_CLOEXEC, 0644);
  if (fd < 0) return claim;
  if (::flock(fd, LOCK_EX | LOCK_NB) == 0) {
    // The descriptor stays open until the process ends: that is the claim. Its process id is the file's content,
    // for FindDataFolderHolder.
    char text[16];
    const int length = std::snprintf(text, sizeof(text), "%d\n", int(::getpid()));
    if (length > 0 && ::ftruncate(fd, 0) == 0) (void)!::pwrite(fd, text, size_t(length), 0);
    std::lock_guard lock(g_claims_mutex);
    g_claims.push_back(fd);
    return claim;
  }
  if (errno == EWOULDBLOCK) claim.ours = false;
  ::close(fd);
  return claim;
#endif
}

void ReleaseDataFolders() {
  g_released = true;
  std::lock_guard lock(g_claims_mutex);
#if defined(_WIN32)
  for (const auto& [mapping, view] : g_claims) {
    if (view) UnmapViewOfFile(view);
    CloseHandle(mapping);
  }
#else
  for (const int fd : g_claims) ::close(fd);
#endif
  g_claims.clear();
}

DataFolderHolder FindDataFolderHolder(const fs::path& data_folder) {
  DataFolderHolder holder;
#if defined(_WIN32)
  // The claim's named object, opened for reading only: a handle of ours keeps it alive for a moment, which a copy
  // starting just then takes for a running one and waits out (one_copy_guard polls).
  const std::string name = "Local\\" + OneCopyName(data_folder);
  const std::wstring wide(name.begin(), name.end());
  HANDLE mapping = OpenFileMappingW(FILE_MAP_READ, FALSE, wide.c_str());
  if (!mapping) {
    // Not there: nobody holds the folder. Access denied: a copy with more rights (run as administrator) holds it.
    holder.held = GetLastError() == ERROR_ACCESS_DENIED;
    return holder;
  }
  holder.held = true;
  if (const auto* pid = static_cast<const volatile DWORD*>(MapViewOfFile(mapping, FILE_MAP_READ, 0, 0, sizeof(DWORD)))) {
    holder.pid = *pid;
    UnmapViewOfFile(const_cast<const DWORD*>(pid));
  }
  CloseHandle(mapping);
  return holder;
#else
  std::error_code ec;
  fs::path folder = fs::absolute(data_folder, ec);
  if (ec) folder = data_folder;
  const fs::path file = folder.lexically_normal() / ".one_copy.lock";
  const int fd = ::open(file.c_str(), O_RDONLY | O_CLOEXEC);
  if (fd < 0) return holder;  // never claimed (or not readable: then nothing can be told)
  if (::flock(fd, LOCK_SH | LOCK_NB) == 0) {
    ::flock(fd, LOCK_UN);  // free: nobody holds it
  } else if (errno == EWOULDBLOCK) {
    holder.held = true;
    char text[16] = {};
    if (::pread(fd, text, sizeof(text) - 1, 0) > 0) holder.pid = uint32_t(std::strtoul(text, nullptr, 10));
  }
  ::close(fd);
  return holder;
#endif
}

}  // namespace skylanders
