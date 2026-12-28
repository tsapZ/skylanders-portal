// The free camera, shared by the games (Core of Light #328): cameras of the player's own besides the game's, picked with
// free_camera_mode (F4 > Camera): 1 third person (behind the Skylander), 2 turned (the right stick or the mouse, its
// direction kept in the world), 3 third person strafing (the right stick turns the Skylander, the left one moves it
// without turning it; only in a game whose hook can hold the Skylander's facing). It began as Spyro's Adventure's
// (SSARecomp, src/hooks/free_camera_hook.cpp), whose numbers are kept: everything here is in that game's world, z up,
// about 1 unit a step. A game's hook tells its camera and its player in that world, gives a ray against its level, and
// puts the camera it gets back into its own matrices.
#pragma once

#include <cstdint>
#include <functional>

namespace rex::system {
class IInputSystem;
}

namespace skylanders::free_camera {

struct Vec3 {
  float x = 0, y = 0, z = 0;
};

// A camera: its place and its axes (unit vectors), and the picture's angle across, in degrees.
struct View {
  Vec3 eye, right, up, forward;
  float across = 0;
};

struct RayHit {
  bool hit = false;
  Vec3 point, normal;
};

struct Frame {
  View game;               // the game's own camera this frame
  bool have_player = false;
  Vec3 player;             // player 1's feet
  bool have_facing = false;
  float facing = 0;        // the way the Skylander faces, atan2(y, x)
  bool held = false;       // the game shows something itself (a talk, a scene): its camera stays
  // The level between two points; empty: no walls, the camera goes through them.
  std::function<RayHit(const Vec3& from, const Vec3& to)> ray;
};

// Before the game runs. `can_strafe`: the hook asks StrafeFacing and holds the Skylander to it.
void Install(rex::system::IInputSystem* input_system, bool can_strafe = false);

// Whether one of the cameras is chosen: a hook with nothing else to do leaves early.
bool Wanted();

// Once a frame, on the thread that sets up the game's camera, with the game's own camera. True: draw with `out`
// instead. False: leave the game's.
bool Update(const Frame& frame, View& out);

// The game shows something on a stage of its own (a figure's arrival, a portal screen): its camera stays until told false.
// Any thread.
void HoldForScene(bool showing);

// The turn of the view that Update last gave, around z against the game's own camera, in radians: 0 without one.
float Turn();

// A pad the game just read (its X_INPUT_GAMEPAD in guest memory, big-endian): the left stick turned with the camera, so
// up still goes into the picture; the right stick and the button held for it hidden from the game while they turn the
// camera. Player 1's only.
void FilterPad(uint8_t* gamepad);

// Strafing: true while the Skylander is held to `facing` (atan2(y, x)); `move` is the way the left stick asks it to go,
// `moving` whether it does.
bool StrafeFacing(float& facing, float& move, bool& moving);

}  // namespace skylanders::free_camera
