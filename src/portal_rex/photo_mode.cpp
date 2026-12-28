#include "portal_rex/photo_mode.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <ctime>
#include <exception>
#include <filesystem>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/system_link.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/ui_event.h>
#include <rex/ui/window.h>
#include <rex/ui/window_listener.h>
#include <rex/ui/windowed_app_context.h>

#include "dev/where.h"
#include "portal/data_folder.h"
#include "portal/photo_file.h"
#include "portal/photo_gate.h"
#include "portal/texts.h"
#include "portal_rex/discord_presence.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/network_pad.h"
#include "portal_rex/png_file.h"
#include "portal_rex/portal_look.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/portal_rex.h"
#include "portal_rex/settings_menu.h"
#include "portal_rex/utf8_path.h"

REXCVAR_DECLARE(bool, started_by_launcher);
REXCVAR_DEFINE_BOOL(photo_mode_walls, true, "Game",
                    "Photo mode: the camera stays in front of walls and above the ground (off: it flies through everything)");
REXCVAR_DEFINE_DOUBLE(photo_mode_range, 60.0, "Game",
                      "Photo mode: how far the camera may fly from what it looks at when the mode opens (higher: farther)")
    .range(10.0, 500.0);

// Empty on purpose (the owner, 2026-12-28): a combination is there for who wants one, the row in the settings menu for the rest.
REXCVAR_DEFINE_STRING(photo_mode_buttons, "", "Input",
                      "Controller buttons that open the photo mode; same format as portal_menu_open_buttons, empty for none");

