#include "portal/picture_ring.h"

#include <chrono>
#include <string>
#include <vector>

#include "test_util.h"

using namespace skylanders::portal;
using namespace std::chrono_literals;

int main() {
  const PictureRing::Clock::time_point start{};
  PictureRing ring(4, 100);
  CHECK(ring.Take().empty());

  // The oldest goes when there are too many.
  for (int i = 0; i < 6; ++i) ring.Add(start + i * 500ms, std::string(10, char('a' + i)));
  std::vector<PictureRing::Picture> pictures = ring.Take();
  REQUIRE_OR_RETURN(pictures.size() == 4);
  CHECK(*pictures.front().bytes == std::string(10, 'c') && pictures.front().when == start + 1000ms);
  CHECK(*pictures.back().bytes == std::string(10, 'f'));
  CHECK(ring.bytes() == 40);

  // Or when they are too big together; one that is too big by itself, and an empty one, change nothing.
  ring.Add(start + 3000ms, std::string(75, 'g'));
  CHECK(ring.Take().size() == 3 && ring.bytes() == 95);
  ring.Add(start + 3500ms, std::string(101, 'h'));
  ring.Add(start + 3500ms, {});
  CHECK(ring.Take().size() == 3 && ring.bytes() == 95);

  // What was taken stays when the ring goes on or is emptied.
  ring.Clear();
  CHECK(ring.Take().empty() && ring.bytes() == 0);
  CHECK(*pictures.front().bytes == std::string(10, 'c'));

  CHECK(RingPictureName(7, start + 3500ms, start + 20s) == "07_16.5s-before.jpg");
  CHECK(RingPictureName(40, start + 21s, start + 20s) == "40_0.0s-before.jpg");
  return Finish("picture_ring");
}
