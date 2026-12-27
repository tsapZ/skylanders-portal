#include "portal/figure_file.h"

#include <algorithm>
#include <cerrno>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <fstream>
#include <mutex>
#include <random>
#include <string>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <io.h>
#else
#include <unistd.h>
#endif

namespace skylanders::portal {

namespace {

// The system's error number of the file call just made (a stream only says that it failed).
int LastFileError() {
#ifdef _WIN32
  return static_cast<int>(GetLastError());
#else
  return errno;
#endif
}

bool DiskFull(int code) {
#ifdef _WIN32
  return code == ERROR_DISK_FULL || code == ERROR_HANDLE_DISK_FULL || code == ERROR_DISK_QUOTA_EXCEEDED;
#else
  return code == ENOSPC || code == EDQUOT;
#endif
}

// What was written to `file` is on the disk, not only in the system's memory.
bool FlushToDisk(std::FILE* file) {
  if (std::fflush(file) != 0) return false;
#ifdef _WIN32
  return _commit(_fileno(file)) == 0;
#else
  return fsync(fileno(file)) == 0;
#endif
}

bool IsReadOnly(const std::filesystem::path& path) {
  std::error_code ec;
  const std::filesystem::file_status status = std::filesystem::status(path, ec);
  return !ec && std::filesystem::exists(status) &&
         (status.permissions() & std::filesystem::perms::owner_write) == std::filesystem::perms::none;
}

}  // namespace

std::optional<FigureData> LoadFigureFile(const std::filesystem::path& path) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(path, ec)) return std::nullopt;
  if (std::filesystem::file_size(path, ec) != kFigureSize || ec) return std::nullopt;

  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  FigureData data{};
  in.read(reinterpret_cast<char*>(data.data()), static_cast<std::streamsize>(data.size()));
  if (in.gcount() != static_cast<std::streamsize>(data.size())) return std::nullopt;
  return data;
}

std::optional<FigureData> LoadFigureFileKept(const std::filesystem::path& path, std::filesystem::file_time_type mtime,
                                             std::uintmax_t size) {
  // Not a figure by the listing: asked again the slow way, a listing may be behind for a linked file.
  if (size != kFigureSize) return LoadFigureFile(path);
  using Kept = std::pair<std::filesystem::file_time_type, FigureData>;
  static std::mutex mutex;
  static auto& kept = *new std::unordered_map<std::filesystem::path::string_type, Kept>;  // a thread may still read at the end
  {
    std::lock_guard lock(mutex);
    if (const auto it = kept.find(path.native()); it != kept.end() && it->second.first == mtime) return it->second.second;
  }
  std::optional<FigureData> data = LoadFigureFile(path);
  if (data && mtime + std::chrono::seconds(4) < std::filesystem::file_time_type::clock::now()) {
    std::lock_guard lock(mutex);
    kept.insert_or_assign(path.native(), Kept{mtime, *data});
  }
  return data;
}

