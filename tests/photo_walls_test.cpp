// photo_walls: the photo camera in front of walls, above the ground, along both, and back out of where it can't be.

#include <algorithm>
#include <cmath>
#include <vector>

#include "portal/photo_camera.h"
#include "portal/photo_walls.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

float Far(PhotoVec a, PhotoVec b) {
  const float x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
  return std::sqrt(x * x + y * y + z * z);
}

// A level of rectangles along the axes: `axis` 0 to 2 is the normal's, `side` where it points, `at` the place on it; from
// `lo` to `hi` on the other two axes (in x, y, z order).
struct Side {
  int axis;
  float side, at;
  float lo[2], hi[2];
};

struct Level {
  std::vector<Side> sides;
  bool two_sided = false;
  mutable int rays = 0;

  bool Ray(PhotoVec from, PhotoVec to, PhotoHit& hit) const {
    ++rays;
    const float a[3] = {from.x, from.y, from.z}, b[3] = {to.x, to.y, to.z};
    float nearest = 2;
    for (const Side& s : sides) {
      const float way = b[s.axis] - a[s.axis];
      if (way == 0 || (!two_sided && way * s.side > 0)) continue;
      const float t = (s.at - a[s.axis]) / way;
      if (t < 0 || t > 1 || t >= nearest) continue;
      float p[3];
      for (int i = 0; i < 3; ++i) p[i] = a[i] + (b[i] - a[i]) * t;
      p[s.axis] = s.at;
      const int u = s.axis == 0 ? 1 : 0, v = s.axis == 2 ? 1 : 2;
      if (p[u] < s.lo[0] || p[u] > s.hi[0] || p[v] < s.lo[1] || p[v] > s.hi[1]) continue;
      nearest = t;
      hit.point = {p[0], p[1], p[2]};
      float n[3] = {};
      n[s.axis] = way > 0 ? -1.0f : 1.0f;
      hit.normal = {n[0], n[1], n[2]};
    }
    return nearest <= 1;
  }
  // A block with its six sides to the outside.
  void Block(PhotoVec lo, PhotoVec hi) {
    const float l[3] = {lo.x, lo.y, lo.z}, h[3] = {hi.x, hi.y, hi.z};
    for (int axis = 0; axis < 3; ++axis) {
      const int u = axis == 0 ? 1 : 0, v = axis == 2 ? 1 : 2;
      sides.push_back({axis, -1, l[axis], {l[u], l[v]}, {h[u], h[v]}});
      sides.push_back({axis, 1, h[axis], {l[u], l[v]}, {h[u], h[v]}});
    }
  }
  PhotoWalls Walls(float clearance = 0.5f) const {
    PhotoWalls w;
    w.ray = [this](PhotoVec from, PhotoVec to, PhotoHit& hit) { return Ray(from, to, hit); };
    w.clearance = clearance;
    w.two_sided = two_sided;
    return w;
  }
};

// Flies `steps` steps; the greatest one it really made comes back in `most`.
PhotoVec Fly(PhotoVec at, PhotoVec step, int steps, const PhotoWalls& walls, float* most = nullptr) {
  for (int i = 0; i < steps; ++i) {
    const PhotoVec next = PhotoWay(at, {at.x + step.x, at.y + step.y, at.z + step.z}, walls);
    if (most) *most = std::max(*most, Far(at, next));
    at = next;
  }
  return at;
}

constexpr float kWide = 1000;
// The ground at 0, seen from above.
Level Ground() {
  Level l;
  l.sides.push_back({2, 1, 0, {-kWide, -kWide}, {kWide, kWide}});
  return l;
}

}  // namespace

