// FindImaginatorPicture (portal/imaginator_picture.h): whose picture goes on a creation crystal's card (CoL #296).
#include "portal/imaginator_picture.h"

#include <fstream>

#include "test_util.h"

int main() {
  using namespace skylanders::portal;
  namespace fs = std::filesystem;
  const fs::path figures = fs::temp_directory_path() / "skylanders_imaginator_picture_test";
  std::error_code ec;
  fs::remove_all(figures, ec);
  fs::create_directories(figures / "Imaginators");
  const fs::path file = figures / "Fire Knight 0.dump";
  const auto touch = [](const fs::path& path) { std::ofstream(path) << "x"; };

  CHECK(FindImaginatorPicture(figures, file, "Blaze", 0x1234ABCD).empty());
  touch(GameImaginatorPicture(figures, 0x1234ABCD));
  CHECK(FindImaginatorPicture(figures, file, "Blaze", 0x1234ABCD).filename() == "1234ABCD.png");
  CHECK(FindImaginatorPicture(figures, file, "Blaze", 0x1234ABCE).empty());  // another crystal's
  touch(figures / "Imaginators" / "Blaze.png");
  CHECK(FindImaginatorPicture(figures, {}, "Blaze", 0x1234ABCD).filename() == "Blaze.png");  // a real crystal
  touch(figures / "Fire Knight 0.png");
  CHECK(FindImaginatorPicture(figures, file, "Blaze", 0x1234ABCD).filename() == "Fire Knight 0.png");

  CHECK(PictureFileName("A/B: C?") == "A_B_ C_");
  CHECK(PictureFileName("..").empty() && PictureFileName("Dot. ") == "Dot");
  fs::remove_all(figures, ec);
  return Finish("imaginator picture");
}
