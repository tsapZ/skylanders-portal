// The free camera, shared by the games: see free_camera.h. The behaviour and its numbers come from Spyro's Adventure's
// (SSARecomp, src/hooks/free_camera_hook.cpp and docs/free-camera.md), where they were chosen in play.

#include "portal_rex/free_camera.h"

#include "dev/input_script.h"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <deque>
#include <mutex>
#include <string>
#include <utility>

#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/input/input_system.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/logging.h>
#include <rex/memory/utils.h>

// The names are Spyro's Adventure's, so a settings file and the docs read the same in every game.
REXCVAR_DEFINE_BOOL(free_camera, false, "Game",
                    "cameras of your own besides the game's: a third-person one and one you turn (free_camera_mode)");
REXCVAR_DEFINE_INT32(free_camera_mode, 1, "Game",
                     "which camera: 0 = the game's, 1 = third person (behind your Skylander), 2 = turned (the right "
                     "stick or the right mouse button), 3 = third person strafing where the game has it");
REXCVAR_DEFINE_DOUBLE(free_camera_speed, 1.0, "Game", "how fast the right stick turns the camera, 1 = normal");
REXCVAR_DEFINE_BOOL(free_camera_invert_x, false, "Game", "swap left and right for the camera");
REXCVAR_DEFINE_BOOL(free_camera_invert_y, false, "Game", "swap up and down for the camera");
REXCVAR_DEFINE_BOOL(free_camera_hold_lb, false, "Game",
                    "the right stick turns the camera only while LB is held (the game keeps it otherwise)");
REXCVAR_DEFINE_BOOL(free_camera_collision, true, "Game", "the camera stays in front of walls");
REXCVAR_DEFINE_DOUBLE(free_camera_min_height, 1.5, "Game", "the camera's least height above your Skylander's feet");
REXCVAR_DEFINE_DOUBLE(free_camera_chase_distance, 10.0, "Game",
                      "the third-person camera's distance from your Skylander");
REXCVAR_DEFINE_DOUBLE(free_camera_chase_elevation, 20.0, "Game",
                      "how far the third-person camera looks down at your Skylander, in degrees");
REXCVAR_DEFINE_DOUBLE(free_camera_chase_look_above, 3.0, "Game",
                      "how far above your Skylander the third-person camera aims (higher puts it lower on the screen)");
REXCVAR_DEFINE_DOUBLE(free_camera_chase_turn_rate, 15.0, "Game",
                      "how quickly the third-person camera swings behind your Skylander (share of the angle per second)");
REXCVAR_DEFINE_DOUBLE(free_camera_chase_max_turn_speed, 360.0, "Game",
                      "the third-person camera's fastest swing, in degrees per second");
REXCVAR_DEFINE_BOOL(free_camera_chase_hold_in_air, true, "Game",
                    "the third-person camera doesn't swing while your Skylander is in the air");
REXCVAR_DEFINE_DOUBLE(free_camera_fov, 100.0, "Game",
                      "field of view of the added cameras, horizontal degrees on a 16:9 screen (0 = the game's own)");
REXCVAR_DEFINE_BOOL(free_camera_jump_smoothing, true, "Game", "the added cameras don't bob up and down with jumps");
REXCVAR_DEFINE_BOOL(free_camera_smooth_follow, true, "Game", "the added cameras trail your Skylander a little");
REXCVAR_DEFINE_BOOL(free_camera_auto_recenter, true, "Game",
                    "the turned camera swings back behind your Skylander after a while without turning it, while moving");
REXCVAR_DEFINE_DOUBLE(free_camera_recenter_delay, 3.0, "Game",
                      "seconds without turning before the turned camera recenters");
REXCVAR_DEFINE_DOUBLE(free_camera_speed_fov, 0.5, "Game",
                      "how much wider the third-person camera's view gets when moving fast (0 = off)");
REXCVAR_DEFINE_DOUBLE(free_camera_slope_tilt, 0.5, "Game",
                      "how much the added cameras follow the slope of the ground (0.5 = half its angle, 0 = off)");
REXCVAR_DEFINE_DOUBLE(free_camera_bounce_zoom, 0.6, "Game",
                      "how much further the added cameras pull back when a bounce pad launches your Skylander");
REXCVAR_DEFINE_BOOL(free_camera_mouse, true, "Game",
                    "hold the right mouse button and move the mouse to turn the camera");
REXCVAR_DEFINE_DOUBLE(free_camera_mouse_sensitivity, 1.0, "Game", "mouse look sensitivity");
REXCVAR_DEFINE_BOOL(free_camera_relative_movement, true, "Game",
                    "the left stick moves your Skylander relative to the camera you see");

