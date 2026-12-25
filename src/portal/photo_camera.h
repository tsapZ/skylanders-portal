#pragma once

// The photo mode's camera (portal_rex/photo_mode.cpp): where it stands and looks, moved by the sticks, the mouse and
// the keyboard while the game stands still. It starts exactly as the game's own camera, keeps within a ball around a
// middle point (player 1), and Reset puts it back to the start. No game, no window here, so it is unit-tested
// (tests/photo_camera_test.cpp).
//
// World axes: z is up, as in all six games. The game's camera may be mirrored (its right axis on the other side of
// forward x up); the camera keeps whatever handedness it was started with.

#include "portal/photo_walls.h"

namespace skylanders::portal {

struct PhotoPose {
  PhotoVec eye;
  PhotoVec right{1, 0, 0}, up{0, 0, 1}, forward{0, 1, 0};  // unit vectors
  float fov = 45;                                          // vertical, in degrees
};

// What the player does now. Sticks and held keys are -1 to 1 and count by time; the mouse and the wheel are what they
// moved since the last step.
struct PhotoInput {
  float side = 0;     // right +
  float ahead = 0;    // along the view +
  float rise = 0;     // up +
  float turn_x = 0;   // look right +
  float turn_y = 0;   // look up +
  float tilt = 0;     // the picture's horizon: clockwise camera +
  float zoom = 0;     // closer +
  float mouse_x = 0;  // radians to look right
  float mouse_y = 0;  // radians to look up
  float wheel = 0;    // notches closer
  bool fast = false;
};

struct PhotoLimits {
  float radius = 60;  // from the middle point, in the game's units
  float min_fov = 10, max_fov = 90;
};

class PhotoCamera {
 public:
  void Start(const PhotoPose& game, PhotoVec middle, const PhotoLimits& limits);
  // `walls`: the game's level; without one the camera goes everywhere in the ball.
  void Step(const PhotoInput& input, float seconds, const PhotoWalls& walls = {});
  void Reset();
  PhotoPose Pose() const;
  // How much closer than at the start (1 = as the game shows it).
  float Zoom() const;

 private:
  PhotoPose start_;
  PhotoVec middle_;
  PhotoLimits limits_;
  float radius_ = 0;  // the ball's, at least as far as the start is out
  float side_sign_ = 1, up_sign_ = 1;
  PhotoVec eye_, speed_;
  float heading_ = 0, elevation_ = 0, roll_ = 0, fov_ = 45;
  bool moved_ = false;  // untouched, the pose is the game's own to the last bit
  bool sees_known_ = false;  // `behind_` was looked up since the start
  bool behind_ = false;      // two-sided walls only: something stood between the start and the player
};

}  // namespace skylanders::portal