namespace skylanders {
namespace {

using namespace menu_draw;
using Clock = std::chrono::steady_clock;

const char* Tr(const char* en, const char* de) { return texts::Pick(GermanText(), en, de); }

constexpr float kDeadzone = 0.18f;
constexpr float kMouseRadians = 0.0022f;  // a pixel of the mouse
constexpr float kSavedSeconds = 2.0f;     // the line after a picture
// Until the picture on the screen is one of ours: the game draws ahead of what is shown by a frame or two, and the first
// frames still carry its display.
constexpr int kFramesBeforePicture = 5;

PhotoGame g_game;  // set once, before the mode can open
rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;
rex::ui::Window* g_window = nullptr;

std::atomic<bool> g_open{false};
std::atomic<const char*> g_end_why{nullptr};  // EndPhotoMode, taken by the dialog's next frame
std::atomic<bool> g_end_not_now{false};
std::atomic<int> g_frames{0};                 // the game's frames with our camera since the mode opened

// Between the display (what the player does) and the game's thread (the camera).
std::mutex g_mutex;
portal::PhotoInput g_input;  // the sticks and keys as they are; the mouse and the wheel add up until taken
bool g_reset = false;
bool g_started = false;
portal::PhotoCamera g_camera;
Clock::time_point g_last_step{};
float g_zoom = 1;

// Pictures being written: the line shows once one is really there. Shared with the writing threads, which may outlast
// the display.
struct Saving {
  std::mutex mutex;
  int running = 0;
  int done = 0;     // finished since the display last looked
  bool ok = false;  // how the last one ended
  bool aside = false;  // it is in the game's data folder instead
  bool busy = false;   // a press came while kMaxSaving were being written
};
const std::shared_ptr<Saving> g_saving = std::make_shared<Saving>();
constexpr int kMaxSaving = 2;  // a picture at 4x is 60 MB until it is packed

// Friends online: their picture or their game would stand still with ours.
bool Online() { return rex::system::system_link::enabled() || CoopGuestsHere() > 0; }

const char* NotNowText() {
  return Tr("The photo mode works in a level or the hub, not in dialogues or menus",
            "Der Fotomodus geht, w\xC3\xA4hrend du spielst: im Level oder in der Oberwelt, nicht in einem "
            "Gespr\xC3\xA4" "ch oder Men\xC3\xBC");
}
// Why the mode doesn't open, or ended: often said over the game's pause menu, so above its heading.
void Say(const char* text) { ShowPortalToast(text, true); }

const char* NotHereText() { return Tr("The photo mode doesn't work here", "Der Fotomodus geht hier nicht"); }

// How a picture ended, in both languages.
struct Outcome {
  const char *en, *de;
};
// texts: Outcome
constexpr Outcome kFailed{"The picture couldn't be saved", "Das Bild konnte nicht gespeichert werden"};
constexpr Outcome kSaved{"Picture saved", "Bild gespeichert"};
constexpr Outcome kSavedAside{"Picture saved in the game's data folder", "Bild im Datenordner des Spiels gespeichert"};
Outcome OutcomeText(bool ok, bool aside) { return !ok ? kFailed : aside ? kSavedAside : kSaved; }

// Where a picture goes: the first of these that takes it. The second one isn't where the player looks for it.
std::vector<std::filesystem::path> PhotoFolders() {
  const std::string root = REXCVAR_GET(user_data_root);
  if (!root.empty() && !REXCVAR_GET(started_by_launcher)) {
    // A run with its own data folder keeps its pictures there: a test never writes into the player's Pictures.
    return {std::filesystem::path(std::u8string(root.begin(), root.end())) / "Photos"};
  }
  std::filesystem::path folder = PicturesFolder();
  if (!folder.empty()) {
    folder = folder / "Skylanders" / std::filesystem::path(std::u8string(g_game.name.begin(), g_game.name.end()));
  }
  return {folder, SharedUserDataRoot() / "Photos"};
}

// Takes the picture on the screen (the game's, without this display) and writes it on a thread of its own. UI thread.
void TakePhoto() {
  if (!g_open.load() || g_frames.load() < kFramesBeforePicture) return;
  {
    std::lock_guard lock(g_saving->mutex);
    if (g_saving->running >= kMaxSaving) {
      g_saving->busy = true;
      return;
    }
    ++g_saving->running;
  }
  int width = 0, height = 0;
  std::vector<uint8_t> rgba;
  const bool have = CaptureGamePicture(width, height, rgba);
  std::tm when{};
  const std::time_t now = std::time(nullptr);
#if defined(_WIN32)
  localtime_s(&when, &now);
#else
  localtime_r(&now, &when);
#endif
  const std::string name = portal::PhotoFileName(g_game.name, CurrentLevelName(), when);
  std::thread([saving = g_saving, have, folders = PhotoFolders(), name, width, height, rgba = std::move(rgba)] {
    int where = -1;
    try {
      if (have) {
        where = portal::SavePhoto(folders, name, [&](const std::filesystem::path& path) {
          return WritePng(path, width, height, rgba.data());
        });
      }
      if (where >= 0) portal::RemoveUnfinishedPhotos(folders[size_t(where)]);
    } catch (const std::exception&) {
      // No memory for the second copy of a very large picture, say: the game goes on, and the player reads that it failed.
    }
    const bool ok = where >= 0, aside = where > 0;
    // No folder and no file name in the log: the folder holds the player's name.
    if (ok) {
      REXLOG_INFO("Photo mode: picture saved ({} x {}){}", width, height, aside ? ", in the game's data folder" : "");
    } else {
      REXLOG_WARN("Photo mode: the picture couldn't be {}", have ? "written" : "taken");
    }
    if (!g_open.load()) {  // left meanwhile: the game's message line says how it ended
      const Outcome text = OutcomeText(ok, aside);
      PostPortalToast(text.en, text.de);
    }
    std::lock_guard lock(saving->mutex);
    --saving->running;
    ++saving->done;
    saving->ok = ok;
    saving->aside = aside;
  }).detach();
}

// The mouse in the game's window while the mode is open: held in place, only its way counts (Window::SetRelativeMouseMode).
// UI thread.
class MouseHold final : public rex::ui::WindowInputListener {
 public:
  explicit MouseHold(rex::ui::Window* window) : window_(window) {
    if (!window_) return;
    window_->AddInputListener(this, 0);
    Hold(true);
  }
  ~MouseHold() override {
    if (!window_) return;
    Hold(false);
    window_->RemoveInputListener(this);
  }
  // Another window in front gets the mouse back.
  void Follow() {
    if (!window_ || !g_app_context || held_ == window_->HasFocus()) return;
    // The window's calls belong to the UI thread; a game with a renderer of its own draws this display on another one.
    if (g_app_context->IsInUIThread()) Hold(!held_);
  }
  void OnMouseMove(rex::ui::MouseEvent& e) override {
    if (!held_) return;
    std::lock_guard lock(g_mutex);
    g_input.mouse_x += e.dx() * kMouseRadians;
    g_input.mouse_y -= e.dy() * kMouseRadians;
    moved_ += std::fabs(e.dx()) + std::fabs(e.dy());
  }
  // Whether the mouse was used since the last call (a knock against the table is not).
  bool TakeMoved() {
    std::lock_guard lock(g_mutex);
    const bool moved = moved_ > 6;
    if (moved) moved_ = 0;
    return moved;
  }