namespace skylanders::free_camera {

namespace {

using Clock = std::chrono::steady_clock;

constexpr float kPi = 3.14159265358979f;
constexpr float kDegree = kPi / 180.0f;
constexpr float kYawSpeed = 150.0f * kDegree;  // a second at full stick
constexpr float kPitchSpeed = 90.0f * kDegree;
constexpr float kMinElevation = -20.0f * kDegree, kMaxElevation = 75.0f * kDegree;
constexpr float kDeadzone = 7849.0f / 32767.0f;
constexpr float kMouseRadiansPerPixel = 0.0035f;
constexpr uint16_t kHoldButton = 0x0100;  // LB
// Following the player.
constexpr float kFollowRate = 8.0f, kFollowZRate = 5.0f, kFollowFallRate = 4.0f;
constexpr float kFallBelow = 1.5f, kFollowSnap = 15.0f;
// The point looked at, above the feet (free_camera_chase_look_above goes on top in third person).
constexpr float kPivotHeight = 1.5f;
constexpr float kRecenterRate = 0.8f, kRecenterMaxSpeed = 60.0f * kDegree;
// The wider view when fast: starts just above the fastest walk, full at flying speed.
constexpr float kSpeedFovStart = 8.5f, kSpeedFovFull = 13.0f, kSpeedFovDeadband = 3.0f, kSpeedFovOutSeconds = 0.5f;
constexpr float kSpeedWindow = 0.3f;  // the games move the player at their own 30 a second: measured over a moment
constexpr float kFallStart = 4.0f, kFallFull = 25.0f, kFallTilt = 25.0f * kDegree;
constexpr float kFallTiltInRate = 3.0f, kFallTiltOutRate = 1.5f;
constexpr float kSlopeReach = 2.5f, kSlopeDeadband = 5.0f * kDegree, kSlopeMaxTilt = 18.0f * kDegree, kSlopeRate = 1.2f;
constexpr float kRiseStart = 8.0f, kRiseFull = 45.0f, kRiseFollowRate = 6.0f, kRiseUpRate = 4.0f, kRiseDownRate = 0.8f;
constexpr float kBlendSeconds = 0.5f;
constexpr float kChaseMinSpeed = 1.5f;
constexpr float kChaseRunBackAngle = 140.0f * kDegree, kChaseRunBackSeconds = 0.5f;
constexpr float kChaseSideStart = 100.0f * kDegree, kChaseSideEnd = 30.0f * kDegree, kChaseSideKeep = 150.0f * kDegree;
constexpr float kChaseTurnAccel = 12.0f, kChaseBigTurnBoost = 3.0f;
// A scene: the game's camera cuts (this far or this much round in one frame, against the player) while the player isn't
// steering. Over when the player walks again, or the camera is back as it was before the cut.
constexpr float kCutDistance = 4.0f, kCutTurn = 25.0f * kDegree;
constexpr float kBackDistance = 2.0f, kBackTurn = 10.0f * kDegree, kWalkSpeed = 2.0f, kWalkSeconds = 0.15f;
constexpr float kBackSeconds = 0.25f;  // at a cut two of the game's cameras can take turns for some frames
// The game's own shot: the player this far off the middle of its camera (a share of the distance ahead).
constexpr float kDeferStart = 0.6f, kDeferFull = 1.0f, kDeferSeconds = 0.4f;
// Walls.
constexpr float kWallMargin = 0.8f, kCameraRadius = 0.7f, kGroundClearance = 0.7f, kHeadHeight = 1.8f;
constexpr float kMinDistance = 1.0f, kPullOutSpeed = 8.0f;
constexpr float kSqueezeStart = 0.3f, kSqueezeFull = 0.8f, kSqueezeTilt = 35.0f * kDegree;
constexpr float kSqueezeRiseSpeed = 120.0f * kDegree, kSqueezeFallSpeed = 45.0f * kDegree;

Vec3 operator+(Vec3 a, Vec3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
Vec3 operator-(Vec3 a, Vec3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
Vec3 operator*(Vec3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
float Dot(Vec3 a, Vec3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
Vec3 Cross(Vec3 a, Vec3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
float Length(Vec3 a) { return std::sqrt(Dot(a, a)); }
Vec3 Normalized(Vec3 a) {
  const float l = Length(a);
  return l > 1e-6f ? a * (1.0f / l) : a;
}
bool Finite(Vec3 a) { return std::isfinite(a.x) && std::isfinite(a.y) && std::isfinite(a.z); }
float Wrap(float a) { return std::remainder(a, 2 * kPi); }
float Smooth(float t) { return t * t * (3 - 2 * t); }
// Looking along a heading, down by an elevation.
Vec3 Direction(float heading, float elevation) {
  return {std::cos(heading) * std::cos(elevation), std::sin(heading) * std::cos(elevation), -std::sin(elevation)};
}
float Setting(double value, double lo, double hi) { return float(std::clamp(value, lo, hi)); }

enum class Mode { kGame, kChase, kFree, kStrafe };

rex::input::InputSystem* g_input = nullptr;
bool g_can_strafe = false;

Mode WantedMode() {
  if (!REXCVAR_GET(free_camera)) return Mode::kGame;
  switch (REXCVAR_GET(free_camera_mode)) {
    case 0: return Mode::kGame;
    case 2: return Mode::kFree;
    case 3: return g_can_strafe ? Mode::kStrafe : Mode::kChase;
    default: return Mode::kChase;
  }
}
const char* ModeName(Mode m) {
  switch (m) {
    case Mode::kChase: return "third person";
    case Mode::kFree: return "turned";
    case Mode::kStrafe: return "third person strafing";
    default: return "the game's";
  }
}

// What the pad's thread reads, beside the camera's.
std::atomic<float> g_turn{0};
std::atomic<int64_t> g_turn_at{0};
std::atomic<bool> g_scene{false};      // HoldForScene
std::atomic<bool> g_showing{false};    // an added camera is the one drawn
std::atomic<int> g_mode_now{0};
std::atomic<float> g_strafe_yaw{0}, g_game_heading{0}, g_stick_angle{0};
std::atomic<bool> g_strafing{false}, g_stick_tilted{false};

struct State {
  Mode mode = Mode::kGame;
  float blend = 0;            // 0 the game's camera, 1 ours
  float defer = 0;            // 1 while the game shows something itself
  float heading = 0, elevation = 0, distance = 10;
  bool scene = false;         // since the last cut
  bool have_last = false;
  Vec3 last_offset, last_forward, scene_offset, scene_forward;  // the game's camera from the player, and before the cut
  float walking = 0;          // seconds the player has steered and moved
  float back = 0;             // seconds the camera has been back from the scene
  bool steering = false;      // the left stick is tilted
  bool started = false;       // heading, elevation and distance are ours
  Clock::time_point last{};
  Clock::time_point turned_at{}, moved_at{}, airborne_since{}, back_since{};
  float delta_yaw = 0, delta_pitch = 0;
  std::deque<std::pair<Clock::time_point, Vec3>> samples;
  bool have_move = false;
  float move_heading = 0, speed = 0, rising = 0;
  bool grounded = true;
  Vec3 follow;
  bool have_follow = false;
  float rise = 0, fall_tilt = 0, slope_tilt = 0, squeeze_tilt = 0, pull = 0;
  float speed_fov = 0, speed_fov_held = 0;
  bool running_back = false;
  float side = 0, velocity = 0;
  bool mouse_active = false;
  long mouse_x = 0, mouse_y = 0;
};

std::mutex g_mutex;
State g;
// The last frame told and given back, for the input script's `freecamera` line (tests).
Frame g_told;
View g_given;
int g_frames = 0, g_rays = 0, g_ray_hits = 0;

void LogState() {
  std::lock_guard lock(g_mutex);
  const View& a = g_told.game;
  const View& b = g_given;
  REXLOG_INFO("Free camera: {} frames, mode {}, showing {}, blend {:.2f}, own shot {:.2f}, player {} ({:.2f} {:.2f} {:.2f}), "
              "facing {} {:.0f}, held {}, scene {}, speed {:.1f}, grounded {}, rays {} hits {}, pull {:.2f}",
              g_frames, ModeName(g.mode), g_showing.load(), g.blend, g.defer, g_told.have_player, g_told.player.x,
              g_told.player.y, g_told.player.z, g_told.have_facing, g_told.facing / kDegree, g_told.held, g.scene, g.speed, g.grounded,
              g_rays, g_ray_hits, g.pull);
  REXLOG_INFO("Free camera: the game's at {:.2f} {:.2f} {:.2f} right {:.2f} {:.2f} {:.2f} up {:.2f} {:.2f} {:.2f} forward {:.2f} "
              "{:.2f} {:.2f} across {:.1f}; given {:.2f} {:.2f} {:.2f} forward {:.2f} {:.2f} {:.2f} across {:.1f}",
              a.eye.x, a.eye.y, a.eye.z, a.right.x, a.right.y, a.right.z, a.up.x, a.up.y, a.up.z, a.forward.x, a.forward.y,
              a.forward.z, a.across, b.eye.x, b.eye.y, b.eye.z, b.forward.x, b.forward.y, b.forward.z, b.across);
  g_frames = g_rays = g_ray_hits = 0;
}

int64_t Ticks() { return Clock::now().time_since_epoch().count(); }

void Hide() {  // the game's camera from now on
  g.blend = 0;
  g.started = false;
  g.have_follow = false;
  g.pull = g.squeeze_tilt = g.fall_tilt = g.slope_tilt = 0;
  g.speed_fov = g.speed_fov_held = 0;
  g.velocity = 0;
  g.delta_yaw = g.delta_pitch = 0;
  g_turn = 0;
  g_showing = false;
  g_strafing = false;
}

// While the right mouse button is held in the game's window the mouse turns the camera; the cursor stays where the
// button went down.
void MouseLook() {
#ifdef _WIN32
  bool down = false;
  if (REXCVAR_GET(free_camera_mouse) && (GetAsyncKeyState(VK_RBUTTON) & 0x8000)) {
    const HWND window = GetForegroundWindow();
    DWORD process = 0;
    if (window) GetWindowThreadProcessId(window, &process);
    down = process == GetCurrentProcessId();
  }
  if (!down) {
    g.mouse_active = false;
    return;
  }
  POINT cursor;
  if (!GetCursorPos(&cursor)) return;
  if (!g.mouse_active) {
    g.mouse_active = true;
    g.mouse_x = cursor.x, g.mouse_y = cursor.y;
    return;
  }
  const float dx = float(cursor.x - g.mouse_x), dy = float(cursor.y - g.mouse_y);
  if (dx == 0 && dy == 0) return;
  SetCursorPos(int(g.mouse_x), int(g.mouse_y));
  const float k = kMouseRadiansPerPixel * Setting(REXCVAR_GET(free_camera_mouse_sensitivity), 0.05, 10.0);
  g.delta_yaw += dx * k * (REXCVAR_GET(free_camera_invert_x) ? -1.0f : 1.0f);
  g.delta_pitch -= dy * k * (REXCVAR_GET(free_camera_invert_y) ? -1.0f : 1.0f);
#endif
}

// The right stick and the mouse since the last frame.
void ReadInput(float dt) {
  g.delta_yaw = g.delta_pitch = 0;
  g.steering = false;
  MouseLook();
  if (!g_input) return;
  rex::input::X_INPUT_STATE state{};
  if (g_input->GetState(0, &state) != 0) return;
  const auto& pad = state.gamepad;
  g.steering = std::hypot(float(int16_t(pad.thumb_lx)), float(int16_t(pad.thumb_ly))) > kDeadzone * 32767.0f;
  if (REXCVAR_GET(free_camera_hold_lb) && g.mode == Mode::kFree && !(uint16_t(pad.buttons) & kHoldButton)) return;
  auto axis = [](int16_t raw) {
    const float v = std::max(-1.0f, float(raw) / 32767.0f);
    return std::fabs(v) < kDeadzone ? 0.0f : (v - std::copysign(kDeadzone, v)) / (1 - kDeadzone);
  };
  float x = axis(int16_t(pad.thumb_rx)), y = axis(int16_t(pad.thumb_ry));
  if (REXCVAR_GET(free_camera_invert_x)) x = -x;
  if (REXCVAR_GET(free_camera_invert_y)) y = -y;
  const float step = std::min(dt, 0.1f) * Setting(REXCVAR_GET(free_camera_speed), 0.1, 5.0);
  g.delta_yaw += x * kYawSpeed * step;
  g.delta_pitch += y * kPitchSpeed * step;
}

// Where the player goes and how fast, over the last kSpeedWindow seconds.
void TrackMovement(Vec3 player, Clock::time_point now) {
  if (!g.samples.empty() && Length(player - g.samples.back().second) > kFollowSnap) {  // put somewhere else
    g.samples.clear();
    g.speed = g.rising = 0;
  }
  g.samples.emplace_back(now, player);
  while (g.samples.size() > 2 && now - g.samples[1].first > std::chrono::duration<float>(kSpeedWindow)) {
    g.samples.pop_front();
  }
  const float span = std::chrono::duration<float>(now - g.samples.front().first).count();
  if (span < 0.05f) return;
  const Vec3 moved = player - g.samples.front().second;
  g.speed = std::hypot(moved.x, moved.y) / span;
  g.rising = moved.z / span;
  if (g.speed > kChaseMinSpeed) {
    g.move_heading = std::atan2(moved.y, moved.x);
    g.have_move = true;
    g.moved_at = now;
  }
}

// Whether the game shows a scene of its own (kCutDistance).
bool SceneShowing(const Frame& frame, float dt) {
  const Vec3 offset = frame.game.eye - frame.player, forward = frame.game.forward;
  auto turned = [](Vec3 a, Vec3 b) { return std::acos(std::clamp(Dot(a, b), -1.0f, 1.0f)); };
  g.walking = g.steering && g.speed > kWalkSpeed ? g.walking + dt : 0;
  const bool back = Length(offset - g.scene_offset) < kBackDistance && turned(forward, g.scene_forward) < kBackTurn;
  g.back = g.scene && back ? g.back + dt : 0;
  if (g.have_last && !g.scene && g.walking <= 0 &&
      (Length(offset - g.last_offset) > kCutDistance || turned(forward, g.last_forward) > kCutTurn)) {
    g.scene = true;
    g.scene_offset = g.last_offset, g.scene_forward = g.last_forward;
    REXLOG_INFO("Free camera: the game shows a scene");
  } else if (g.scene && (g.walking > kWalkSeconds || g.back > kBackSeconds)) {
    g.scene = false;
    REXLOG_INFO("Free camera: the scene is over");
  }
  g.last_offset = offset, g.last_forward = forward;
  g.have_last = true;
  return g.scene;
}

RayHit Ray(const Frame& frame, Vec3 from, Vec3 to) {
  if (!frame.ray || !REXCVAR_GET(free_camera_collision)) return {};
  RayHit hit = frame.ray(from, to);
  if (hit.hit && !Finite(hit.point)) hit.hit = false;
  return hit;
}

// How far from `from` to `to` the way is free, as a share of it: 1 when all of it is. Hits right at the start are the
// Skylander itself. Looked at backwards too: the levels' surfaces have one side, and the camera rose into a slope
// from behind it.
float FreeWay(const Frame& frame, Vec3 from, Vec3 to) {
  const Vec3 way = to - from;
  const float length = Length(way);
  if (length < 1e-3f) return 1;
  auto share = [&](const RayHit& hit) { return std::clamp(Dot(hit.point - from, way) / (length * length), 0.0f, 1.0f); };
  float free = 1, done = 0;
  for (int tries = 0; tries < 3; ++tries) {
    const RayHit hit = Ray(frame, from + way * done, to);
    if (!hit.hit) break;
    const float at = share(hit);
    if (at * length > 0.3f) {
      free = at;
      break;
    }
    done = at + 0.05f / length;
    if (done >= 1) break;
  }
  const RayHit back = Ray(frame, to, from);
  if (back.hit) {
    const float at = share(back);
    if (at * length > 0.6f) free = std::min(free, at);
  }
  return free;
}

// How far the camera has to come in from `distance` behind `pivot` to stay in front of walls.
float WallPull(const Frame& frame, Vec3 pivot, Vec3 forward, float distance) {
  if (!frame.ray || !REXCVAR_GET(free_camera_collision) || distance <= kMinDistance) return 0;
  const Vec3 low = frame.player + Vec3{0, 0, 0.3f}, head = frame.player + Vec3{0, 0, kHeadHeight};
  const Vec3 from = low + (head - low) * std::max(0.0f, FreeWay(frame, low, head) - 0.2f / (kHeadHeight - 0.3f));
  const Vec3 out = forward * -1.0f;
  const Vec3 right = Normalized(Cross(forward, Vec3{0, 0, 1})), up = Cross(right, forward);
  // To the camera and to its picture's edges; none below it (the ground under the camera is handled on its own).
  const Vec3 edges[4] = {{}, right * kCameraRadius, right * -kCameraRadius, up * kCameraRadius};
  float reach = distance;
  for (int round = 0; round < 3; ++round) {
    const Vec3 spot = pivot + out * reach;
    float blocked = 0;
    for (const Vec3& edge : edges) {
      const Vec3 to = spot + edge;
      const float free = FreeWay(frame, from, to);
      if (free < 1) blocked = std::max(blocked, (1 - free) * Length(to - from));
    }
    if (blocked <= 0) break;
    const float shorter = std::max(kMinDistance, reach - (blocked + kWallMargin));
    if (shorter >= reach - 1e-3f) break;
    reach = shorter;
  }
  return std::clamp(distance - reach, 0.0f, distance - kMinDistance);
}

// The point the camera follows: the feet, trailed a little, level through jumps.
void UpdateFollow(const Frame& frame, float dt, Clock::time_point now) {
  const float t = std::clamp((g.rising - kRiseStart) / (kRiseFull - kRiseStart), 0.0f, 1.0f);
  g.rise += std::clamp(t - g.rise, -dt * kRiseDownRate, dt * kRiseUpRate);
  const Vec3 player = frame.player;
  bool grounded = true;
  if (frame.ray) {
    // Without collision for the camera the feet are still asked for: only the walls are off then.
    const RayHit ground = frame.ray(player + Vec3{0, 0, 0.5f}, player - Vec3{0, 0, 0.8f});
    grounded = ground.hit;
  } else {
    grounded = std::fabs(g.rising) < 1.0f;
  }
  if (!grounded && g.grounded) g.airborne_since = now;
  g.grounded = grounded;
  if (!g.have_follow || Length(player - g.follow) > kFollowSnap) {
    g.follow = player;
    g.have_follow = true;
    return;
  }
  const float xy = REXCVAR_GET(free_camera_smooth_follow) ? std::min(1.0f, dt * kFollowRate) : 1.0f;
  g.follow.x += (player.x - g.follow.x) * xy;
  g.follow.y += (player.y - g.follow.y) * xy;
  if (!REXCVAR_GET(free_camera_jump_smoothing)) {
    g.follow.z += (player.z - g.follow.z) * xy;
  } else if (grounded) {
    g.follow.z += (player.z - g.follow.z) * std::min(1.0f, dt * kFollowZRate);
  } else if (g.rising > kRiseStart && player.z > g.follow.z) {
    g.follow.z += (player.z - g.follow.z) * std::min(1.0f, dt * kRiseFollowRate);
  } else if (player.z < g.follow.z - kFallBelow) {
    g.follow.z += (player.z + kFallBelow - g.follow.z) * std::min(1.0f, dt * kFollowFallRate);
  }
}

// The third-person camera's heading towards `target`: quicker the further there is to go, never too fast to stop, a big
// swing keeping the side it started on, and none for a moment when the player runs back towards the camera.
void SwingTo(float target, float dt, Clock::time_point now) {
  float diff = Wrap(target - g.heading);
  if (std::fabs(diff) > kChaseRunBackAngle) {
    if (!g.running_back) g.running_back = true, g.back_since = now;
    if (now - g.back_since < std::chrono::duration<float>(kChaseRunBackSeconds)) diff = 0;
  } else {
    g.running_back = false;
  }
  if (std::fabs(diff) > kChaseSideKeep && g.side != 0 && (diff > 0 ? 1.0f : -1.0f) != g.side) diff += g.side * 2 * kPi;
  if (std::fabs(diff) > kChaseSideStart && g.side == 0) g.side = diff > 0 ? 1.0f : -1.0f;
  if (std::fabs(diff) < kChaseSideEnd) g.side = 0;
  const float big = std::min(1.0f, std::fabs(diff) / kPi);
  const float limit = Setting(REXCVAR_GET(free_camera_chase_max_turn_speed), 10.0, 1000.0) * kDegree *
                      (1 + (kChaseBigTurnBoost - 1) * big);
  float wanted = std::clamp(diff * Setting(REXCVAR_GET(free_camera_chase_turn_rate), 0.1, 30.0) * (1 + big), -limit, limit);
  const float brake = std::sqrt(2 * kChaseTurnAccel * std::fabs(diff));
  wanted = std::clamp(wanted, -brake, brake);
  g.velocity += std::clamp(wanted - g.velocity, -kChaseTurnAccel * dt, kChaseTurnAccel * dt);
  float turn = g.velocity * dt;
  if (std::fabs(turn) > std::fabs(diff) && turn * diff > 0) turn = diff, g.velocity = 0;
  g.heading = Wrap(g.heading + turn);
}

// Falling looks down to where the player lands; on the ground the camera follows the slope along its view.
float Tilt(const Frame& frame, float dt) {
  const float fall =
      g.grounded ? 0.0f : Smooth(std::clamp((-g.rising - kFallStart) / (kFallFull - kFallStart), 0.0f, 1.0f)) * kFallTilt;
  const float fall_rate = (fall > g.fall_tilt ? kFallTiltInRate : kFallTiltOutRate) * kFallTilt * dt;
  g.fall_tilt += std::clamp(fall - g.fall_tilt, -fall_rate, fall_rate);
  const float amount = Setting(REXCVAR_GET(free_camera_slope_tilt), 0.0, 1.0);
  float slope = g.slope_tilt;  // kept in the air
  if (amount <= 0 || !frame.ray) {
    slope = 0;
  } else if (g.grounded) {
    const Vec3 flat = Direction(g.heading, 0);
    const Vec3 a = frame.player + flat * kSlopeReach, b = frame.player - flat * kSlopeReach;
    const RayHit ahead = frame.ray(a + Vec3{0, 0, 3}, a - Vec3{0, 0, 4});
    const RayHit behind = frame.ray(b + Vec3{0, 0, 3}, b - Vec3{0, 0, 4});
    slope = 0;
    if (ahead.hit && behind.hit) {
      const float angle = std::atan2(ahead.point.z - behind.point.z, 2 * kSlopeReach);  // > 0: uphill
      const float steep = std::copysign(std::max(0.0f, std::fabs(angle) - kSlopeDeadband), angle);
      slope = std::clamp(-steep * amount, -kSlopeMaxTilt, kSlopeMaxTilt);
    }
  }
  const float slope_rate = kSlopeRate * kSlopeMaxTilt * dt;
  g.slope_tilt += std::clamp(slope - g.slope_tilt, -slope_rate, slope_rate);
  return g.fall_tilt + g.slope_tilt;
}

// The picture's angle across: the setting's, wider when moving fast.
float Across(float games, float e, float dt) {
  const bool chase = g.mode == Mode::kChase || g.mode == Mode::kStrafe;
  const float target = chase ? std::clamp((g.speed - kSpeedFovStart) / (kSpeedFovFull - kSpeedFovStart), 0.0f, 1.0f) : 0.0f;
  const float band = kSpeedFovDeadband / (kSpeedFovFull - kSpeedFovStart);
  if (!chase) {
    g.speed_fov_held = 0;
  } else if (target >= g.speed_fov_held || target < g.speed_fov_held - band) {
    g.speed_fov_held = target;
  }
  if (g.speed_fov_held >= g.speed_fov) {
    g.speed_fov = std::min(g.speed_fov_held, g.speed_fov + dt * 1.5f);
  } else {
    g.speed_fov += (g.speed_fov_held - g.speed_fov) * (1 - std::exp(-3 * dt / kSpeedFovOutSeconds));
  }
  float half = std::tan(games * kDegree / 2);
  const double wanted = REXCVAR_GET(free_camera_fov);
  if (wanted > 0) half += (std::tan(Setting(wanted, 30.0, 150.0) * kDegree / 2) - half) * e;
  half *= 1 + Setting(REXCVAR_GET(free_camera_speed_fov), 0.0, 1.0) * Smooth(g.speed_fov) * e;
  return std::min(170.0f, 2 * std::atan(half) / kDegree);
}

}  // namespace

void Install(rex::system::IInputSystem* input_system, bool can_strafe) {
  dev::RegisterScriptCommand("freecamera", [](const std::string&) { LogState(); });
  g_input = dynamic_cast<rex::input::InputSystem*>(input_system);
  g_can_strafe = can_strafe;
  REXLOG_INFO("Free camera: {}", g_input ? "ready" : "no input system");
}

// Once more after it was switched off, so Update lets go of everything.
bool Wanted() { return WantedMode() != Mode::kGame || g_mode_now.load() != int(Mode::kGame); }

float Turn() { return g_turn.load(); }

void HoldForScene(bool showing) { g_scene = showing; }

bool Update(const Frame& told, View& out) {
  std::lock_guard lock(g_mutex);
  Frame frame = told;
  if (told.ray) {
    frame.ray = [&told](const Vec3& from, const Vec3& to) {
      const RayHit hit = told.ray(from, to);
      ++g_rays, g_ray_hits += hit.hit;
      return hit;
    };
  }
  frame.held = told.held || g_scene.load();
  g_told = told;
  g_told.held = frame.held;
  g_told.ray = nullptr;
  ++g_frames;
  const auto now = Clock::now();
  float dt = std::chrono::duration<float>(now - g.last).count();
  g.last = now;
  if (!(dt > 0) || dt > 0.25f) dt = 0.25f;
  const Mode wanted = WantedMode();
  // The right mouse button turns the camera then and mustn't attack as well (it is Y otherwise).
  rex::input::mnk::SetRightClickTaken(wanted != Mode::kGame && REXCVAR_GET(free_camera_mouse));
  if (wanted != g.mode) {
    REXLOG_INFO("Free camera: {} camera", ModeName(wanted));
    if (g.mode == Mode::kGame || wanted == Mode::kGame) Hide();
    g.mode = wanted;
    g_mode_now = int(wanted);
  }
  const View& game = frame.game;
  if (wanted == Mode::kGame || !frame.have_player || !Finite(frame.player) || !Finite(game.eye) ||
      std::fabs(Length(game.forward) - 1) > 0.05f || !(game.across > 1 && game.across < 179)) {
    Hide();
    g.samples.clear();
    g.have_last = false;
    return false;
  }
  const float game_heading = std::atan2(game.forward.y, game.forward.x);
  const float game_elevation = std::asin(std::clamp(-game.forward.z, -1.0f, 1.0f));
  g_game_heading = game_heading;
  TrackMovement(frame.player, now);
  ReadInput(dt);
  const bool scene = SceneShowing(frame, dt);
  if (frame.held || scene) {
    if (g.blend > 0) REXLOG_INFO("Free camera: back to the game's camera while it shows something");
    Hide();
    return false;
  }
  UpdateFollow(frame, dt, now);

  const float chase_elevation = Setting(REXCVAR_GET(free_camera_chase_elevation), -15.0, 70.0) * kDegree;
  const float to_player = std::max(2.0f, Dot(frame.player - game.eye, game.forward));
  if (!g.started) {
    g.started = true;
    g.heading = game_heading;
    g.elevation = game_elevation;
    g.distance = std::clamp(to_player, 6.0f, 25.0f);
    if (g.mode != Mode::kFree) {
      g.heading = frame.have_facing ? frame.facing : g.have_move ? g.move_heading : game_heading;
    }
    g_strafe_yaw = frame.have_facing ? frame.facing : g.heading;
  }
  if (g.mode == Mode::kFree) {
    if (g.delta_yaw != 0 || g.delta_pitch != 0) {
      g.turned_at = now;
      g.heading = Wrap(g.heading + g.delta_yaw);  // right: the camera goes round to the right
      g.elevation = std::clamp(g.elevation + g.delta_pitch, kMinElevation, kMaxElevation);
    } else if (REXCVAR_GET(free_camera_auto_recenter) && g.have_move &&
               now - g.turned_at > std::chrono::duration<double>(REXCVAR_GET(free_camera_recenter_delay)) &&
               now - g.moved_at < std::chrono::milliseconds(300)) {
      const float most = dt * kRecenterMaxSpeed;
      g.heading = Wrap(g.heading + std::clamp(Wrap(g.move_heading - g.heading) * std::min(1.0f, dt * kRecenterRate), -most, most));
    }
  } else {
    g.elevation = chase_elevation;
    g.distance = Setting(REXCVAR_GET(free_camera_chase_distance), 2.0, 40.0);
    const bool strafe = g.mode == Mode::kStrafe;
    if (strafe) g_strafe_yaw = Wrap(g_strafe_yaw.load() - g.delta_yaw);  // right: clockwise
    const bool airborne = !strafe && REXCVAR_GET(free_camera_chase_hold_in_air) && !g.grounded &&
                          now - g.airborne_since > std::chrono::milliseconds(150);
    if (airborne || !(strafe || frame.have_facing || g.have_move)) {
      g.velocity = 0;
    } else {
      SwingTo(strafe ? g_strafe_yaw.load() : frame.have_facing ? frame.facing : g.move_heading, dt, now);
    }
  }

  g.blend = std::min(1.0f, g.blend + dt / kBlendSeconds);
  // The game's own shot (an enemy's introduction, a gate opening): the player far off its camera's middle, or behind it.
  {
    const Vec3 to = frame.player + Vec3{0, 0, 1} - game.eye;
    const float along = Dot(to, game.forward);
    const float share = along > 0.5f ? Length(to - game.forward * along) / along : 10.0f;
    const float target = std::clamp((share - kDeferStart) / (kDeferFull - kDeferStart), 0.0f, 1.0f);
    const float was = g.defer;
    g.defer += std::clamp(target - g.defer, -dt / kDeferSeconds, dt / kDeferSeconds);
    if ((was < 0.5f) != (g.defer < 0.5f)) {
      REXLOG_INFO("Free camera: {} the game's own shot", g.defer >= 0.5f ? "over to" : "back from");
    }
  }
  const float e = Smooth(g.blend) * (1 - Smooth(g.defer));
  g_strafing = g.mode == Mode::kStrafe && g.defer < 0.5f;
  if (e <= 0) {
    g_turn = 0;
    g_showing = false;
    return false;
  }

  // From the game's camera to ours by e: the point looked at, the distance, the heading and the elevation.
  const bool chase = g.mode != Mode::kFree;
  Vec3 pivot = game.eye + game.forward * to_player;
  Vec3 ours = g.follow + Vec3{0, 0, kPivotHeight};
  if (chase) ours.z += Setting(REXCVAR_GET(free_camera_chase_look_above), -5.0, 15.0);
  pivot = pivot + (ours - pivot) * e;
  const float zoom = 1 + Setting(REXCVAR_GET(free_camera_bounce_zoom), 0.0, 3.0) * Smooth(g.rise);
  const float distance = to_player + (g.distance * zoom - to_player) * e;
  const float yaw = Wrap(g.heading - game_heading) * e;
  const float heading = game_heading + yaw;
  const float tilt = Tilt(frame, dt);
  const float lowest = std::max(
      kMinElevation, std::asin(std::clamp((frame.player.z + Setting(REXCVAR_GET(free_camera_min_height), 0.0, 10.0) - pivot.z) /
                                              distance, -1.0f, 1.0f)));
  auto elevation = [&](float extra) {
    const float lo = std::min(lowest, kMaxElevation);
    return std::clamp(game_elevation + (g.elevation - game_elevation) * e + (tilt + extra) * e, lo, kMaxElevation);
  };
  Vec3 forward = Direction(heading, elevation(0));
  float needed = WallPull(frame, pivot, forward, distance);
  // Squeezed by a wall the camera rises and looks down over the player.
  {
    const float squeeze = std::clamp((needed / distance - kSqueezeStart) / (kSqueezeFull - kSqueezeStart), 0.0f, 1.0f);
    const float target = Smooth(squeeze) * kSqueezeTilt;
    g.squeeze_tilt += std::clamp(target - g.squeeze_tilt, -kSqueezeFallSpeed * dt, kSqueezeRiseSpeed * dt);
    if (g.squeeze_tilt > 0.01f) {
      forward = Direction(heading, elevation(g.squeeze_tilt));
      needed = WallPull(frame, pivot, forward, distance);
    }
  }
  g.pull = needed >= g.pull ? needed : std::max(needed, g.pull - kPullOutSpeed * dt);
  Vec3 eye = pivot - forward * std::max(kMinDistance, distance - g.pull);
  const RayHit ground = Ray(frame, eye + Vec3{0, 0, 1.5f}, eye - Vec3{0, 0, kGroundClearance});
  if (ground.hit && ground.normal.z > 0.3f) eye.z += std::clamp(ground.point.z + kGroundClearance - eye.z, 0.0f, 3.0f);

  out.eye = eye;
  out.forward = forward;
  out.right = Normalized(Cross(forward, Vec3{0, 0, 1}));
  out.up = Cross(out.right, forward);
  out.across = Across(game.across, e, dt);
  if (!Finite(out.eye) || !Finite(out.right) || !Finite(out.up)) return false;
  g_given = out;
  g_turn = Wrap(heading - game_heading);
  g_turn_at = Ticks();
  g_showing = true;
  return true;
}

void FilterPad(uint8_t* gamepad) {
  if (!gamepad || !g_showing.load() || Clock::duration(Ticks() - g_turn_at.load()) > std::chrono::milliseconds(250)) return;
  auto load = [&](int at) { return rex::memory::load_and_swap<uint16_t>(gamepad + at); };
  auto store = [&](int at, uint16_t v) { rex::memory::store_and_swap<uint16_t>(gamepad + at, v); };
  const Mode mode = Mode(g_mode_now.load());
  if (mode == Mode::kFree || mode == Mode::kStrafe) {  // the right stick is the camera's then
    const bool hold = mode == Mode::kFree && REXCVAR_GET(free_camera_hold_lb);
    if (!hold || (load(0) & kHoldButton)) {
      if (hold) store(0, uint16_t(load(0) & ~kHoldButton));
      store(8, 0);
      store(10, 0);
    }
  }
  const float x = float(int16_t(load(4))), y = float(int16_t(load(6)));
  const bool tilted = std::hypot(x, y) > kDeadzone * 32767.0f;
  g_stick_tilted = tilted;
  if (tilted) g_stick_angle = std::atan2(-x, y);  // from ahead in the picture, > 0 left
  if (!REXCVAR_GET(free_camera_relative_movement) || (x == 0 && y == 0)) return;
  const float turn = g_turn.load(), c = std::cos(turn), s = std::sin(turn);
  auto clamp16 = [](float v) { return uint16_t(int16_t(std::clamp(std::lround(v), -32768L, 32767L))); };
  store(4, clamp16(x * c - y * s));
  store(6, clamp16(x * s + y * c));
}

bool StrafeFacing(float& facing, float& move, bool& moving) {
  if (!g_strafing.load() || !g_showing.load()) return false;
  facing = g_strafe_yaw.load();
  moving = g_stick_tilted.load();
  move = Wrap(g_game_heading.load() + g_turn.load() + g_stick_angle.load());
  return true;
}

}  // namespace skylanders::free_camera
