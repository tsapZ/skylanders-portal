#pragma once

// The photo camera's way through the level (photo_camera.h): it stops in front of walls and above the ground, slides
// along them and keeps `clearance` to every surface, so the picture never looks through one. The game gives one thing,
// its own test of a straight line against the level. No game here, so it is unit-tested (tests/photo_walls_test.cpp).

#include <functional>

namespace skylanders::portal {

struct PhotoVec {
  float x = 0, y = 0, z = 0;
};

struct PhotoHit {
  PhotoVec point;   // on the surface
  PhotoVec normal;  // the surface's, of length 1, to the side it is seen from
};

// The nearest surface of the level on the straight way between two places; false when there is none.
using PhotoRay = std::function<bool(PhotoVec from, PhotoVec to, PhotoHit& hit)>;

struct PhotoWalls {
  PhotoRay ray;            // empty: the camera goes everywhere
  float clearance = 0.5f;  // kept to every surface; more than the distance to the corners of the picture's near plane
  // The game's rays also hit a surface from behind, with the normal turned to the ray. Then a camera that stands behind a
  // wall when the mode opens can't tell it from one in front (PhotoCamera lets it through towards the player). Without
  // it, a surface met from behind is no wall, so a camera inside of something always comes out.
  bool two_sided = false;
};

// Where the camera ends up when it wants to go from one place to another. Never further than about three times the way itself.
PhotoVec PhotoWay(PhotoVec from, PhotoVec to, const PhotoWalls& walls);

// Whether no surface is in between, seen from either end.
bool PhotoSees(PhotoVec from, PhotoVec to, const PhotoWalls& walls);

}  // namespace skylanders::portal
