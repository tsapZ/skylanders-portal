// photo_camera: the photo mode's camera, from the game's own camera to a free one and back.

#include <algorithm>
#include <cmath>

#include "portal/photo_camera.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

float Dot(PhotoVec a, PhotoVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float Far(PhotoVec a, PhotoVec b) {
  const PhotoVec d{a.x - b.x, a.y - b.y, a.z - b.z};
  return std::sqrt(Dot(d, d));
}
PhotoVec Mix(PhotoVec a, float s, PhotoVec b, float t) {
  return {a.x * s + b.x * t, a.y * s + b.y * t, a.z * s + b.z * t};
}
bool Same(const PhotoPose& a, const PhotoPose& b, float by) {
  return Far(a.eye, b.eye) <= by && Far(a.right, b.right) <= by && Far(a.up, b.up) <= by &&
         Far(a.forward, b.forward) <= by && std::fabs(a.fov - b.fov) <= by * 10;
}
bool Square(const PhotoPose& p) {
  return std::fabs(Dot(p.right, p.right) - 1) < 1e-4f && std::fabs(Dot(p.up, p.up) - 1) < 1e-4f &&
         std::fabs(Dot(p.forward, p.forward) - 1) < 1e-4f && std::fabs(Dot(p.right, p.up)) < 1e-4f &&
         std::fabs(Dot(p.right, p.forward)) < 1e-4f && std::fabs(Dot(p.up, p.forward)) < 1e-4f;
}
void Run(PhotoCamera& camera, const PhotoInput& in, float seconds, const PhotoWalls& walls = {}) {
  for (int i = 0; i < int(seconds * 50 + 0.5f); ++i) camera.Step(in, 0.02f, walls);
}

// A camera 20 behind and 10 above the player at (100, 50, 5), looking at him along +y.
PhotoPose GameCamera(float mirror = 1) {
  PhotoPose p;
  const float l = std::sqrt(20.0f * 20 + 10 * 10);
  p.eye = {100, 30, 15};
  p.forward = {0, 20 / l, -10 / l};
  p.right = {mirror, 0, 0};
  p.up = {0, 10 / l, 20 / l};
  p.fov = 40;
  return p;
}
constexpr PhotoVec kPlayer{100, 50, 5};

}  // namespace