 private:
  void Hold(bool hold) {
    held_ = hold;
    // Hidden already: the SDK's own mouse look (mnk_mouse) holds it, and lets it go itself.
    if (hold && window_->GetCursorVisibility() == rex::ui::Window::CursorVisibility::kHidden) return;
    if (!hold && !ours_) return;
    ours_ = hold;
    if (hold) cursor_ = window_->GetCursorVisibility();
    window_->SetCursorVisibility(hold ? rex::ui::Window::CursorVisibility::kHidden : cursor_);
    window_->SetRelativeMouseMode(hold);
  }

  rex::ui::Window* window_;
  rex::ui::Window::CursorVisibility cursor_ = rex::ui::Window::CursorVisibility::kVisible;
  bool held_ = false;
  bool ours_ = false;  // held by us, not by the SDK
  float moved_ = 0;  // under g_mutex
};

float Axis(int16_t raw) {
  const float v = std::max(-1.0f, float(raw) / 32767.0f);
  if (std::fabs(v) < kDeadzone) return 0;
  const float past = (std::fabs(v) - kDeadzone) / (1 - kDeadzone);
  return std::copysign(past * past, v);  // fine near the middle, for aiming
}
float Trigger(uint8_t raw) { return raw < 30 ? 0.0f : float(raw - 30) / 225.0f; }

class PhotoModeDialog final : public rex::ui::ImGuiDialog {
 public:
  PhotoModeDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done)
      : ImGuiDialog(drawer), on_done_(std::move(on_done)), mouse_(g_window) {
    {
      std::lock_guard lock(g_mutex);
      g_input = {};
      g_reset = g_started = false;
      g_zoom = 1;
    }
    {
      std::lock_guard lock(g_saving->mutex);
      g_saving->done = 0;
      g_saving->busy = false;
    }
    g_frames.store(0);
    g_end_why.store(nullptr);
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close(); });  // the settings menu takes over
    // The motors go off: the game's own "off" may wait for its time, which stands still.
    menu_input::SetGameStopped(true);
    g_open.store(true);
    REXLOG_INFO("Photo mode: opened");
  }

  ~PhotoModeDialog() override { End(); }

  void Close() {
    if (done_) return;
    End();
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    if (const char* why = g_end_why.exchange(nullptr)) {
      REXLOG_WARN("Photo mode: ends ({})", why);
      Say(g_end_not_now.load() ? NotNowText() : NotHereText());
      return Close();
    }
    if (Online()) {
      REXLOG_INFO("Photo mode: ends, a friend plays along");
      return Close();
    }
    // The game draws no frame of the level (any more), a load began in the same moment, say, or it is in another level by
    // now. Its time has to run then, or it would never get on.
    const auto now = Clock::now();
    const float since = std::chrono::duration<float>(now - std::exchange(last_look_, now)).count();
    const bool elsewhere = dev::LevelVisits() != level_visits_;
    if (stall_.Stopped(g_frames.load(), since) || elsewhere) {
      REXLOG_WARN("Photo mode: ends, the game draws {}", elsewhere ? "another level" : "no scene");
      Say(NotHereText());
      return Close();
    }
    SetScale(io.DisplaySize.y / 1080.0f);
    mouse_.Follow();
    HandleInput(io);
    if (done_) return;

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##photo_mode", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    if (!hidden_) {
      const int first_vertex = dl->VtxBuffer.Size;
      DrawFrame(dl, W, H);
      DrawControls(dl, W);
      DrawButtons(dl, W);
      FadeVertices(dl, first_vertex, std::chrono::duration<float>(Clock::now() - opened_).count() / 0.15f);
    }
    DrawSaved(dl);
    ImGui::End();
  }

 private:
  void End() {
    if (done_) return;
    done_ = true;
    g_open.store(false);
    menu_input::SetGameStopped(false);
    menu_input::SetMenuOpen(false);
    REXLOG_INFO("Photo mode: closed");
  }

  // The gold frame and the thin lines that part the picture in thirds, as in Imaginators.
  void DrawFrame(ImDrawList* dl, float W, float H) {
    const float line = std::max(1.0f, S(1.5f));
    for (int i = 1; i < 3; ++i) {
      const float x = W * float(i) / 3, y = H * float(i) / 3;
      dl->AddLine({x, 0}, {x, H}, Rgba(255, 255, 255, 80), line);
      dl->AddLine({0, y}, {W, y}, Rgba(255, 255, 255, 80), line);
    }
    dl->AddRect({S(9), S(9)}, {W - S(9), H - S(9)}, kGoldDark, S(20), 0, S(8));
    dl->AddRect({S(9), S(9)}, {W - S(9), H - S(9)}, kGold, S(20), 0, S(4));
  }

  // What moves the camera, one below the other at the right.
  void DrawControls(ImDrawList* dl, float W) {
    float zoom = 1;
    {
      std::lock_guard lock(g_mutex);
      zoom = g_zoom;
    }
    char closer[48];
    std::snprintf(closer, sizeof(closer), "%s  %.1fx", Tr("Zoom", "Zoomen"), double(zoom));
    struct Row {
      const char* pad;
      bool round;
      std::string key, label;
    };
    const Row rows[] = {
        {"LS", true, "W A S D", Tr("Move", "Bewegen")},
        {"RS", true, Tr("Mouse", "Maus"), Tr("Turn", "Drehen")},
        {"LT / RT", false, Tr("Wheel", "Mausrad"), closer},
        {"LB / RB", false, "Q / E", Tr("Tilt", "Neigen")},
        {Tr("D-pad", "Steuerkreuz"), false, Tr("Space / C", "Leertaste / C"), Tr("Up and down", "Hoch und runter")},
    };
    const float size = S(28), step = S(62);
    float widest = 0;
    for (const Row& row : rows) {
      widest = std::max(widest, HintWidth(row.pad, "", row.round, row.key) - S(20) + TextSize(BoldFont(), size, row.label).x);
    }
    const float x = W - S(56) - widest;
    float y = S(200);
    for (const Row& row : rows) {
      const float w = Hint(dl, {x, y}, row.pad, kHintGrey, "", row.round, row.key) - S(20);
      OutlinedLabel(dl, BoldFont(), size, {x + w, CapCentredY(y + S(15), size)}, kGold, row.label, S(2));
      y += step;
    }
  }

  // The bar of the menus with the buttons.
  void DrawButtons(ImDrawList* dl, float W) {
    MenuPage page;
    const float half = std::min(W * 0.46f, S(560));
    const ImVec2 a{W / 2 - half, S(956)}, b{W / 2 + half, S(1044)};
    DrawMenuBar(dl, a, b);
    page.hints = {a.x + S(58), (a.y + b.y) / 2 - S(17)};
    page.hints_right = b.x - S(58);
    const int first = dl->VtxBuffer.Size;
    float x = page.hints.x;
    const float y = page.hints.y;
    x += Hint(dl, {x, y}, "A", kAcceptGreen, Tr("Take a picture", "Foto machen"), true, "Enter");
    x += Hint(dl, {x, y}, "X", kDetailsBlue, Tr("Hide this", "Ausblenden"), true, "H");
    x += Hint(dl, {x, y}, "Y", kYellow, Tr("Reset", "Zur\xC3\xBC" "cksetzen"), true, "R");
    x += Hint(dl, {x, y}, "B", kBackRed, Tr("Back", "Zur\xC3\xBC" "ck"), true, "Esc");
    CentreHints(dl, page, first, x);
  }

  // "Picture saved", small in the corner, once the file is there. Also while the display is hidden: nothing else would say
  // that the button did something.
  void DrawSaved(ImDrawList* dl) {
    {
      std::lock_guard lock(g_saving->mutex);
      if (g_saving->done > 0) {
        g_saving->done = 0;
        saved_at_ = Clock::now();
        const Outcome text = OutcomeText(g_saving->ok, g_saving->aside);
        saved_ = Tr(text.en, text.de);
      }
      if (std::exchange(g_saving->busy, false)) {
        saved_at_ = Clock::now();
        saved_ = Tr("One moment, the last pictures are still being saved",
                    "Einen Moment, die letzten Bilder werden noch gespeichert");
      }
    }
    const float age = std::chrono::duration<float>(Clock::now() - saved_at_).count();
    if (!saved_ || age > kSavedSeconds) return;
    const float size = S(20);
    const ImVec2 text = TextSize(BoldFont(), size, saved_);
    const ImVec2 a{S(34), S(34)}, b{a.x + text.x + S(28), a.y + S(38)};
    const int first = dl->VtxBuffer.Size;
    dl->AddRectFilled(a, b, Rgba(16, 26, 66, 215), S(10));
    Label(dl, BoldFont(), size, {a.x + S(14), CapCentredY((a.y + b.y) / 2, size)}, kWhite, saved_);
    FadeVertices(dl, first, std::min({1.0f, age / 0.12f, (kSavedSeconds - age) / 0.35f}));
  }

  void HandleInput(ImGuiIO& io) {
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) return Close();  // always, whatever a controller does
    portal::PhotoInput in;
    bool take = false, hide = false, reset = false, leave = false, pad_used = false, held = false;
    // Every controller here steers: with several players, whoever wants to.
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (!device.pollable || device.guest) continue;
      const auto pad = menu_input::ReadPad(device.id);
      if (!pad) continue;
      const uint16_t buttons = pad->buttons;
      auto down = [&](uint16_t bit) { return (buttons & bit) != 0 ? 1.0f : 0.0f; };
      const float moves[] = {Axis(pad->thumb_lx),
                             Axis(pad->thumb_ly),
                             Axis(pad->thumb_rx),
                             Axis(pad->thumb_ry),
                             Trigger(pad->right_trigger) - Trigger(pad->left_trigger),
                             down(rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER) - down(rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER),
                             down(rex::input::X_INPUT_GAMEPAD_DPAD_UP) - down(rex::input::X_INPUT_GAMEPAD_DPAD_DOWN)};
      uint16_t& before = pads_[uint64_t(device.id)];
      const uint16_t fresh = uint16_t(buttons & ~before);
      before = buttons;
      const bool busy = buttons != 0 || std::any_of(std::begin(moves), std::end(moves), [](float v) { return v != 0; });
      held |= buttons != 0;
      if (!release_.done) continue;
      pad_used |= busy;
      in.side += moves[0];
      in.ahead += moves[1];
      in.turn_x += moves[2];
      in.turn_y += moves[3];
      in.zoom += moves[4];
      in.tilt += moves[5];
      in.rise += moves[6];
      take |= (fresh & rex::input::X_INPUT_GAMEPAD_A) != 0;
      hide |= (fresh & rex::input::X_INPUT_GAMEPAD_X) != 0;
      reset |= (fresh & rex::input::X_INPUT_GAMEPAD_Y) != 0;
      leave |= (fresh & rex::input::X_INPUT_GAMEPAD_B) != 0;
    }
    // The press that opened it (A on the settings' row) is let go first.
    if (!release_.done) {
      release_.Waits(held || ImGui::IsKeyDown(ImGuiKey_Enter),
                     std::chrono::duration<float>(Clock::now() - opened_).count());
      return;
    }
    auto key = [](ImGuiKey k) { return ImGui::IsKeyDown(k) ? 1.0f : 0.0f; };
    portal::PhotoInput keys;
    keys.side = key(ImGuiKey_D) - key(ImGuiKey_A);
    keys.ahead = key(ImGuiKey_W) - key(ImGuiKey_S);
    keys.turn_x = key(ImGuiKey_RightArrow) - key(ImGuiKey_LeftArrow);
    keys.turn_y = key(ImGuiKey_UpArrow) - key(ImGuiKey_DownArrow);
    keys.zoom = key(ImGuiKey_PageUp) - key(ImGuiKey_PageDown);
    keys.tilt = key(ImGuiKey_E) - key(ImGuiKey_Q);
    keys.rise = key(ImGuiKey_Space) - key(ImGuiKey_C);
    const bool key_take = ImGui::IsKeyPressed(ImGuiKey_Enter, false), key_hide = ImGui::IsKeyPressed(ImGuiKey_H, false),
               key_reset = ImGui::IsKeyPressed(ImGuiKey_R, false);
    const bool keys_used = keys.side != 0 || keys.ahead != 0 || keys.turn_x != 0 || keys.turn_y != 0 || keys.zoom != 0 ||
                           keys.tilt != 0 || keys.rise != 0 || io.MouseWheel != 0 || key_take || key_hide || key_reset;
    if (mouse_.TakeMoved() || keys_used) {
      UseKeyboardHints(true);
    } else if (pad_used) {
      UseKeyboardHints(false);
    }
    {
      std::lock_guard lock(g_mutex);
      g_input.side = in.side + keys.side;
      g_input.ahead = in.ahead + keys.ahead;
      g_input.turn_x = in.turn_x + keys.turn_x;
      g_input.turn_y = in.turn_y + keys.turn_y;
      g_input.zoom = in.zoom + keys.zoom;
      g_input.tilt = in.tilt + keys.tilt;
      g_input.rise = in.rise + keys.rise;
      g_input.wheel += io.MouseWheel;
      g_input.fast = ImGui::IsKeyDown(ImGuiKey_LeftShift) || ImGui::IsKeyDown(ImGuiKey_RightShift);
      if (reset || key_reset) g_reset = true;
    }
    if (hide || key_hide) hidden_ = !hidden_;
    // Not from inside the drawing: reading the picture back waits for the graphics.
    if ((take || key_take) && g_app_context) g_app_context->CallInUIThreadDeferred(TakePhoto);
    if (leave) Close();
  }

  std::function<void()> on_done_;
  MouseHold mouse_;
  bool done_ = false;
  bool first_frame_ = true;
  portal::PhotoRelease release_;
  portal::PhotoStall stall_;
  bool hidden_ = false;
  const char* saved_ = nullptr;
  Clock::time_point saved_at_{};
  Clock::time_point opened_ = Clock::now(), last_look_ = opened_;
  const uint32_t level_visits_ = dev::LevelVisits();
  std::unordered_map<uint64_t, uint16_t> pads_;  // by device: the buttons as last read
};

