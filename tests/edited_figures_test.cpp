#include "portal/edited_figures.h"

#include <filesystem>

#include "test_util.h"

using namespace skylanders::portal;

int main() {
  const std::filesystem::path dir = std::filesystem::temp_directory_path() / "skylanders_edited_figures_test";
  std::filesystem::remove_all(dir);
  std::filesystem::create_directories(dir);

  FigureEdit a;
  a.gold = 10;
  FigureEdit b = a;
  b.hat = 3;
  b.nickname = "Blub";
  CHECK(!EditsProgress(a, a));
  CHECK(!EditsProgress(a, b));  // looks only
  b.gold = 11;
  CHECK(EditsProgress(a, b));
  b = a;
  b.basic = 1;
  CHECK(EditsProgress(a, b));
  b = a;
  b.heroic = 1;
  CHECK(EditsProgress(a, b));

  FigureData one{}, two{}, none{};
  one[0] = 1, one[0x10] = 4;
  two[0] = 2, two[0x10] = 4;
  CHECK(EditedFigureKey(one).size() == 16);
  CHECK(EditedFigureKey(one) != EditedFigureKey(two));
  CHECK(EditedFigureKey(none).empty());

  CHECK(ReadEditedFigures(dir).empty());
  CHECK(!SetFigureEdited(dir, none, true));
  CHECK(SetFigureEdited(dir, one, false));  // nothing to do, no file
  CHECK(!std::filesystem::exists(dir / "edited_figures.txt"));
  CHECK(SetFigureEdited(dir, one, true));
  CHECK(SetFigureEdited(dir, two, true));
  CHECK(SetFigureEdited(dir, two, true));
  CHECK(ReadEditedFigures(dir).size() == 2);
  // What a game writes to the figure later doesn't take it off the list.
  one[0x90] = 77;
  CHECK(ReadEditedFigures(dir).contains(EditedFigureKey(one)));
  CHECK(SetFigureEdited(dir, one, false));
  CHECK(!ReadEditedFigures(dir).contains(EditedFigureKey(one)));
  CHECK(ReadEditedFigures(dir).size() == 1);
  CHECK(!std::filesystem::exists(dir / "edited_figures.txt.new"));
  CHECK(!SetFigureEdited(dir / "not there", one, true));

  std::filesystem::remove_all(dir);
  return Finish("edited_figures");
}
