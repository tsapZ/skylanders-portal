#include "portal/data_folder.h"

#include "portal/whole_file.h"

#include <array>
#include <chrono>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <string>
#include <string_view>
#include <system_error>
#include <utility>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <shlobj.h>
#endif

namespace skylanders {
namespace fs = std::filesystem;
namespace {

// Each game's executable name (ReXApp's name, its old folder in Documents) and its folder now.
constexpr std::array<std::pair<std::string_view, std::string_view>, 6> kGames{{
    {"ssarecomp", "Spyro's Adventure"},
    {"giantsrecomp", "Giants"},
    {"swapforcerecomp", "Swap Force"},
    {"trapteamrecomp", "Trap Team"},
    {"superchargersrecomp", "SuperChargers"},
    {"imaginatorsrecomp", "Imaginators"},
}};

#ifdef _WIN32
fs::path KnownFolder(REFKNOWNFOLDERID id) {
  PWSTR path = nullptr;
  fs::path result;
  if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &path)) && path) result = path;
  CoTaskMemFree(path);
  return result;
}
#endif

std::string Utf8(const fs::path& path) {
  const std::u8string u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

}  // namespace

fs::path DocumentsFolder() {
#ifdef _WIN32
  if (fs::path documents = KnownFolder(FOLDERID_Documents); !documents.empty()) return documents;
#endif
  const char* home = std::getenv("HOME");
  return fs::path(home ? home : ".") / "Documents";
}

std::string XdgFolder(std::string_view dirs, std::string_view name, const std::string& home) {
  const auto trimmed = [](std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r' || s.back() == '/')) s.remove_suffix(1);
    return s;
  };
  while (!dirs.empty()) {
    const size_t end = dirs.find('\n');
    std::string_view line = trimmed(dirs.substr(0, end));
    dirs = end == std::string_view::npos ? std::string_view() : dirs.substr(end + 1);
    if (!line.starts_with(name) || line.substr(name.size(), 1) != "=") continue;
    line = line.substr(name.size() + 1);
    if (line.size() < 2 || line.front() != '"' || line.back() != '"') return {};
    line = trimmed(line.substr(1, line.size() - 2));
    if (line.starts_with("$HOME/")) return home + std::string(line.substr(5));
    return line.starts_with("/") ? std::string(line) : std::string();
  }
  return {};
}

