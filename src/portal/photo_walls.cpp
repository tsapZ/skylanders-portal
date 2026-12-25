#include "portal/photo_walls.h"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace skylanders::portal {
namespace {

constexpr float kAtOnce = 1e-3f;  // a hit this close to the ray's start is what a ray from inside of something says
constexpr int kSlides = 4;        // surfaces one step may slide along
constexpr int kPushes = 3;        // times one step may be pushed away from surfaces: a corner has three

PhotoVec operator+(PhotoVec a, PhotoVec b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
PhotoVec operator-(PhotoVec a, PhotoVec b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
PhotoVec operator*(PhotoVec a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(PhotoVec a, PhotoVec b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
float Length(PhotoVec a) { return std::sqrt(Dot(a, a)); }
bool Finite(PhotoVec a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }

// The surface the way from `from` runs into, looked for `further` past its end. Only one that faces the way: whatever is
// met from behind lets the camera out.
bool Ahead(PhotoVec from, PhotoVec to, float further, const PhotoWalls& walls, PhotoHit& hit) {
  const PhotoVec way = to - from;
  const float length = Length(way);
  if (!(length > 1e-6f)) return false;
  if (!walls.ray(from, to + way * (further / length), hit)) return false;
  if (!Finite(hit.point) || !Finite(hit.normal) || std::fabs(Length(hit.normal) - 1) > 0.1f) return false;
  return Dot(hit.normal, way) < 0 && Length(hit.point - from) > kAtOnce;
}

// The six sides and the eight corners of a cube: where the camera feels for surfaces its way doesn't cross (one it flies
// along, the edge of a wall it passes).
constexpr float kC = 0.57735027f;
constexpr PhotoVec kFeelers[] = {{1, 0, 0},     {-1, 0, 0},     {0, 1, 0},      {0, -1, 0},     {0, 0, 1},
                                 {0, 0, -1},    {kC, kC, kC},   {kC, kC, -kC},  {kC, -kC, kC},  {kC, -kC, -kC},
                                 {-kC, kC, kC}, {-kC, kC, -kC}, {-kC, -kC, kC}, {-kC, -kC, -kC}};

// How far `at` has to move to keep the clearance: away from the nearest thing the feelers touch, not along its normal, so
// the camera goes round the edge of a wall instead of being pushed back from it. Several as near as that count together.
PhotoVec Away(PhotoVec at, const PhotoWalls& walls) {
  PhotoVec from[std::size(kFeelers)];
  float missing[std::size(kFeelers)], most = 1e-4f;
  int touched = 0;
  for (const PhotoVec& feeler : kFeelers) {
    PhotoHit hit;
    if (!Ahead(at, at + feeler * walls.clearance, 0, walls, hit)) continue;
    missing[touched] = walls.clearance - Length(hit.point - at);
    from[touched] = feeler;
    most = std::max(most, missing[touched++]);
  }
  PhotoVec sum{};
  for (int i = 0; i < touched; ++i)
    if (missing[i] > 0.95f * most) sum = sum - from[i];
  const float l = Length(sum);
  return l > 0.1f ? sum * (most / l) : PhotoVec{};  // none, or as near on opposite sides
}

// Along the way: in front of a surface it goes on beside it. Every piece of it is one a ray found free.
PhotoVec Slide(PhotoVec at, PhotoVec goal, const PhotoWalls& walls) {
  for (int i = 0; i < kSlides; ++i) {
    PhotoHit hit;
    if (!Ahead(at, goal, walls.clearance, walls, hit)) return goal;
    const float now = Dot(at - hit.point, hit.normal), then = Dot(goal - hit.point, hit.normal);
    const float keep = std::min(now, walls.clearance);  // already closer than it should be: not closer still
    if (then >= keep) return goal;
    if (now > keep) at = at + (goal - at) * ((now - keep) / (now - then));
    goal = goal + hit.normal * (keep - then);
  }
  return at;
}

}  // namespace

PhotoVec PhotoWay(PhotoVec from, PhotoVec to, const PhotoWalls& walls) {
  if (!walls.ray || !(walls.clearance > 0) || !Finite(from) || !Finite(to)) return to;
  PhotoVec at = Slide(from, to, walls);
  // Too close to a surface all the same: away from it, not much faster than the camera moves, so nothing jumps.
  float left = 2 * Length(to - from) + 0.02f * walls.clearance;
  for (int i = 0; i < kPushes && left > 1e-5f; ++i) {
    const PhotoVec away = Away(at, walls);
    float push = Length(away);
    if (push <= 0) break;
    const PhotoVec way = away * (1 / push);
    // Another surface on the other side: the middle between the two, or the camera would swing to and fro.
    if (PhotoHit other; Ahead(at, at + away, walls.clearance, walls, other)) {
      push = std::min(push, (Length(other.point - at) - (walls.clearance - push)) / 2);
    }
    if (push <= 0) break;
    push = std::min(push, left);
    at = at + way * push;
    left -= push;
  }
  return Finite(at) ? at : from;
}

bool PhotoSees(PhotoVec from, PhotoVec to, const PhotoWalls& walls) {
  PhotoHit hit;
  return !walls.ray || (!Ahead(from, to, 0, walls, hit) && !Ahead(to, from, 0, walls, hit));
}

}  // namespace skylanders::portal
