#include "portal/photo_file.h"

#include <algorithm>
#include <chrono>
#include <mutex>
#include <system_error>
#include <vector>

namespace skylanders::portal {
namespace {

// Letters of a level's name that a file name can't hold go; spaces stay single and don't end it.
std::string Tidy(std::string_view text) {
  std::string out;
  for (const char c : text) {
    const auto u = static_cast<unsigned char>(c);
    const bool bad = u < 32 || u == 127 || std::string_view("<>:\"/|?*\\").find(c) != std::string_view::npos;
    const char kept = bad ? ' ' : c;
    if (kept == ' ' && (out.empty() || out.back() == ' ')) continue;
    out += kept;
  }
  // A whole letter at the cut: never half of a UTF-8 one.
  constexpr size_t kLongest = 80;
  if (out.size() > kLongest) {
    size_t end = kLongest;
    while (end > 0 && (static_cast<unsigned char>(out[end]) & 0xC0) == 0x80) --end;
    out.resize(end);
  }
  while (!out.empty() && (out.back() == ' ' || out.back() == '.')) out.pop_back();
  return out;
}

// The pictures being written: their files aren't there yet, but their names are taken.
std::mutex g_names_mutex;
std::vector<std::filesystem::path> g_names;

std::filesystem::path FreePath(const std::filesystem::path& folder, const std::string& name) {
  const std::string stem = name.ends_with(".png") ? name.substr(0, name.size() - 4) : name;
  for (int n = 1; n <= 100; ++n) {
    const std::string file = stem + (n == 1 ? "" : " (" + std::to_string(n) + ")") + ".png";
    const std::filesystem::path path = folder / std::filesystem::path(std::u8string(file.begin(), file.end()));
    if (std::find(g_names.begin(), g_names.end(), path) != g_names.end()) continue;
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec) return path;
  }
  return {};
}

// A name of its own for as long as the picture is written.
class TakenName {
 public:
  TakenName(const std::filesystem::path& folder, const std::string& name) {
    std::lock_guard lock(g_names_mutex);
    path_ = FreePath(folder, name);
    if (!path_.empty()) g_names.push_back(path_);
  }
  ~TakenName() {
    std::lock_guard lock(g_names_mutex);
    std::erase(g_names, path_);
  }
  TakenName(const TakenName&) = delete;
  TakenName& operator=(const TakenName&) = delete;
  const std::filesystem::path& path() const { return path_; }

 private:
  std::filesystem::path path_;
};

}  // namespace

std::string PhotoFileName(std::string_view game, std::string_view level, const std::tm& when) {
  char stamp[32] = {};
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H.%M.%S", &when);
  std::string name = Tidy(game);
  if (name.empty()) name = "Skylanders";
  if (const std::string place = Tidy(level); !place.empty()) name += " - " + place;
  return name + " - " + stamp + ".png";
}

std::filesystem::path FreePhotoPath(const std::filesystem::path& folder, const std::string& name) {
  std::lock_guard lock(g_names_mutex);
  return FreePath(folder, name);
}

int SavePhoto(std::span<const std::filesystem::path> folders, const std::string& name,
              const std::function<bool(const std::filesystem::path&)>& write) {
  for (size_t k = 0; k < folders.size(); ++k) {
    std::error_code ec;
    if (folders[k].empty()) continue;
    std::filesystem::create_directories(folders[k], ec);
    if (!std::filesystem::is_directory(folders[k], ec)) continue;
    const TakenName taken(folders[k], name);
    if (!taken.path().empty() && write(taken.path())) return int(k);
  }
  return -1;
}

int RemoveUnfinishedPhotos(const std::filesystem::path& folder) {
  std::error_code ec;
  std::vector<std::filesystem::path> old;
  const auto limit = std::filesystem::file_time_type::clock::now() - std::chrono::hours(1);
  for (std::filesystem::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
    const std::u8string file = it->path().filename().u8string();
    if (file.size() != 40 || !file.starts_with(u8"png-") || !file.ends_with(u8".tmp")) continue;
    if (file.find_first_not_of(u8"0123456789abcdef", 4) != 36) continue;
    std::error_code one;
    if (it->is_symlink(one) || !it->is_regular_file(one) || one) continue;
    const auto written = it->last_write_time(one);
    if (!one && written < limit) old.push_back(it->path());
  }
  int gone = 0;
  for (const std::filesystem::path& path : old) gone += std::filesystem::remove(path, ec) ? 1 : 0;
  return gone;
}

}  // namespace skylanders::portal