bool SaveFigureFileAtomic(const std::filesystem::path& path, const FigureData& data, SaveError* failure, int tries,
                          bool on_disk) {
  const auto fail = [failure](SaveFailure what, int code) {
    if (failure) *failure = {DiskFull(code) ? SaveFailure::kFull : what, code};
    return false;
  };
  if (failure) *failure = {};
  // Random per-call sibling name opened exclusively with C's "x" (O_CREAT|O_EXCL on POSIX,
  // CREATE_NEW on Windows) so a planted "<path>.tmp" symlink cannot be followed to overwrite
  // another file, while keeping the rename atomic on the same filesystem. Not C++23's
  // ios::noreplace: with libc++ and other files of the program built as C++20, the linker may
  // take their inline filebuf::open, which refuses that mode (2026-12-23, the 3DS port).
  std::random_device rd;
  std::seed_seq seed{rd(), rd(), rd(), rd()};
  std::mt19937_64 rng(seed);
  char name[48];
  std::snprintf(name, sizeof(name), "figure-%016llx%016llx.tmp",
                static_cast<unsigned long long>(rng()), static_cast<unsigned long long>(rng()));
  const std::filesystem::path tmp = path.parent_path() / std::filesystem::path(name);
  {
#ifdef _WIN32
    std::FILE* out = _wfopen(tmp.c_str(), L"wbx");
#else
    std::FILE* out = std::fopen(tmp.c_str(), "wbx");
#endif
    if (!out) return fail(SaveFailure::kFolder, LastFileError());
    bool written = std::fwrite(data.data(), 1, data.size(), out) == data.size() && (!on_disk || FlushToDisk(out));
    int code = written ? 0 : LastFileError();
    if (std::fclose(out) != 0) {  // writes what the stream still holds: a full disk shows only here
      if (written) code = LastFileError();
      written = false;
    }
    if (!written) {
      std::error_code ignore;
      std::filesystem::remove(tmp, ignore);
      return fail(SaveFailure::kFolder, code);
    }
  }
  const bool read_only = IsReadOnly(path);
  std::error_code ec;
  for (int attempt = 0;; ++attempt) {
    std::filesystem::rename(tmp, path, ec);
    if (!ec) return true;
    if (read_only || attempt + 1 >= tries) break;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  std::error_code ignore;
  std::filesystem::remove(tmp, ignore);
  return fail(read_only ? SaveFailure::kReadOnly : SaveFailure::kInUse, ec.value());
}

bool FlushFigureFile(const std::filesystem::path& path) {
#ifdef _WIN32
  const HANDLE file = CreateFileW(path.c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr,
                                  OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
  if (file == INVALID_HANDLE_VALUE) return false;
  const bool flushed = FlushFileBuffers(file) != 0;
  CloseHandle(file);
  return flushed;
#else
  std::FILE* file = std::fopen(path.c_str(), "rb+");
  if (!file) return false;
  const bool flushed = FlushToDisk(file);
  std::fclose(file);
  return flushed;
#endif
}

namespace {

// The extension in lower case, without the dot ("dump", "sky"); ASCII only, as the ones compared.
std::string LowerExtension(const std::filesystem::path& path) {
  std::string ext;
  for (const char32_t c : path.extension().u32string()) {
    if (c == U'.') continue;
    ext += c < 0x80 ? char(c >= U'A' && c <= U'Z' ? c - U'A' + U'a' : c) : '?';
  }
  return ext;
}

}  // namespace

bool IsFigureFileName(const std::filesystem::path& path) {
  const std::string ext = LowerExtension(path);
  return ext == "dump" || ext == "sky" || ext == "bin" || ext == "dmp";
}

std::filesystem::path FigureBackupDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  std::error_code ec;
  std::filesystem::path rel = std::filesystem::relative(file, figures_dir, ec);
  if (ec || rel.empty() || *rel.begin() == "..") rel = std::filesystem::path("Other") / file.filename();
  const std::string ext = LowerExtension(rel);
  rel.replace_extension();
  if (!ext.empty() && ext != "dump") rel += " (" + ext + ")";
  return figures_dir.parent_path() / "Backups" / "Figures" / rel;
}

bool OlderFigureBackup(const std::filesystem::path& a, const std::filesystem::path& b) {
  // The name without " (2)", and the 2; 1 for a name without a number.
  const auto parts = [](const std::filesystem::path& path) {
    std::u8string name = path.stem().u8string();
    unsigned number = 1;
    const size_t open = name.rfind(u8" (");
    if (open != std::u8string::npos && name.back() == u8')') {
      const std::u8string digits = name.substr(open + 2, name.size() - open - 3);
      if (!digits.empty() && digits.size() < 9 && digits.find_first_not_of(u8"0123456789") == std::u8string::npos) {
        number = 0;
        for (const char8_t digit : digits) number = number * 10 + unsigned(digit - u8'0');
        name.resize(open);
      }
    }
    return std::pair(std::move(name), number);
  };
  return parts(a) < parts(b);
}

std::string FigureBackupName() {
  const std::time_t now = std::time(nullptr);
  std::tm local{};
#ifdef _WIN32
  localtime_s(&local, &now);
#else
  localtime_r(&now, &local);
#endif
  char text[40] = {};
  std::strftime(text, sizeof(text), "%Y-%m-%d %H-%M-%S", &local);
  return text;
}

std::filesystem::path BackUpFigureFile(const std::filesystem::path& file, const std::filesystem::path& backup_dir,
                                       int keep, std::string_view name) {
  std::error_code ec;
  if (!std::filesystem::is_regular_file(file, ec)) return {};
  std::filesystem::create_directories(backup_dir, ec);
  if (ec) return {};
  std::string file_name(name);
  if (file_name.empty()) file_name = FigureBackupName() + ".dump";
  std::filesystem::path copy = backup_dir / file_name;
  if (std::filesystem::exists(copy, ec)) {  // two within a second
    copy = UniqueFigurePath(backup_dir, std::string_view(file_name).substr(0, file_name.rfind('.')));
  }
  std::filesystem::copy_file(file, copy, std::filesystem::copy_options::overwrite_existing, ec);
  if (ec) return {};
  // As good as it goes: a read-only file's copy can't be opened for it, and is a good copy all the same.
#ifdef _WIN32
  std::FILE* written = _wfopen(copy.c_str(), L"r+b");
#else
  std::FILE* written = std::fopen(copy.c_str(), "r+b");
#endif
  if (written) {
    FlushToDisk(written);
    std::fclose(written);
  }
  // The oldest go first.
  std::vector<std::filesystem::path> copies;
  for (std::filesystem::directory_iterator it(backup_dir, ec), end; !ec && it != end; it.increment(ec)) {
    if (it->path().extension() == ".dump" && it->path().filename() != copy.filename()) copies.push_back(it->path());
  }
  std::sort(copies.begin(), copies.end(), OlderFigureBackup);
  for (size_t i = 0; keep >= 0 && i < copies.size() && copies.size() - i + 1 > static_cast<size_t>(keep); ++i) {
    std::error_code ignore;
    std::filesystem::remove(copies[i], ignore);
  }
  return copy;
}

std::vector<std::filesystem::path> ListFigureBackups(const std::filesystem::path& backup_dir) {
  std::vector<std::filesystem::path> copies;
  std::error_code ec;
  for (std::filesystem::directory_iterator it(backup_dir, ec), end; !ec && it != end; it.increment(ec)) {
    const std::filesystem::path& path = it->path();
    std::error_code size_ec;
    if (path.extension() != ".dump" || !it->is_regular_file(size_ec)) continue;
    if (std::filesystem::file_size(path, size_ec) != kFigureSize || size_ec) continue;
    copies.push_back(path);
  }
  std::sort(copies.begin(), copies.end(), [](const auto& a, const auto& b) { return OlderFigureBackup(b, a); });
  return copies;
}

bool RestoreFigureBackup(const std::filesystem::path& backup, const std::filesystem::path& file,
                         const std::filesystem::path& backup_dir) {
  // Read before backing up: that may delete the oldest copy, which can be this one.
  const std::optional<FigureData> data = LoadFigureFile(backup);
  if (!data) return false;
  std::error_code ec;
  if (std::filesystem::exists(file, ec) && BackUpFigureFile(file, backup_dir).empty()) return false;
  return SaveFigureFileAtomic(file, *data, nullptr, 5, true);
}

namespace {

uint16_t Crc16Ccitt(const uint8_t* data, size_t size, uint16_t crc) {
  for (size_t i = 0; i < size; ++i) {
    crc ^= static_cast<uint16_t>(data[i]) << 8;
    for (int bit = 0; bit < 8; ++bit) {
      crc = (crc & 0x8000) ? static_cast<uint16_t>((crc << 1) ^ 0x1021)
                            : static_cast<uint16_t>(crc << 1);
    }
  }
  return crc;
}

void WriteU16LE(FigureData& data, size_t offset, uint16_t value) {
  data[offset] = static_cast<uint8_t>(value & 0xFF);
  data[offset + 1] = static_cast<uint8_t>(value >> 8);
}

}  // namespace

uint16_t ReadFigureId(const FigureData& data) {
  return static_cast<uint16_t>(data[0x10] | (static_cast<uint16_t>(data[0x11]) << 8));
}

uint16_t ReadFigureVariant(const FigureData& data) {
  return static_cast<uint16_t>(data[0x1C] | (static_cast<uint16_t>(data[0x1D]) << 8));
}

bool IsWholeTag(const FigureData& data) {
  return Crc16Ccitt(data.data(), 0x1E, 0xFFFF) == (data[0x1E] | (static_cast<uint16_t>(data[0x1F]) << 8));
}

FigureData CreateBlankFigure(uint16_t id, uint16_t variant, std::array<uint8_t, 4> serial) {
  FigureData data{};
  data[0] = serial[0];
  data[1] = serial[1];
  data[2] = serial[2];
  data[3] = serial[3];
  data[4] = static_cast<uint8_t>(serial[0] ^ serial[1] ^ serial[2] ^ serial[3]);
  data[5] = 0x81;
  data[6] = 0x01;
  data[7] = 0x0F;
  WriteU16LE(data, 0x10, id);
  WriteU16LE(data, 0x1C, variant);
  const uint16_t crc = Crc16Ccitt(data.data(), 0x1E, 0xFFFF);
  WriteU16LE(data, 0x1E, crc);
  // Little-endian bytes of the sector-trailer access-bit constants (0x690F0F0F for sector 0,
  // 0x69080F7F for sectors 1-15) -- these are raw memcpy'd bytes of a native uint32_t, not the
  // constant's digits read left-to-right.
  for (int sector = 0; sector < 16; ++sector) {
    const size_t offset = static_cast<size_t>(sector) * 0x40 + 0x36;
    if (sector == 0) {
      data[offset] = 0x0F;
      data[offset + 1] = 0x0F;
      data[offset + 2] = 0x0F;
      data[offset + 3] = 0x69;
    } else {
      data[offset] = 0x7F;
      data[offset + 1] = 0x0F;
      data[offset + 2] = 0x08;
      data[offset + 3] = 0x69;
    }
  }
  return data;
}

FigureData CreateBlankFigure(uint16_t id, uint16_t variant) {
  std::random_device rd;
  std::array<uint8_t, 4> serial{};
  for (auto& b : serial) b = static_cast<uint8_t>(rd());
  return CreateBlankFigure(id, variant, serial);
}

std::filesystem::path UniqueFigurePath(const std::filesystem::path& dir, std::string_view name) {
  // Built entirely from UTF-8 (path::u8string()/the char8_t constructor), not path::native(): that
  // returns std::wstring on Windows but std::string on Linux/macOS, so concatenating it with wide
  // string literals compiles only on Windows.
  const std::u8string u8name(reinterpret_cast<const char8_t*>(name.data()), name.size());
  const std::u8string base = std::filesystem::path(u8name).u8string();
  auto with_suffix = [&](const std::string& suffix) {
    const std::u8string u8suffix(reinterpret_cast<const char8_t*>(suffix.data()), suffix.size());
    return dir / std::filesystem::path(base + u8suffix);
  };
  std::filesystem::path candidate = with_suffix(".dump");
  for (int n = 2; std::filesystem::exists(candidate); ++n) {
    candidate = with_suffix(" (" + std::to_string(n) + ").dump");
  }
  return candidate;
}

}  // namespace skylanders::portal