// UI thread only.
std::unique_ptr<PhotoModeDialog> g_dialog;

void OpenPhotoMode() {
  if (g_dialog || !g_drawer || menu_input::MenuOpen()) return;
  if (Online()) {
    Say(Tr("The photo mode doesn't work while you play together online",
           "Der Fotomodus geht nicht, w\xC3\xA4hrend ihr online zusammen spielt"));
    return;
  }
  if (!g_game.in_play || !g_game.in_play()) {
    Say(NotNowText());
    return;
  }
  g_dialog = std::make_unique<PhotoModeDialog>(g_drawer, [] {
    // The dialog closes inside its own OnDraw; destroy it afterwards.
    g_app_context->CallInUIThreadDeferred([] { g_dialog.reset(); });
  });
}

}  // namespace

void RegisterPhotoMode(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context, rex::ui::Window* window,
                       PhotoGame game) {
  g_drawer = drawer;
  g_app_context = app_context;
  g_window = window;
  g_game = std::move(game);
  menu_input::SetButtonEntries(menu_input::ButtonAction::kPhotoMode, [] { return REXCVAR_GET(photo_mode_buttons); });
  menu_input::SetButtonHandler(menu_input::ButtonAction::kPhotoMode, [](rex::input::DeviceId, uint32_t) {
    if (g_app_context) g_app_context->CallInUIThreadDeferred(OpenPhotoMode);
  });
  rex::ui::RegisterBind("bind_photo_mode", "F1", "Open or leave the photo mode (the game stands still, the camera flies)",
                        [] {
                          // The binds also get the key's repeats: held down, F1 opened and closed it over and over.
                          static Clock::time_point last{};
                          const auto now = Clock::now();
                          const bool repeat = now - last < std::chrono::milliseconds(600);
                          last = now;
                          if (repeat) return;
                          if (g_dialog) {
                            g_dialog->Close();
                          } else {
                            OpenPhotoMode();
                          }
                        });
}

