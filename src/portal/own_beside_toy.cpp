#include "portal/own_beside_toy.h"

#include <algorithm>
#include <cstdio>
#include <iterator>
#include <unordered_map>
#include <utility>

namespace skylanders::portal {
namespace {

// Behind a version's name in the file of the picked versions. No name in the catalog ends like that.
constexpr std::string_view kOwnMark = " [own]";
constexpr std::string_view kToyMark = " [toy]";

std::string LowerText(const std::filesystem::path& path) {
  const std::u8string text = path.generic_u8string();
  std::string out(text.begin(), text.end());
  std::ranges::transform(out, out.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; });
  return out;
}

}  // namespace

bool IsToyCopy(const std::filesystem::path& file, uint32_t uid, const std::filesystem::path& figures_dir) {
  if (!figures_dir.empty()) {
    const std::filesystem::path inside = file.lexically_normal().lexically_relative(figures_dir.lexically_normal());
    if (std::distance(inside.begin(), inside.end()) > 1 && LowerText(*inside.begin()) == "real") return true;
  }
  char number[16];
  std::snprintf(number, sizeof(number), "%08x", unsigned(uid));
  return LowerText(file.stem()).find(number) != std::string::npos;
}

std::vector<FileSide> SidesOf(const std::vector<SideFile>& files) {
  struct Has {
    bool own = false, toy = false;
  };
  std::unordered_map<const SkylanderInfo*, Has> figures;
  for (const SideFile& file : files) {
    if (file.sky) (file.toy ? figures[file.sky].toy : figures[file.sky].own) = true;
  }
  std::vector<FileSide> sides;
  sides.reserve(files.size());
  for (const SideFile& file : files) {
    const Has has = file.sky ? figures[file.sky] : Has{};
    sides.push_back(!has.own || !has.toy ? FileSide::kOnly : file.toy ? FileSide::kToy : FileSide::kOwn);
  }
  return sides;
}

std::string PickedName(std::string_view name, FileSide side) {
  std::string picked(name);
  if (side != FileSide::kOnly) picked += side == FileSide::kToy ? kToyMark : kOwnMark;
  return picked;
}

PickFit FitsPick(std::string_view picked, std::string_view name, FileSide side) {
  std::optional<FileSide> kept;
  for (const auto& [mark, of] : {std::pair(kOwnMark, FileSide::kOwn), std::pair(kToyMark, FileSide::kToy)}) {
    if (!picked.ends_with(mark)) continue;
    picked.remove_suffix(mark.size());
    kept = of;
    break;
  }
  if (name.empty() || picked != name) return PickFit::kNo;
  if (side == FileSide::kOnly) return PickFit::kExact;
  if (!kept) return PickFit::kVersion;
  return *kept == side ? PickFit::kExact : PickFit::kNo;
}

bool PlayedLater(const SidePlay& first, const SidePlay& second) {
  return first.played != second.played ? second.played : second.changed > first.changed;
}

}  // namespace skylanders::portal
