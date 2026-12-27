// own_beside_toy: the player's own figure and the copy of a real toy of the same one (Core of Light #342).

#include <filesystem>
#include <string>
#include <tuple>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/menu_favourites.h"
#include "portal/own_beside_toy.h"
#include "portal/swap_wheel.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

using Sides = std::vector<FileSide>;
constexpr FileSide kOnly = FileSide::kOnly, kOwn = FileSide::kOwn, kToy = FileSide::kToy;

void TestToyCopies() {
  const std::filesystem::path dir = std::filesystem::path("Figures");
  CHECK(IsToyCopy(dir / "real" / "Spyro 44332211.dump", 0x44332211, dir));
  CHECK(IsToyCopy(dir / "real" / "renamed.dump", 0x44332211, dir));
  CHECK(IsToyCopy(dir / "Real" / "sorted" / "Spyro.dump", 0x44332211, dir));
  // Moved out of the folder, as the way around the bug was: still the toy's by its number, in any case.
  CHECK(IsToyCopy(dir / "Spyro AABBCCDD.dump", 0xAABBCCDD, dir));
  CHECK(IsToyCopy(dir / "old" / "spyro aabbccdd before (2).dump", 0xAABBCCDD, dir));
  // The player's own.
  CHECK(!IsToyCopy(dir / "Spyro.dump", 0x44332211, dir));
  CHECK(!IsToyCopy(dir / "Spyro 44332211.dump", 0x11223344, dir));
  CHECK(!IsToyCopy(dir / "Giants" / "real" / "Spyro.dump", 0x44332211, dir));  // another folder of that name
  CHECK(!IsToyCopy(dir / "real.dump", 0x44332211, dir));
  CHECK(!IsToyCopy(dir / "Really" / "Spyro.dump", 0x44332211, dir));
}

void TestSides() {
  const SkylanderInfo* spyro = FindSkylander(16, 0);
  const SkylanderInfo* eruptor = FindSkylander(28, 0);
  if (!spyro || !eruptor) {
    CHECK(false);
    return;
  }
  CHECK(SidesOf({}).empty());
  // Only own files, or only toys, also several of one: nothing is told apart.
  CHECK((SidesOf({{spyro, false}, {spyro, false}, {eruptor, false}}) == Sides{kOnly, kOnly, kOnly}));
  CHECK((SidesOf({{spyro, true}, {spyro, true}, {eruptor, true}}) == Sides{kOnly, kOnly, kOnly}));
  // An own Spyro and a real Eruptor are no pair.
  CHECK((SidesOf({{spyro, false}, {eruptor, true}}) == Sides{kOnly, kOnly}));
  // Both of Spyro, in any order; two toys of him are one side.
  CHECK((SidesOf({{spyro, true}, {eruptor, true}, {spyro, false}, {spyro, true}}) == Sides{kToy, kOnly, kOwn, kToy}));
  // What isn't told apart (a magic item, a crystal, an unknown figure).
  CHECK((SidesOf({{nullptr, true}, {nullptr, false}}) == Sides{kOnly, kOnly}));
}

void TestPicks() {
  CHECK(PickedName("Spyro", kOnly) == "Spyro");
  for (const FileSide side : {kOwn, kToy}) {
    const FileSide other = side == kOwn ? kToy : kOwn;
    const std::string kept = PickedName("Spyro", side);
    CHECK(kept != "Spyro" && kept != PickedName("Spyro", other));
    CHECK(FitsPick(kept, "Spyro", side) == PickFit::kExact);
    CHECK(FitsPick(kept, "Spyro", other) == PickFit::kNo);
    CHECK(FitsPick(kept, "Spyro", kOnly) == PickFit::kExact);  // the other file is gone
    CHECK(FitsPick(kept, "Legendary Spyro", side) == PickFit::kNo);
    // Through the file of the picked versions and back.
    std::vector<std::string> lines;
    SetPickedVersion(lines, "Spyro @ Giants", kept);
    CHECK(PickedVersion(lines, "Spyro @ Giants") == kept);
  }
  // Kept by an older build, or before the toy came.
  CHECK(FitsPick("Spyro", "Spyro", kOnly) == PickFit::kExact);
  CHECK(FitsPick("Spyro", "Spyro", kOwn) == PickFit::kVersion);
  CHECK(FitsPick("Spyro", "Spyro", kToy) == PickFit::kVersion);
  CHECK(FitsPick("", "Spyro", kOnly) == PickFit::kNo);
  CHECK(FitsPick("", "", kOnly) == PickFit::kNo);
  CHECK(FitsPick(" [own]", "", kOwn) == PickFit::kNo);
  // No name in the catalog looks like a mark.
  for (const SkylanderInfo& sky : AllSkylanders()) CHECK(!sky.name.ends_with("]"));
}

void TestPlayedLater() {
  CHECK(PlayedLater({true, 1}, {true, 2}));
  CHECK(!PlayedLater({true, 2}, {true, 1}));
  CHECK(!PlayedLater({true, 2}, {true, 2}));
  CHECK(!PlayedLater({true, 1}, {false, 2}));  // a new file nobody played
  CHECK(PlayedLater({false, 2}, {true, 1}));
}

// The wheel has one place for a Skylander: the side the player chose, whatever was played last.
void TestWheel() {
  const auto place = [](const std::string& picked) {
    std::vector<WheelFigure> figures;
    for (const auto& [key, side, changed] :
         {std::tuple("Spyro.dump", kOwn, 1), std::tuple("real/Spyro 44332211.dump", kToy, 2)}) {
      WheelFigure figure;
      figure.key = key;
      figure.character = figure.name = "Spyro";
      figure.changed = changed;
      figure.picked = FitsPick(picked, "Spyro", side) != PickFit::kNo;
      figures.push_back(figure);
    }
    const auto pages = WheelPages(figures);
    return pages.empty() ? std::string() : pages.front().slots.front();
  };
  CHECK(place("Spyro [own]") == "Spyro.dump");
  CHECK(place("Spyro [toy]") == "real/Spyro 44332211.dump");
  CHECK(place("Spyro") == "real/Spyro 44332211.dump");
  CHECK(place("") == "real/Spyro 44332211.dump");
}

}  // namespace

int main() {
  TestToyCopies();
  TestSides();
  TestPicks();
  TestPlayedLater();
  TestWheel();
  return Finish("own_beside_toy");
}