void ShutdownPhotoMode() {
  g_dialog.reset();
  g_window = nullptr;
  g_drawer = nullptr;
}

bool FinishPhotos(std::chrono::milliseconds limit) {
  const auto until = Clock::now() + limit;
  for (;;) {
    {
      std::lock_guard lock(g_saving->mutex);
      if (g_saving->running == 0) return true;
    }
    if (Clock::now() >= until) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
}

Setting PhotoModeSetting() {
  Setting s;
  s.en = "Photo mode";
  s.de = "Fotomodus";
  s.help_en =
      "The game stands still for everyone and the camera flies freely, for a picture or just to look around. F1 on the "
      "keyboard opens it too, and a button combination if you choose one on the Controls page. The pictures are in your Pictures folder, under Skylanders.\n"
      "\n"
      "Not while you play together online.";
  s.help_de =
      "Das Spiel bleibt f\xC3\xBCr alle stehen und die Kamera fliegt frei, f\xC3\xBCr ein Foto oder nur zum Umsehen. "
      "Auf der Tastatur \xC3\xB6" "ffnet ihn auch F1, am Controller eine Tastenkombination, wenn du auf der Seite Steuerung eine w\xC3\xA4hlst. Die Fotos liegen in deinem Bilder-Ordner unter Skylanders.\n"
      "\n"
      "Nicht, w\xC3\xA4hrend ihr online zusammen spielt.";
  s.action = [] { OpenPhotoMode(); };
  return s;
}

Setting PhotoModeButtonsSetting() {
  Setting s{"photo_mode_buttons", "Photo mode", "Fotomodus",
            "Opens the photo mode with the controller (keyboard: F1). Without a combination it has a row of its own in this menu, also called Photo mode.",
            "\xC3\x96" "ffnet den Fotomodus mit dem Controller (Tastatur: F1). Ohne Kombination hat er in diesem "
            "Men\xC3\xBC eine eigene Zeile, sie hei\xC3\x9Ft auch Fotomodus.",
            {{"", "Off", "Aus"},
             {"back+rs", "Back+R3 (press the right stick)", "Back+R3 (rechten Stick dr\xC3\xBC" "cken)"},
             {"back+a", "Back+A", "Back+A"}}};
  s.buttons = true;
  return s;
}

bool PhotoModeOpen() { return g_open.load(std::memory_order_acquire); }

portal::PhotoPose PhotoCameraFrame(const portal::PhotoPose& game, portal::PhotoVec middle,
                                   const portal::PhotoWalls& walls) {
  if (!g_open.load(std::memory_order_acquire)) return game;
  portal::PhotoInput input;
  bool reset = false;
  {
    std::lock_guard lock(g_mutex);
    input = g_input;
    g_input.mouse_x = g_input.mouse_y = g_input.wheel = 0;
    reset = std::exchange(g_reset, false);
    const auto now = Clock::now();
    if (!g_started) {
      g_started = true;
      g_last_step = now;
      portal::PhotoLimits limits;
      limits.radius = float(std::clamp(REXCVAR_GET(photo_mode_range), 10.0, 500.0));
      g_camera.Start(game, middle, limits);
      return game;
    }
    if (reset) g_camera.Reset();
    const float dt = std::chrono::duration<float>(now - g_last_step).count();
    g_last_step = now;
    g_camera.Step(input, dt, REXCVAR_GET(photo_mode_walls) ? walls : portal::PhotoWalls{});
    g_zoom = g_camera.Zoom();
    g_frames.fetch_add(1);
    return g_camera.Pose();
  }
}

void EndPhotoMode(const char* why, bool not_now) {
  g_end_not_now.store(not_now);
  g_end_why.store(why);
}

}  // namespace skylanders
