// menu_favourites: the favourites file and the characters it picks (SkylandersCoreOfLight #93).

#include <cstdio>
#include <filesystem>
#include <fstream>
#include <set>
#include <string>
#include <utility>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "portal/menu_favourites.h"
#include "test_util.h"

using namespace skylanders::portal;
namespace fs = std::filesystem;

int main() {
  const fs::path dir = fs::temp_directory_path() / L"skylanders_menu_favourites_test";
  std::error_code ec;
  fs::remove_all(dir, ec);
  fs::create_directories(dir, ec);
  const fs::path file = dir / L"portal_menu_favourites_p1.txt";

  // A missing file has no favourites.
  CHECK(LoadFavourites(file).empty());

  // One name per line, blank lines skipped, UTF-8 kept, a trailing CR dropped.
  {
    std::ofstream out(file, std::ios::binary);
    out << "Chop Chop\n\n\xC3\x9C" "bercharge\r\nSpyro\n";
  }
  std::vector<std::string> names = LoadFavourites(file);
  CHECK(names.size() == 3);
  CHECK(names.size() == 3 && names[0] == "Chop Chop");
  CHECK(names.size() == 3 && names[1] == "\xC3\x9C" "bercharge");
  CHECK(names.size() == 3 && names[2] == "Spyro");

  // Toggling adds at the end and removes the first match.
  CHECK(ToggleFavourite(names, "Eruptor"));
  CHECK(names.back() == "Eruptor");
  CHECK(!ToggleFavourite(names, "Spyro"));
  CHECK(!HasFavourite(names, "Spyro"));
  CHECK(HasFavourite(names, "Chop Chop"));

  // Writing keeps the order.
  SaveFavourites(file, names);
  CHECK(LoadFavourites(file) == names);

  // An empty list leaves an empty file.
  SaveFavourites(file, {});
  CHECK(LoadFavourites(file).empty());

  // The characters picked from the library, in its order and each once.
  const std::vector<std::string> characters = {"Spyro", "Chop Chop", "Bash", "Chop Chop"};
  const std::vector<std::string> favourites = {"Chop Chop", "Eruptor"};
  const std::vector<size_t> picked = FavouriteCharacters(characters, favourites);
  CHECK(picked.size() == 2);
  CHECK(picked.size() == 2 && picked[0] == 1 && picked[1] == 3);

  // The name a figure's favourite is kept under: its character's for every version, the
  // swapper's for both halves, none for a magic item.
  const SkylanderInfo* legendary = nullptr;
  const SkylanderInfo* bottom = nullptr;
  const SkylanderInfo* item = nullptr;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (!legendary && sky.name == "Legendary Chop Chop") legendary = &sky;
    if (!bottom && GetSwapperHalf(sky) == SwapperHalf::kBottom && SwapperPartner(sky)) bottom = &sky;
    if (!item && sky.category == "Items") item = &sky;
  }
  CHECK(legendary && FavouriteName(*legendary) == "Chop Chop");
  CHECK(bottom && !FavouriteName(*bottom).empty());
  CHECK(bottom && FavouriteName(*bottom) == FavouriteName(*SwapperPartner(*bottom)));
  CHECK(item && FavouriteName(*item).empty());

  // SuperChargers' drivers are their own characters, their versions under the plain figure's name; the older
  // Skylanders they are named after keep theirs.
  int drivers = 0;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.name == "Super Shot Stealth Elf" || sky.name == "Dark Super Shot Stealth Elf") {
      ++drivers;
      CHECK(FavouriteName(sky) == "Super Shot Stealth Elf");
    }
    if (sky.name == "Dark Spitfire") {
      ++drivers;
      CHECK(FavouriteName(sky) == "Spitfire");
    }
    if (sky.name == "Stealth Elf") CHECK(FavouriteName(sky) == "Stealth Elf");
  }
  CHECK(drivers == 3);

  // The version a player picked: one per character, replaced in place, a character whose name starts another kept apart.
  std::vector<std::string> versions;
  SetPickedVersion(versions, "Spyro", "Mega Ram Spyro (Series 3)");
  SetPickedVersion(versions, "Spy", "Spy (Series 2)");
  SetPickedVersion(versions, "Spyro", "Spyro (Series 2)");
  SetPickedVersion(versions, "", "nobody");
  CHECK(versions.size() == 2);
  CHECK(PickedVersion(versions, "Spyro") == "Spyro (Series 2)");
  CHECK(PickedVersion(versions, "Spy") == "Spy (Series 2)");
  CHECK(PickedVersion(versions, "Sp").empty() && PickedVersion({}, "Spyro").empty());

  // One per tab too ("Spyro @ Giants"), apart from the character's own.
  SetPickedVersion(versions, "Spyro @ Giants", "Spyro (Series 2)");
  SetPickedVersion(versions, "Spyro", "Dark Spyro");
  CHECK(PickedVersion(versions, "Spyro @ Giants") == "Spyro (Series 2)" && PickedVersion(versions, "Spyro") == "Dark Spyro");

  // The portal menu keeps a card's version by its catalog name and steps on from there: with two of the same name on one
  // card it would never get past the first.
  std::set<std::pair<std::string, std::string>> on_cards;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.category == "Items" || sky.category == "Creation Crystals" || GetSwapperHalf(sky) == SwapperHalf::kBottom) continue;
    const bool is_new = on_cards.emplace(FavouriteName(sky), std::string(sky.name)).second;
    if (!is_new) std::printf("twice on one card: %s\n", std::string(sky.name).c_str());
    CHECK(is_new);
  }

  // What a card offers: Spyro in Spyro's Adventure without files of later games has only the game's own versions, with a
  // Series 2 file one more, with the later games' figures on all of them.
  const auto spyros = [](std::string_view game, std::string_view file, bool later) {
    std::set<std::string> names;
    for (const SkylanderInfo& sky : AllSkylanders()) {
      if (sky.category == "Items" || FavouriteName(sky) != "Spyro") continue;
      if (OffersVersion(sky, sky.name == file, game, later)) names.emplace(sky.name);
    }
    return names;
  };
  const std::set<std::string> own = spyros("Spyro's Adventure", "", false);
  CHECK((own == std::set<std::string>{"Spyro", "Dark Spyro", "Legendary Spyro"}));
  std::set<std::string> with_file = spyros("Spyro's Adventure", "Spyro (Series 2)", false);
  CHECK(with_file.size() == own.size() + 1 && with_file.erase("Spyro (Series 2)") == 1 && with_file == own);
  // Giants has its own and the earlier game's, not Swap Force's.
  const std::set<std::string> giants = spyros("Giants", "", false);
  CHECK(giants.size() == own.size() + 1 && giants.contains("Spyro (Series 2)"));
  const std::set<std::string> all = spyros("Spyro's Adventure", "", true);
  CHECK(all.size() > giants.size() && all == spyros("", "", false) && all == spyros("Imaginators", "", false));

  CHECK(SeriesOf("Spyro") == 1 && SeriesOf("Spyro (Series 2)") == 2);
  CHECK(SeriesOf("Tidal Wave Gill Grunt (Series 4)") == 4 && SeriesOf("Broken (Series ") == 1);

  fs::remove_all(dir, ec);
  return Finish("menu_favourites");
}
