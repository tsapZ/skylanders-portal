// screen_place: a point of the world in the picture (the swap wheel over the Skylander, SkylandersCoreOfLight #280).

#include <cmath>
#include <limits>

#include "portal/screen_place.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {
bool Near(float a, float b) { return std::fabs(a - b) < 0.001f; }
}  // namespace

int main() {
  // A camera at 0, -10, 0 that looks along +y with z up (the view turns that to x right, y up, looking along -z) and a
  // projection of 90 degrees across, 16:9.
  const Matrix view = {1, 0, 0, 0, 0, 0, -1, 0, 0, 1, 0, 0, 0, 0, -10, 1};
  const Matrix projection = {1, 0, 0, 0, 0, 16.0f / 9.0f, 0, 0, 0, 0, -1, -1, 0, 0, -0.1f, 0};
  const Matrix both = Times(view, projection);

  // Straight ahead is the middle; right and up go right and up.
  auto at = OnScreen(both, 0, 0, 0);
  CHECK(at && Near((*at)[0], 0.5f) && Near((*at)[1], 0.5f));
  at = OnScreen(both, 5, 0, 0);
  CHECK(at && Near((*at)[0], 0.75f) && Near((*at)[1], 0.5f));
  at = OnScreen(both, 0, 0, 2.8125f);
  CHECK(at && Near((*at)[0], 0.5f) && Near((*at)[1], 0.25f));

  // Twice as far away is half as far from the middle.
  at = OnScreen(both, 5, 10, 0);
  CHECK(at && Near((*at)[0], 0.625f));

  // Behind the camera, out at a side, far over the top, no number: nothing. A little over the top still counts.
  CHECK(!OnScreen(both, 0, -20, 0));
  CHECK(!OnScreen(both, 11, 0, 0));
  CHECK(!OnScreen(both, 0, 0, 20));
  CHECK(OnScreen(both, 0, 0, 7));
  CHECK(!OnScreen(both, std::numeric_limits<float>::quiet_NaN(), 0, 0));
  return Finish("screen_place");
}
