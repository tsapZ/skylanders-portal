#include "portal/photo_file.h"

#include <system_error>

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
  const std::string stem = name.ends_with(".png") ? name.substr(0, name.size() - 4) : name;
  for (int n = 1; n <= 100; ++n) {
    const std::string file = stem + (n == 1 ? "" : " (" + std::to_string(n) + ")") + ".png";
    const std::filesystem::path path = folder / std::filesystem::path(std::u8string(file.begin(), file.end()));
    std::error_code ec;
    if (!std::filesystem::exists(path, ec) && !ec) return path;
  }
  return {};
}

}  // namespace skylanders::portal
