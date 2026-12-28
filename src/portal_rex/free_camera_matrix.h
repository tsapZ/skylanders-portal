// For the games' free camera hooks (free_camera.h): their view and projection matrices to and from the shared camera's
// world. All five games after Spyro's Adventure use row vectors: a view's axes are the columns of its 3x3, its last row
// the place.
#pragma once

#include <cmath>
#include <cstdint>

#include <rex/memory/utils.h>

#include "portal_rex/free_camera.h"

namespace skylanders::free_camera {

// A game's world against the shared one.
struct Space {
  bool second_axis_up = false;   // Giants and Trap Team: the engine's axes are the levels' second, third and first
  bool looks_backwards = true;   // the view's third axis points out of the picture (right-handed)
  float unit = 1;                // the game's length of one shared unit

  Vec3 AxisToWorld(Vec3 v) const { return second_axis_up ? Vec3{v.z, v.x, v.y} : v; }
  Vec3 AxisToGame(Vec3 v) const { return second_axis_up ? Vec3{v.y, v.z, v.x} : v; }
  Vec3 ToWorld(Vec3 v) const {
    const Vec3 a = AxisToWorld(v);
    return {a.x / unit, a.y / unit, a.z / unit};
  }
  Vec3 ToGame(Vec3 v) const { return AxisToGame({v.x * unit, v.y * unit, v.z * unit}); }
};

struct Matrix {
  float m[16];
};

inline float LoadFloat(const uint8_t* base, uint32_t address) { return rex::memory::load_and_swap<float>(base + address); }
inline void StoreFloat(uint8_t* base, uint32_t address, float v) { rex::memory::store_and_swap<float>(base + address, v); }
inline Vec3 LoadVec3(const uint8_t* base, uint32_t address) {
  return {LoadFloat(base, address), LoadFloat(base, address + 4), LoadFloat(base, address + 8)};
}
inline Matrix LoadMatrix(const uint8_t* base, uint32_t address) {
  Matrix out;
  for (uint32_t i = 0; i < 16; ++i) out.m[i] = LoadFloat(base, address + 4 * i);
  return out;
}
inline void StoreMatrix(uint8_t* base, uint32_t address, const Matrix& in) {
  for (uint32_t i = 0; i < 16; ++i) StoreFloat(base, address + 4 * i, in.m[i]);
}

inline Matrix Multiply(const Matrix& a, const Matrix& b) {
  Matrix out;
  for (int r = 0; r < 4; ++r) {
    for (int c = 0; c < 4; ++c) {
      out.m[4 * r + c] = 0;
      for (int k = 0; k < 4; ++k) out.m[4 * r + c] += a.m[4 * r + k] * b.m[4 * k + c];
    }
  }
  return out;
}

// The camera of a view matrix; `across` stays 0.
inline View CameraOf(const Matrix& view, const Space& space) {
  const float* m = view.m;
  const Vec3 right{m[0], m[4], m[8]}, up{m[1], m[5], m[9]}, third{m[2], m[6], m[10]};
  const Vec3 eye{-(right.x * m[12] + up.x * m[13] + third.x * m[14]), -(right.y * m[12] + up.y * m[13] + third.y * m[14]),
                 -(right.z * m[12] + up.z * m[13] + third.z * m[14])};
  const float s = space.looks_backwards ? -1.0f : 1.0f;
  View out;
  out.eye = space.ToWorld(eye);
  out.right = space.AxisToWorld(right);
  out.up = space.AxisToWorld(up);
  out.forward = space.AxisToWorld({third.x * s, third.y * s, third.z * s});
  return out;
}

inline Matrix ViewOf(const View& camera, const Space& space) {
  const float s = space.looks_backwards ? -1.0f : 1.0f;
  const Vec3 eye = space.ToGame(camera.eye), r = space.AxisToGame(camera.right), u = space.AxisToGame(camera.up);
  const Vec3 f = space.AxisToGame(camera.forward), t{f.x * s, f.y * s, f.z * s};
  auto dot = [&](Vec3 a) { return a.x * eye.x + a.y * eye.y + a.z * eye.z; };
  return {{r.x, u.x, t.x, 0, r.y, u.y, t.y, 0, r.z, u.z, t.z, 0, -dot(r), -dot(u), -dot(t), 1}};
}

// The inverse of any 4x4 matrix (by its cofactors, as the games make theirs of view times projection), in doubles: a
// projection's far plane and near plane are far apart. All zeros when there is none.
inline Matrix Inverse(const Matrix& matrix) {
  const float* m = matrix.m;
  auto minor = [m](int row, int column) {
    int r[3], c[3];
    for (int i = 0, a = 0, b = 0; i < 4; ++i) {
      if (i != row) r[a++] = i;
      if (i != column) c[b++] = i;
    }
    auto at = [&](int i, int k) { return double(m[4 * r[i] + c[k]]); };
    return at(0, 0) * (at(1, 1) * at(2, 2) - at(1, 2) * at(2, 1)) - at(0, 1) * (at(1, 0) * at(2, 2) - at(1, 2) * at(2, 0)) +
           at(0, 2) * (at(1, 0) * at(2, 1) - at(1, 1) * at(2, 0));
  };
  auto cofactor = [&](int row, int column) { return (row + column) % 2 ? -minor(row, column) : minor(row, column); };
  double determinant = 0;
  for (int k = 0; k < 4; ++k) determinant += m[k] * cofactor(0, k);
  Matrix out{};
  if (determinant == 0) return out;
  for (int row = 0; row < 4; ++row)
    for (int k = 0; k < 4; ++k) out.m[4 * row + k] = float(cofactor(k, row) / determinant);
  return out;
}

constexpr float kDegrees = 3.14159265358979f / 180.0f;

// How much smaller the picture of the same thing gets from one angle across to another.
inline float ZoomBetween(float from_across, float to_across) {
  return std::tan(from_across * kDegrees / 2) / std::tan(to_across * kDegrees / 2);
}

// A projection for another angle across, its shape (a window wider than 16:9) and its depth kept.
inline Matrix Widened(Matrix projection, float zoom) {
  projection.m[0] *= zoom;
  projection.m[5] *= zoom;
  return projection;
}

}  // namespace skylanders::free_camera
