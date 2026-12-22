// CentredPicture (portal/centred_picture.h): a chest from its body and its lid, a trophy that is higher than wide.
#include "portal/centred_picture.h"

#include "test_util.h"

namespace {

// As portal_menu.h FigureImage.
struct FigureImage {
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;
};

using Layers = std::vector<std::shared_ptr<FigureImage>>;

std::shared_ptr<FigureImage> Blank(int w, int h) {
  auto image = std::make_shared<FigureImage>();
  image->width = w;
  image->height = h;
  image->rgba.assign(size_t(w) * h * 4, 0);
  return image;
}

void Fill(FigureImage& image, int x0, int y0, int x1, int y1, uint8_t red, uint8_t alpha = 255) {
  for (int y = y0; y < y1; ++y) {
    for (int x = x0; x < x1; ++x) {
      uint8_t* px = &image.rgba[(size_t(y) * image.width + x) * 4];
      px[0] = red, px[3] = alpha;
    }
  }
}

const uint8_t* At(const FigureImage& image, int x, int y) { return &image.rgba[(size_t(y) * image.width + x) * 4]; }

}  // namespace

int main() {
  using skylanders::portal::CentredPicture;
  // The body low in its texture, the lid above it: one 40x20 picture in the middle of a 50x50 square.
  auto body = Blank(100, 100), lid = Blank(100, 100);
  Fill(*body, 30, 80, 70, 90, 10);
  Fill(*lid, 30, 70, 70, 82, 200);
  auto chest = CentredPicture(Layers{body, lid});
  CHECK(chest != nullptr);
  CHECK(chest->width == 50 && chest->height == 50);
  CHECK(chest->rgba.size() == 50 * 50 * 4);
  CHECK(At(*chest, 4, 25)[3] == 0 && At(*chest, 5, 25)[3] == 255 && At(*chest, 44, 25)[3] == 255 && At(*chest, 45, 25)[3] == 0);
  CHECK(At(*chest, 25, 14)[3] == 0 && At(*chest, 25, 15)[0] == 200 && At(*chest, 25, 34)[0] == 10 && At(*chest, 25, 35)[3] == 0);
  CHECK(At(*chest, 25, 26)[0] == 200);  // the lid lies over the body
  CHECK(body->rgba[(85 * 100 + 50) * 4] == 10 && body->rgba[(81 * 100 + 50) * 4] == 10);  // the layers stay as they are

  // Half see-through over solid is solid; a fringe is no part of the picture; another size is left out.
  auto under = Blank(8, 8), over = Blank(8, 8);
  Fill(*under, 0, 0, 8, 8, 100);
  Fill(*over, 0, 0, 8, 8, 200, 128);
  auto mixed = CentredPicture(Layers{under, over, Blank(4, 4)});
  CHECK(mixed && mixed->width == 10);
  CHECK(At(*mixed, 5, 5)[3] == 255 && At(*mixed, 5, 5)[0] >= 149 && At(*mixed, 5, 5)[0] <= 151);
  auto fringe = Blank(20, 20);
  Fill(*fringe, 0, 0, 20, 20, 50, 10);
  Fill(*fringe, 8, 4, 12, 12, 50);
  CHECK(CentredPicture(Layers{fringe})->width == 10);

  // Nothing there, nothing visible, or fewer bytes than its size says.
  CHECK(!CentredPicture(Layers{}));
  CHECK(!CentredPicture(Layers{nullptr, Blank(4, 4)}));
  auto broken = Blank(4, 4);
  broken->rgba.resize(7);
  CHECK(!CentredPicture(Layers{broken}));
  return Finish("centred picture");
}
