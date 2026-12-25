// photo_view: a view matrix to the photo camera and back.

#include <cmath>

#include "portal/photo_view.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  // A camera at (1500, -700, 300) that looks along +y, a little down; and the same one mirrored.
  for (const float side : {1.0f, -1.0f}) {
    PhotoPose in;
    in.eye = {1500.0f / 70, -700.0f / 70, 300.0f / 70};
    in.forward = {0, 0.8f, -0.6f};
    in.up = {0, 0.6f, 0.8f};
    in.right = {side, 0, 0};
    float m[16];
    ViewOfPose(in, 70, m);
    // What lies 10 ahead of the camera is at 0, 0, -10 in its view.
    const float p[3] = {1500, -700 + 8, 300 - 6};
    float v[3];
    for (int c = 0; c < 3; ++c) v[c] = p[0] * m[c] + p[1] * m[c + 4] + p[2] * m[c + 8] + m[c + 12];
    CHECK(std::fabs(v[0]) < 0.01f && std::fabs(v[1]) < 0.01f && std::fabs(v[2] + 10) < 0.01f);
    PhotoPose out;
    CHECK(PoseOfView(m, 70, out));
    CHECK(std::fabs(out.eye.x - in.eye.x) < 1e-3f && std::fabs(out.eye.y - in.eye.y) < 1e-3f &&
          std::fabs(out.eye.z - in.eye.z) < 1e-3f);
    CHECK(out.right.x == side && std::fabs(out.forward.z + 0.6f) < 1e-6f && std::fabs(out.up.z - 0.8f) < 1e-6f);
    m[5] = 3;
    CHECK(!PoseOfView(m, 70, out));
    m[5] = NAN;
    CHECK(!PoseOfView(m, 70, out));
  }
  const float zero[16] = {};
  PhotoPose out;
  CHECK(!PoseOfView(zero, 70, out));
  CHECK(std::fabs(VerticalFov(1.5707963f, 1) - 90) < 0.001f);
  CHECK(std::fabs(HorizontalFov(VerticalFov(1.1f, 16.0f / 9), 16.0f / 9) - 1.1f) < 1e-5f);
  return Finish("photo_view");
}