fs::path PicturesFolder() {
#ifdef _WIN32
  return KnownFolder(FOLDERID_Pictures);
#else
  const char* home = std::getenv("HOME");
  if (!home || !*home) return {};
  const char* config = std::getenv("XDG_CONFIG_HOME");
  std::ifstream in((config && *config ? fs::path(config) : fs::path(home) / ".config") / "user-dirs.dirs", std::ios::binary);
  const std::string dirs{std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
  if (const std::string own = XdgFolder(dirs, "XDG_PICTURES_DIR", home); !own.empty()) return fs::path(own);
  return fs::path(home) / "Pictures";
#endif
}

fs::path DefaultDataFolder() { return DocumentsFolder() / "Skylanders"; }

fs::path DataFolderPointer() {
#ifdef _WIN32
  fs::path appdata = KnownFolder(FOLDERID_RoamingAppData);
#else
  const char* config = std::getenv("XDG_CONFIG_HOME");
  const char* home = std::getenv("HOME");
  fs::path appdata = config ? fs::path(config) : fs::path(home ? home : ".") / ".config";
#endif
  if (appdata.empty()) return {};
  return appdata / "Skylanders" / "data-folder.txt";
}

fs::path ProgramFolder() {
  fs::path exe_path;
#ifdef _WIN32
  std::wstring exe(MAX_PATH, L'\0');
  for (;;) {
    const DWORD n = GetModuleFileNameW(nullptr, exe.data(), DWORD(exe.size()));
    if (n == 0) return {};
    if (n < exe.size()) {
      exe.resize(n);
      break;
    }
    exe.resize(exe.size() * 2);
  }
  exe_path = fs::path(exe);
#elif defined(__linux__)
  std::error_code symlink_ec;
  exe_path = fs::read_symlink("/proc/self/exe", symlink_ec);
  if (symlink_ec) return {};
#endif
  return exe_path.parent_path();
}

fs::path PortableFolder() {
  fs::path dir = ProgramFolder();
  std::error_code ec;
  for (int up = 0; up <= 3 && !dir.empty(); ++up) {
    if (fs::is_regular_file(dir / kPortableMarker, ec)) return dir;
    if (dir == dir.root_path()) break;
    dir = dir.parent_path();
  }
  return {};
}

fs::path DataFolder() {
  if (const fs::path portable = PortableFolder(); !portable.empty()) return portable / "Skylanders";
  const fs::path pointer = DataFolderPointer();
  if (!pointer.empty()) {
    std::ifstream in(pointer, std::ios::binary);
    std::string line;
    if (in && std::getline(in, line)) {
      if (line.size() >= 3 && line.compare(0, 3, "\xEF\xBB\xBF") == 0) line.erase(0, 3);  // a BOM
      while (!line.empty() && (line.back() == '\r' || line.back() == ' ' || line.back() == '\t')) line.pop_back();
      if (!line.empty()) return fs::path(std::u8string(line.begin(), line.end()));
    }
  }
  return DefaultDataFolder();
}

bool SetDataFolder(const fs::path& folder) {
  const fs::path pointer = DataFolderPointer();
  if (pointer.empty()) return false;
  std::error_code ec;
  if (folder.empty() || fs::equivalent(folder, DefaultDataFolder(), ec) || folder == DefaultDataFolder()) {
    fs::remove(pointer, ec);
    return !fs::exists(pointer, ec);
  }
  fs::create_directories(pointer.parent_path(), ec);
  // With a byte order mark: the launcher's uninstaller (Inno Setup) then reads it as UTF-8. Never left empty: the games would look in
  // the default folder and every save would seem gone.
  return portal::WriteWholeFile(pointer, "\xEF\xBB\xBF" + Utf8(folder) + "\r\n");
}

bool IsGameFolderName(const fs::path& name) {
  const std::string text = Utf8(name);
  for (const auto& [exe, folder] : kGames) {
    // "<game> Update": a title update's own folder beside the game's (xex/title_update.h; code review 2026-12-15:
    // without it the update's figures went to <data folder>\Skylanders\Figures).
    if (text == folder || text == std::string(folder) + " Update") return true;
  }
  return false;
}

std::string_view GameFolderForExe(std::string_view exe_name) {
  for (const auto& [exe, folder] : kGames) {
    if (exe == exe_name) return folder;
  }
  return {};
}

fs::path SharedBase(const fs::path& user_data_root) {
  if (user_data_root.parent_path().empty()) return user_data_root;
  if (IsGameFolderName(user_data_root.filename())) return user_data_root.parent_path();
  return user_data_root.parent_path() / "Skylanders";
}

bool UnusedFolder(const fs::path& folder) {
  std::error_code ec;
  if (!fs::exists(folder, ec)) return true;
  if (!fs::is_directory(folder, ec)) return false;
  for (auto it = fs::directory_iterator(folder, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    if (it->path().filename() != kClaimLock) return false;
  }
  return !ec;
}

namespace {

// Everything in `folder` but the claim's lock file (a failed copy into a claimed folder).
void EmptyButClaim(const fs::path& folder) {
  std::error_code ec;
  std::vector<fs::path> entries;
  for (auto it = fs::directory_iterator(folder, ec); !ec && it != fs::directory_iterator(); it.increment(ec)) {
    if (it->path().filename() != kClaimLock) entries.push_back(it->path());
  }
  for (const fs::path& entry : entries) fs::remove_all(entry, ec);
}

CopyResult CopyInto(const fs::path& from, const fs::path& dest_root,
                    const std::function<void(const fs::path&)>& on_file);

}  // namespace

CopyResult CopyFolderVerified(const fs::path& from, const fs::path& to,
                              const std::function<void(const fs::path&)>& on_file) {
  CopyResult result;
  std::error_code ec;
  if (!UnusedFolder(to)) {
    result.error = "the target is already there: " + Utf8(to);
    return result;
  }
  // A target inside the folder copied would be copied into itself until the disk is full.
  const fs::path from_abs = fs::absolute(from, ec).lexically_normal();
  const fs::path to_abs = fs::absolute(to, ec).lexically_normal();
  const fs::path inside = to_abs.lexically_relative(from_abs);
  if (!inside.empty() && *inside.begin() != "..") {
    result.error = Utf8(to) + " is inside " + Utf8(from);
    return result;
  }
  // Linux: the claim's lock is there already (UnusedFolder), so the copy goes straight in.
  if (fs::exists(to, ec)) {
    result = CopyInto(from, to, on_file);
    if (!result.ok) EmptyButClaim(to);
    return result;
  }
  fs::path partial = to;
  partial += ".partial";
  fs::remove_all(partial, ec);  // left from a copy that didn't finish
  ec.clear();
  if (!fs::create_directories(partial, ec) && ec) {
    result.error = "cannot create " + Utf8(partial) + ": " + ec.message();
    return result;
  }
  result = CopyInto(from, partial, on_file);
  if (!result.ok) return result;
  result.ok = false;
  fs::rename(partial, to, ec);
  if (ec) {
    result.error = "cannot rename " + Utf8(partial) + ": " + ec.message();
    return result;
  }
  result.ok = true;
  return result;
}

namespace {

// Each file under `from` into `dest_root`, checked by its size.
CopyResult CopyInto(const fs::path& from, const fs::path& dest_root,
                    const std::function<void(const fs::path&)>& on_file) {
  CopyResult result;
  std::error_code ec;
  const fs::path& partial = dest_root;
  for (auto it = fs::recursive_directory_iterator(from, ec); !ec && it != fs::recursive_directory_iterator();
       it.increment(ec)) {
    std::error_code file_ec;
    const fs::path rel = fs::relative(it->path(), from, file_ec);
    if (file_ec) {
      result.error = "cannot place " + Utf8(it->path()) + ": " + file_ec.message();
      return result;
    }
    const fs::path dest = partial / rel;
    if (it->is_directory(file_ec)) {
      fs::create_directories(dest, file_ec);
      continue;
    }
    if (!it->is_regular_file(file_ec)) continue;
    // Another folder's claim (Linux): not ours to take along, and over our own lock it would name its process.
    if (it->path().filename() == kClaimLock) continue;
    if (on_file) on_file(it->path());
    fs::create_directories(dest.parent_path(), file_ec);
    file_ec.clear();
    if (!fs::copy_file(it->path(), dest, fs::copy_options::overwrite_existing, file_ec) || file_ec) {
      result.error = "cannot copy " + Utf8(it->path()) + ": " + file_ec.message();
      return result;
    }
    const uintmax_t size = fs::file_size(it->path(), file_ec);
    std::error_code dest_ec;
    if (file_ec || fs::file_size(dest, dest_ec) != size || dest_ec) {
      result.error = "the copy of " + Utf8(it->path()) + " has the wrong size";
      return result;
    }
    ++result.files;
    result.bytes += size;
  }
  if (ec) {
    result.error = "cannot read " + Utf8(from) + ": " + ec.message();
    return result;
  }
  result.ok = true;
  return result;
}

}  // namespace

bool AllFilesThere(const fs::path& old_dir, const fs::path& new_dir) {
  std::error_code ec;
  if (!fs::is_directory(new_dir, ec)) return false;
  for (auto it = fs::recursive_directory_iterator(old_dir, ec); !ec && it != fs::recursive_directory_iterator();
       it.increment(ec)) {
    std::error_code file_ec;
    if (!it->is_regular_file(file_ec)) continue;
    if (it->path().filename() == kMovedNote) continue;
    const fs::path rel = fs::relative(it->path(), old_dir, file_ec);
    if (file_ec || !fs::exists(new_dir / rel, file_ec)) return false;
    // A copy has the original's time or a later one; a FAT drive keeps it to 2 s only.
    const fs::file_time_type old_time = fs::last_write_time(it->path(), file_ec);
    if (file_ec) return false;
    const fs::file_time_type new_time = fs::last_write_time(new_dir / rel, file_ec);
    if (file_ec || old_time > new_time + std::chrono::seconds(3)) return false;
  }
  return !ec;
}

void WriteMovedNote(const fs::path& old_dir, const fs::path& new_dir) {
  std::ofstream out(old_dir / kMovedNote, std::ios::binary | std::ios::trunc);
  out << Utf8(new_dir) << "\r\n"
      << "This folder was copied there (Skylanders: one data folder for every game). The copy is "
         "what the games use now; Core of Light asks whether this old folder may be deleted.\r\n";
}

}  // namespace skylanders
