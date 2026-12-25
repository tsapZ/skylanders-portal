#pragma once

// Between the photo camera (photo_camera.h) and the view matrix of the Vicarious Visions engine (Swap Force, SuperChargers,
// Imaginators): 16 floats, a point times the matrix, the camera's right, up and backward axis in the first three columns, its
// place in the last row. `units`: how many of the game's units make one of the photo camera's, whose speeds and range are made
// for Spyro's Adventure (a Skylander is about 2 high there, about 150 in SuperChargers).

#include <cmath>

#include "portal/photo_camera.h"

namespace skylanders::portal {

// The camera a view matrix belongs to. False if it is no view (its axes aren't square and of length 1, or not a number).
inline bool PoseOfView(const float m[16], float units, PhotoPose& pose) {
  for (int i = 0; i < 16; ++i)
    if (!std::isfinite(m[i])) return false;
  auto dot = [&](int a, int b) { return m[a] * m[b] + m[a + 4] * m[b + 4] + m[a + 8] * m[b + 8]; };
  for (int a = 0; a < 3; ++a)
    if (std::fabs(dot(a, a) - 1) > 0.01f || std::fabs(dot(a, (a + 1) % 3)) > 0.01f) return false;
  pose.right = {m[0], m[4], m[8]};
  pose.up = {m[1], m[5], m[9]};
  pose.forward = {-m[2], -m[6], -m[10]};
  auto eye = [&](int i) { return -(m[12] * m[i] + m[13] * m[i + 1] + m[14] * m[i + 2]) / units; };
  pose.eye = {eye(0), eye(4), eye(8)};
  return true;
}

// The view matrix of a camera.
inline void ViewOfPose(const PhotoPose& pose, float units, float m[16]) {
  const PhotoVec axes[3] = {pose.right, pose.up, {-pose.forward.x, -pose.forward.y, -pose.forward.z}};
  for (int a = 0; a < 3; ++a) {
    m[a] = axes[a].x, m[a + 4] = axes[a].y, m[a + 8] = axes[a].z;
    m[a + 12] = -(pose.eye.x * axes[a].x + pose.eye.y * axes[a].y + pose.eye.z * axes[a].z) * units;
  }
  m[3] = m[7] = m[11] = 0;
  m[15] = 1;
}

// The picture's horizontal angle (radians, as the engine keeps it) to the vertical one in degrees, and back.
inline float VerticalFov(float horizontal, float aspect) {
  return 2 * std::atan(std::tan(horizontal / 2) / aspect) * 57.2957795f;
}
inline float HorizontalFov(float vertical, float aspect) {
  return 2 * std::atan(std::tan(vertical / 57.2957795f / 2) * aspect);
}

}  // namespace skylanders::portal
