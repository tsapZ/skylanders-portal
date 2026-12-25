#pragma once

#include <imgui.h>

namespace skylanders {

// For one frame of a menu: somebody else's mouse does nothing in it (menu_input::KeyboardSteersMenu). Put back at the end, so the
// next frame's clicks and moves come out right.
class QuietMouse {
 public:
  QuietMouse(ImGuiIO& io, bool quiet)
      : io_(io), quiet_(quiet), down_(io.MouseDown[0]), clicked_(io.MouseClicked[0]), wheel_(io.MouseWheel), delta_(io.MouseDelta) {
    if (!quiet_) return;
    // ImGui::IsMouseClicked asks whether the button is down and since when, not MouseClicked: without MouseDown a click by
    // player 1 took player 2's Skylander off in the overview (laptop run 2026-12-25).
    io_.MouseDown[0] = false;
    io_.MouseClicked[0] = false;
    io_.MouseWheel = 0;
    io_.MouseDelta = {0, 0};
  }
  ~QuietMouse() {
    if (!quiet_) return;
    io_.MouseDown[0] = down_;
    io_.MouseClicked[0] = clicked_;
    io_.MouseWheel = wheel_;
    io_.MouseDelta = delta_;
  }
  QuietMouse(const QuietMouse&) = delete;
  QuietMouse& operator=(const QuietMouse&) = delete;

 private:
  ImGuiIO& io_;
  const bool quiet_, down_, clicked_;
  const float wheel_;
  const ImVec2 delta_;
};

}  // namespace skylanders
