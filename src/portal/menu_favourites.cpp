#include "portal/menu_favourites.h"

#include <algorithm>
#include <fstream>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"

namespace skylanders::portal {

std::vector<std::string> LoadFavourites(const std::filesystem::path& file) {
  std::vector<std::string> names;
  std::ifstream in(file);
  std::string line;
  while (std::getline(in, line)) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
    if (!line.empty()) names.push_back(std::move(line));
  }
  return names;
}

void SaveFavourites(const std::filesystem::path& file, const std::vector<std::string>& names) {
  std::ofstream out(file, std::ios::trunc);
  for (const std::string& name : names) out << name << "\n";
}

bool HasFavourite(const std::vector<std::string>& names, std::string_view name) {
  return std::find(names.begin(), names.end(), name) != names.end();
}

bool ToggleFavourite(std::vector<std::string>& names, std::string_view name) {
  const auto it = std::find(names.begin(), names.end(), name);
  if (it != names.end()) {
    names.erase(it);
    return false;
  }
  names.emplace_back(name);
  return true;
}

std::vector<size_t> FavouriteCharacters(const std::vector<std::string>& characters,
                                        const std::vector<std::string>& favourites) {
  std::vector<size_t> indices;
  for (size_t i = 0; i < characters.size(); ++i) {
    if (HasFavourite(favourites, characters[i])) indices.push_back(i);
  }
  return indices;
}

std::string FavouriteName(const SkylanderInfo& sky) {
  if (sky.category == "Items") return {};
  // SuperChargers' drivers are characters of their own, with their own toy ids, also the eight named after an older
  // Skylander ("Super Shot Stealth Elf" is no version of Stealth Elf: the older games don't take it). Their versions
  // (Dark, Legendary, Instant) share the id, so the name is the plain figure's.
  for (const SkylanderInfo& driver : AllSkylanders()) {
    if (driver.id == sky.id && driver.category == "SuperChargers") return DisplayName(driver.name);
  }
  std::string name(CharacterName(sky));
  if (name.empty()) name = DisplayName(SwapperBaseName(sky));
  return name;
}

}  // namespace skylanders::portal
