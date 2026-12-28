#pragma once

// The photo mode: the game stands still, with every player in it, its own display is gone, and the camera flies freely to
// take a picture. Laid out as Imaginators' own selfie mode: the picture in a gold frame with the lines of thirds, what
// moves the camera at the right, the buttons at the bottom; the bar shows the keys of the device used last.
//
//   Move      left stick / W A S D (Shift: faster)      Take a picture   A / Enter
//   Turn      right stick / mouse, arrow keys           Hide the display X / H
//   Zoom      LT RT / mouse wheel, Page Up / Down       Back to start    Y / R
//   Tilt      LB RB / Q E                               Leave            B / Esc / F1
//   Up, down  d-pad / Space C
//
// Opens with bind_photo_mode (F1) or its row in the settings menu (PhotoModeSetting). Not while a friend plays along
// online (their game or their picture would stand still too), and only while the game says it is in play.
//
// What a game has to do (Spyro's Adventure: hooks/free_camera_hook.cpp):
//   - RegisterPhotoMode with its name and `in_play`;
//   - where it hands its camera to the renderer, once a frame while PhotoModeOpen(): stop its time, call
//     PhotoCameraFrame with its own camera and draw with the camera that comes back;
//   - leave out its display (health bars, prompts) while PhotoModeOpen();
//   - as soon as PhotoModeOpen() is false again: let its time run, and draw with its own camera. The time not only from the
//     camera's hook: that one may never come again (its level goes away). The mode closes by itself then.
//
// The pictures are what the game drew, without this display, as PNG files in <Pictures>\Skylanders\<game>. A game started
// with its own data folder (--user_data_root, a test run) keeps them there in Photos; one started by the launcher with a
// profile's folder uses the Pictures folder all the same.

#include <chrono>
#include <functional>
#include <string>

#include "portal/photo_camera.h"

namespace rex::ui {
class ImGuiDrawer;
class Window;
class WindowedAppContext;
}  // namespace rex::ui

namespace skylanders {

struct Setting;

struct PhotoGame {
  std::string name;  // "Spyro's Adventure": the pictures' folder and the start of their names
  // Whether a level or the hub plays now, with a player in it and no talk, cutscene, menu or load. UI thread, cheap. What a
  // game can only see on its own thread it says right after, with EndPhotoMode.
  std::function<bool()> in_play;
};

// Call from ReXApp::OnCreateDialogs, before RegisterSettingsMenu when the settings have PhotoModeSetting. `window`: the
// game's, for the mouse.
void RegisterPhotoMode(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context, rex::ui::Window* window,
                       PhotoGame game);
// Closes it; call from ReXApp::OnShutdown.
void ShutdownPhotoMode();
// Waits for the pictures being written, at most `limit`; false when one isn't done. Before the program ends (closing.cpp).
bool FinishPhotos(std::chrono::milliseconds limit);

// The settings menu's row that opens it.
Setting PhotoModeSetting();

// The row for photo_mode_buttons, the controller buttons that open it (none by default), for the page with the other
// button combinations.
Setting PhotoModeButtonsSetting();

// Open now: the game stands still and leaves out its display. Any thread, cheap.
bool PhotoModeOpen();

// The camera to draw this frame with. `game`: the camera the game would draw with, the same in every frame while it
// stands still (the first one after opening is where the photo camera starts); `middle`: what the camera stays around
// (player 1); `walls`: the game's own test for walls and ground (photo_walls.h), may be empty; asked only while the camera
// moves, some 15 rays a frame, up to 60 in a corner, before this returns. The game's thread, once a frame while PhotoModeOpen(). When the
// mode has just closed the game's own camera comes back.
portal::PhotoPose PhotoCameraFrame(const portal::PhotoPose& game, portal::PhotoVec middle,
                                   const portal::PhotoWalls& walls);

// The game can't go on with it (`why` for the log, a literal): it closes and says that it doesn't work here, or with
// `not_now` that it is for playing and not for a talk or a menu. Any thread.
void EndPhotoMode(const char* why, bool not_now = false);

}  // namespace skylanders