int main() {
  // Without a level it goes where it wants.
  CHECK(Far(PhotoWay({0, 0, 0}, {3, 2, 1}, {}), {3, 2, 1}) == 0);
  // Free in the open too, to the last bit.
  {
    const Level l = Ground();
    CHECK(Far(PhotoWay({0, 0, 5}, {0.1f, 0.1f, 5}, l.Walls()), {0.1f, 0.1f, 5}) == 0);
  }
  // Into a wall: it stops the clearance in front, however fast it comes, and goes back at once.
  for (const float step : {0.01f, 0.15f, 0.45f, 2.7f}) {
    Level l;
    l.Block({10, -20, -20}, {12, 20, 20});
    const PhotoVec at = Fly({0, 0, 0}, {step, 0, 0}, int(30 / step), l.Walls());
    CHECK(std::fabs(at.x - 9.5f) < 1e-3f && std::fabs(at.y) < 1e-3f && std::fabs(at.z) < 1e-3f);
    CHECK(Far(PhotoWay(at, {at.x - 0.1f, 0, 0}, l.Walls()), {at.x - 0.1f, 0, 0}) < 1e-4f);
  }
  // Aslant into the ground: it goes on along it, never lower, no step longer than twice the wanted one.
  {
    const Level l = Ground();
    float most = 0;
    PhotoVec at{0, 0, 3};
    for (int i = 0; i < 200; ++i) {
      const PhotoVec next = PhotoWay(at, {at.x + 0.1f, at.y, at.z - 0.1f}, l.Walls());
      most = std::max(most, Far(at, next));
      at = next;
      CHECK(at.z > 0.499f);
    }
    CHECK(at.x > 19 && std::fabs(at.z - 0.5f) < 0.01f && most < 0.3f);
  }
  // Almost along a wall: a ray on the way alone would let it come as close as it likes.
  {
    Level l;
    l.Block({-100, 5, -20}, {100, 6, 20});
    PhotoVec at{0, 4, 0};
    for (int i = 0; i < 400; ++i) {
      at = PhotoWay(at, {at.x + 0.15f, at.y + 0.01f, at.z}, l.Walls());
      CHECK(at.y < 4.51f);
    }
    CHECK(at.x > 55);
  }
  // Into a corner of two walls and the ground: it stays out of all three and comes out again.
  {
    Level l = Ground();
    l.Block({10, -50, -1}, {11, 50, 50});
    l.Block({-50, 10, -1}, {50, 11, 50});
    PhotoVec at = Fly({0, 3, 4}, {0.1f, 0.07f, -0.08f}, 600, l.Walls());
    CHECK(std::fabs(at.x - 9.5f) < 0.02f && std::fabs(at.y - 9.5f) < 0.02f && std::fabs(at.z - 0.5f) < 0.02f);
    at = Fly(at, {-0.1f, -0.1f, 0.1f}, 50, l.Walls());
    CHECK(at.x < 5 && at.y < 5 && at.z > 4);
  }
  // Past the edge of a block, which the way itself misses by 0.1: kept away from it all the same.
  {
    Level l;
    l.Block({5, 0, -10}, {15, 10, 10});
    PhotoVec at{0, -0.1f, 0};
    for (int i = 0; i < 200; ++i) {
      at = PhotoWay(at, {at.x + 0.1f, at.y, at.z}, l.Walls());
      if (at.x > 6 && at.x < 14) CHECK(at.y < -0.45f);
    }
    CHECK(at.x > 18);
  }
  // A gap narrower than the camera likes: through its middle, without swinging.
  {
    Level l;
    l.Block({-50, 0.35f, -10}, {50, 5, 10});
    l.Block({-50, -5, -10}, {50, -0.35f, 10});
    PhotoVec at = Fly({0, 0.2f, 0}, {0.1f, 0, 0}, 50, l.Walls());
    CHECK(at.x > 4 && std::fabs(at.y) < 0.02f);
    float most = 0;
    for (int i = 0; i < 20; ++i) {
      const float before = at.y;
      at = PhotoWay(at, {at.x + 0.1f, at.y, at.z}, l.Walls());
      most = std::max(most, std::fabs(at.y - before));
    }
    CHECK(most < 0.02f);
  }
  // Inside of a block, whose sides are seen from outside only: out on every side, and the wall counts again after it.
  for (const PhotoVec step : {PhotoVec{0.1f, 0, 0}, PhotoVec{-0.1f, 0, 0}, PhotoVec{0, 0.1f, 0}, PhotoVec{0, -0.1f, 0},
                              PhotoVec{0, 0, 0.1f}, PhotoVec{0, 0, -0.1f}}) {
    Level l;
    l.Block({-1, -1, -1}, {1, 1, 1});
    const PhotoVec out = Fly({0.2f, -0.3f, 0.1f}, step, 30, l.Walls());
    CHECK(std::fabs(out.x) > 2 || std::fabs(out.y) > 2 || std::fabs(out.z) > 2);
    const PhotoVec back = Fly(out, {-step.x, -step.y, -step.z}, 60, l.Walls());
    CHECK(std::max({std::fabs(back.x), std::fabs(back.y), std::fabs(back.z)}) > 1.4f);
  }
  // Closer than the clearance at the start: no jump, it drifts away while it flies.
  {
    const Level l = Ground();
    float most = 0;
    const PhotoVec at = Fly({0, 0, 0.1f}, {0.05f, 0, 0}, 40, l.Walls(), &most);
    CHECK(most < 0.15f && at.z > 0.49f);
  }
  // Rubbish from the game's ray: it goes on.
  {
    PhotoWalls w;
    w.ray = [](PhotoVec, PhotoVec, PhotoHit& hit) {
      hit.normal = {0, 0, 0};
      return true;
    };
    CHECK(Far(PhotoWay({0, 0, 0}, {1, 0, 0}, w), {1, 0, 0}) == 0);
  }
  // What it costs: standing in a corner and pushing against it, the most rays a step takes.
  {
    Level l = Ground();
    l.Block({10, -50, -1}, {11, 50, 50});
    const PhotoVec at = Fly({9, 0, 1}, {0.1f, 0.01f, -0.1f}, 100, l.Walls());
    l.rays = 0;
    Fly(at, {0.1f, 0.01f, -0.1f}, 1, l.Walls());
    CHECK(l.rays <= 60);
  }

  // The whole camera. Walls hit from both sides, and the game's camera stands behind one: it comes to the player, and
  // from then on the same wall holds.
  {
    Level l = Ground();
    l.Block({-50, 10, 0}, {50, 11, 20});
    l.two_sided = true;
    PhotoPose game;
    game.eye = {0, 0, 4};
    game.forward = {0, 1, 0}, game.right = {1, 0, 0}, game.up = {0, 0, 1};
    PhotoCamera c;
    c.Start(game, {0, 20, 0}, {});
    PhotoInput in;
    in.ahead = -1;  // away from the player, straight: nothing there
    for (int i = 0; i < 50; ++i) c.Step(in, 0.02f, l.Walls());
    CHECK(c.Pose().eye.y < -5);
    in.ahead = 1;
    for (int i = 0; i < 150; ++i) c.Step(in, 0.02f, l.Walls());
    CHECK(c.Pose().eye.y > 11);
    in.ahead = -1;
    for (int i = 0; i < 300; ++i) c.Step(in, 0.02f, l.Walls());
    CHECK(std::fabs(c.Pose().eye.y - 11.5f) < 0.02f);
    in = {};
    in.rise = -1;
    for (int i = 0; i < 100; ++i) c.Step(in, 0.02f, l.Walls());
    CHECK(std::fabs(c.Pose().eye.z - 0.5f) < 0.02f);
  }
  // At the edge of the ball a wall still holds: the ball doesn't pull the camera through it.
  {
    Level l;
    l.Block({-50, 40, -50}, {60, 41, 50});
    PhotoPose game;
    game.eye = {0, 0, 0};
    game.forward = {1, 0, 0}, game.right = {0, -1, 0}, game.up = {0, 0, 1};
    PhotoCamera c;
    PhotoLimits limits;
    limits.radius = 50;
    c.Start(game, {0, 0, 0}, limits);
    PhotoInput in;
    in.side = -1;
    in.fast = true;
    for (int i = 0; i < 200; ++i) c.Step(in, 0.02f, l.Walls());
    in.ahead = 1;
    for (int i = 0; i < 600; ++i) {
      c.Step(in, 0.02f, l.Walls());
      CHECK(c.Pose().eye.y < 39.52f && Far(c.Pose().eye, {0, 0, 0}) < 50.6f);
    }
  }
  return Finish("photo_walls");
}
