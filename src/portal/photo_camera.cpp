#include "portal/photo_camera.h"

#include <algorithm>
#include <cmath>

namespace skylanders::portal {
namespace {

constexpr float kPi = 3.14159265f;
constexpr float kMoveSpeed = 9.0f;      // units a second; Spyro's Adventure's Skylanders walk 7 to 8
constexpr float kFast = 3.0f;           // times that with Shift
constexpr float kEase = 10.0f;          // how quickly the camera takes up a new speed (share a second)
constexpr float kTurnSpeed = 1.9f;      // radians a second at the start's zoom
constexpr float kTiltSpeed = 0.8f;      // radians a second
constexpr float kMaxTilt = kPi / 2;
constexpr float kMaxElevation = 85.0f * kPi / 180.0f;
constexpr float kZoomSpeed = 0.9f;      // e-folds a second
constexpr float kWheelStep = 0.08f;     // e-folds a notch

PhotoVec operator+(PhotoVec a, PhotoVec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
PhotoVec operator-(PhotoVec a, PhotoVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
PhotoVec operator*(PhotoVec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(PhotoVec a, PhotoVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
PhotoVec Cross(PhotoVec a, PhotoVec b) {
  return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x};
}
float Length(PhotoVec a) { return std::sqrt(Dot(a, a)); }
bool Finite(PhotoVec a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

// The level camera looking along (heading, elevation): forward, and right and up as forward x z and right x forward.
void Level(float heading, float elevation, PhotoVec& forward, PhotoVec& right, PhotoVec& up) {
  const float c = std::cos(elevation);
  forward = {std::cos(heading) * c, std::sin(heading) * c, std::sin(elevation)};
  right = {std::sin(heading), -std::cos(heading), 0};
  up = Cross(right, forward);
}

float HalfTan(float fov) { return std::tan(fov * kPi / 360.0f); }

}  // namespace

void PhotoCamera::Start(const PhotoPose& game, PhotoVec middle, const PhotoLimits& limits) {
  start_ = game;
  middle_ = middle;
  limits_ = limits;
  // The game's camera may stand further out than the ball: then the ball reaches it, so the start is never moved.
  radius_ = std::max(limits.radius, Length(game.eye - middle));
  limits_.min_fov = std::min(limits.min_fov, game.fov);
  limits_.max_fov = std::max(limits.max_fov, game.fov);
  Reset();
}

void PhotoCamera::Reset() {
  eye_ = start_.eye;
  speed_ = {};
  fov_ = start_.fov;
  moved_ = false;
  sees_known_ = behind_ = false;
  const PhotoVec f = start_.forward;
  elevation_ = std::asin(std::clamp(f.z, -1.0f, 1.0f));
  // Straight up or down has no heading: the one its up axis points to.
  heading_ = std::fabs(f.x) + std::fabs(f.y) > 1e-4f ? std::atan2(f.y, f.x) : std::atan2(start_.up.y, start_.up.x);
  PhotoVec forward, right, up;
  Level(heading_, elevation_, forward, right, up);
  side_sign_ = Dot(start_.right, Cross(start_.forward, start_.up)) < 0 ? -1.0f : 1.0f;
  up_sign_ = 1;
  const PhotoVec r = start_.right * side_sign_;
  roll_ = std::atan2(Dot(r, up), Dot(r, right));
  if (std::fabs(roll_) > kMaxTilt) {  // an up axis that points down: that is how the game keeps it, not a tilt
    up_sign_ = -1;
    side_sign_ = -side_sign_;
    roll_ = std::remainder(roll_ - kPi, 2 * kPi);
  }
}

void PhotoCamera::Step(const PhotoInput& in, float seconds, const PhotoWalls& walls) {
  const float dt = std::clamp(seconds, 0.0f, 0.1f);
  auto unit = [](float v) { return std::isfinite(v) ? std::clamp(v, -1.0f, 1.0f) : 0.0f; };
  auto amount = [](float v) { return std::isfinite(v) ? v : 0.0f; };

  const float zoom = unit(in.zoom) * kZoomSpeed * dt + amount(in.wheel) * kWheelStep;
  if (zoom != 0) {
    fov_ = std::clamp(fov_ * std::exp(-zoom), limits_.min_fov, limits_.max_fov);
    moved_ = true;
  }
  // Close up a turn counts less, or nothing could be aimed at.
  const float reach = std::clamp(HalfTan(fov_) / HalfTan(start_.fov), 0.12f, 1.3f);
  const float turn_x = (unit(in.turn_x) * kTurnSpeed * dt + amount(in.mouse_x)) * reach;
  const float turn_y = (unit(in.turn_y) * kTurnSpeed * dt + amount(in.mouse_y)) * reach;
  if (turn_x != 0 || turn_y != 0) {
    heading_ = std::remainder(heading_ - turn_x * side_sign_, 2 * kPi);
    const float top = std::max(kMaxElevation, std::fabs(elevation_));  // the game's camera may look steeper
    elevation_ = std::clamp(elevation_ + turn_y * up_sign_, -top, top);
    moved_ = true;
  }
  if (const float tilt = unit(in.tilt) * kTiltSpeed * dt; tilt != 0) {
    roll_ = std::clamp(roll_ - tilt * side_sign_, -kMaxTilt, kMaxTilt);
    moved_ = true;
  }

  const PhotoPose pose = Pose();
  PhotoVec want = pose.right * unit(in.side) + pose.forward * unit(in.ahead) + PhotoVec{0, 0, unit(in.rise)};
  if (const float l = Length(want); l > 1) want = want * (1 / l);
  want = want * (kMoveSpeed * (in.fast ? kFast : 1.0f));
  speed_ = speed_ + (want - speed_) * (1 - std::exp(-kEase * dt));
  if (Length(want) == 0 && Length(speed_) < 0.02f) speed_ = {};
  if (dt <= 0 || Length(speed_) == 0) return;
  PhotoVec to = eye_ + speed_ * dt;
  if (!Finite(to)) return;
  // The ball first: pulled back into it after the walls, the camera could end up behind one.
  const PhotoVec out = to - middle_;
  if (const float l = Length(out); l > radius_) to = middle_ + out * (radius_ / l);
  if (walls.ray) {
    // The game's own camera may stand behind a wall. Where a ray can't tell the two sides apart, the way towards the
    // player is free until the camera has seen him once.
    const PhotoVec player = middle_ + PhotoVec{0, 0, 1};
    if (!sees_known_) {
      sees_known_ = true;
      behind_ = walls.two_sided && !PhotoSees(eye_, player, walls);
    }
    if (!behind_ || Length(to - player) >= Length(eye_ - player)) to = PhotoWay(eye_, to, walls);
    if (behind_ && PhotoSees(to, player, walls)) behind_ = false;
  }
  eye_ = to;
  moved_ = true;
}

PhotoPose PhotoCamera::Pose() const {
  if (!moved_) return start_;
  PhotoPose pose;
  PhotoVec right, up;
  Level(heading_, elevation_, pose.forward, right, up);
  const float c = std::cos(roll_), s = std::sin(roll_);
  pose.right = (right * c + up * s) * side_sign_;
  pose.up = (up * c - right * s) * up_sign_;
  pose.eye = eye_;
  pose.fov = fov_;
  return pose;
}

float PhotoCamera::Zoom() const { return HalfTan(start_.fov) / HalfTan(fov_); }

}  // namespace skylanders::portal