int main() {
  // Untouched, it is the game's camera to the last bit, however long it stands.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {});
    Run(c, {}, 1);
    CHECK(Same(c.Pose(), GameCamera(), 0));
    CHECK(c.Zoom() > 0.999f && c.Zoom() < 1.001f);
  }
  // The first tiny move goes on from there, also with a mirrored and with a tilted game camera: no jump.
  for (const float mirror : {1.0f, -1.0f}) {
    PhotoPose game = GameCamera(mirror);
    const PhotoVec r = game.right, u = game.up;
    game.right = Mix(r, std::cos(0.2f), u, std::sin(0.2f));
    game.up = Mix(u, std::cos(0.2f), r, -std::sin(0.2f));
    PhotoCamera c;
    c.Start(game, kPlayer, {});
    PhotoInput in;
    in.wheel = 1e-5f;
    c.Step(in, 0.02f);
    CHECK(Same(c.Pose(), game, 1e-3f));
    CHECK(Square(c.Pose()));
  }
  // Right turns towards the picture's right side and up looks up, mirrored or not.
  for (const float mirror : {1.0f, -1.0f}) {
    PhotoCamera c;
    c.Start(GameCamera(mirror), kPlayer, {});
    PhotoInput in;
    in.turn_x = 1;
    Run(c, in, 0.2f);
    CHECK(Dot(c.Pose().forward, GameCamera(mirror).right) > 0.1f);
    in = {};
    in.mouse_y = 0.1f;
    const float before = c.Pose().forward.z;
    c.Step(in, 0.02f);
    CHECK(c.Pose().forward.z > before + 0.05f);
    // A tilt to the right: the picture's right side goes down.
    in = {};
    in.tilt = 1;
    Run(c, in, 0.3f);
    CHECK(c.Pose().right.z < -0.1f);
    CHECK(Square(c.Pose()));
  }
  // The sticks move along the view and to its side; up is the world's up.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {});
    PhotoInput in;
    in.ahead = 1;
    Run(c, in, 1);
    CHECK(Far(c.Pose().eye, GameCamera().eye) > 6 && Far(c.Pose().eye, GameCamera().eye) < 10);
    CHECK(c.Pose().eye.y > 30 && c.Pose().eye.z < 15);
    // Let go: it comes to rest and stays there.
    Run(c, {}, 2);
    const PhotoVec rest = c.Pose().eye;
    Run(c, {}, 1);
    CHECK(Far(rest, c.Pose().eye) == 0);
    in = {};
    in.rise = 1;
    Run(c, in, 1);
    CHECK(c.Pose().eye.z > rest.z + 6 && std::fabs(c.Pose().eye.x - rest.x) < 0.01f);
  }
  // It never leaves the ball, not with Shift either, and comes back in.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {60, 10, 90});
    PhotoInput in;
    in.side = 1;
    in.fast = true;
    Run(c, in, 30);
    CHECK(Far(c.Pose().eye, kPlayer) < 60.01f && Far(c.Pose().eye, kPlayer) > 59);
    in.side = -1;
    Run(c, in, 2);
    CHECK(Far(c.Pose().eye, kPlayer) < 40);
  }
  // A game camera outside the ball isn't pulled in.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {5, 10, 90});
    PhotoInput in;
    in.turn_x = 1;
    Run(c, in, 0.5f);
    CHECK(Far(c.Pose().eye, GameCamera().eye) < 1e-3f);
  }
  // Zoom has two ends, and close up the same stick turns less.
  {
    PhotoCamera close, plain;
    close.Start(GameCamera(), kPlayer, {});
    plain.Start(GameCamera(), kPlayer, {});
    PhotoInput in;
    in.zoom = 1;
    Run(close, in, 20);
    CHECK(std::fabs(close.Pose().fov - 10) < 0.01f && close.Zoom() > 4);
    in = {};
    in.turn_x = 1;
    Run(close, in, 0.2f);
    Run(plain, in, 0.2f);
    CHECK(close.Pose().forward.x < plain.Pose().forward.x / 3);
    in = {};
    in.zoom = -1;
    Run(close, in, 20);
    CHECK(std::fabs(close.Pose().fov - 90) < 0.01f);
  }
  // Looking up and down ends before it flips over.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {});
    PhotoInput in;
    in.turn_y = 1;
    Run(c, in, 10);
    CHECK(c.Pose().forward.z > 0.99f && c.Pose().up.z > 0);
    in.turn_y = -1;
    Run(c, in, 10);
    CHECK(c.Pose().forward.z < -0.99f && c.Pose().up.z > 0 && Square(c.Pose()));
  }
  // It stops in front of a wall; rubbish from the game's ray makes it neither jump nor vanish.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {});
    PhotoInput in;
    in.side = 1;
    PhotoWalls walls;
    walls.ray = [](PhotoVec from, PhotoVec to, PhotoHit& hit) {
      if (from.x > 105 || to.x <= 105) return false;
      hit.point = Mix(from, (to.x - 105) / (to.x - from.x), to, (105 - from.x) / (to.x - from.x));
      hit.normal = {-1, 0, 0};
      return true;
    };
    Run(c, in, 3, walls);
    CHECK(std::fabs(c.Pose().eye.x - 104.5f) < 1e-2f);
    const PhotoVec before = c.Pose().eye;
    walls.ray = [](PhotoVec, PhotoVec, PhotoHit& hit) {
      hit.point = hit.normal = {NAN, 0, 0};
      return true;
    };
    c.Step(in, 0.02f, walls);
    CHECK(Far(before, c.Pose().eye) < 0.25f);
  }
  // Broken input (a stick that isn't a number) and a long hitch do nothing bad.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {});
    PhotoInput in;
    in.side = NAN;
    in.mouse_x = INFINITY;
    c.Step(in, 5);
    CHECK(Same(c.Pose(), GameCamera(), 0));
    in = {};
    in.ahead = 1;
    c.Step(in, 100);
    CHECK(Far(c.Pose().eye, GameCamera().eye) < 1);
  }
  // Back to the start: the game's camera again, exactly.
  {
    PhotoCamera c;
    c.Start(GameCamera(), kPlayer, {});
    PhotoInput in;
    in.side = in.ahead = in.turn_x = in.turn_y = in.tilt = in.zoom = 1;
    Run(c, in, 1);
    CHECK(!Same(c.Pose(), GameCamera(), 0.1f));
    c.Reset();
    CHECK(Same(c.Pose(), GameCamera(), 0));
  }
  return Finish("photo_camera");
}
