#include "portal_rex/settings_menu.h"

#include <algorithm>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <string_view>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <cerrno>
#include <signal.h>
#include <unistd.h>
#include <SDL3/SDL.h>
#endif

#include <imgui.h>
#include <rex/audio/downmix.h>
#include <rex/cvar.h>
#include <rex/input/device.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/windowed_app_context.h>

#include "portal/key_binds.h"
#include "portal/picture_size.h"
#include "portal/setting_look.h"
#include "portal/texts.h"
#include "portal_rex/input_pictures.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_look.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/portal_rex.h"
#include "portal_rex/picture_check.h"
#include "portal_rex/last_seconds.h"
#include "portal_rex/problem_note.h"
#include "portal_rex/settings_file.h"
#include "portal_rex/settings_schema.h"

// The game's volume, 0-100 % (SwapForceRecomp #68: only Windows' mixer could turn a game down): the
// SDK's output gain (rexglue-sdk downmix.h SetOutputGain, which nothing else sets), applied at the
// start and while the row changes.
REXCVAR_DEFINE_INT32(game_volume, 100, "Audio", "The game's volume, 0-100 %").range(0, 100);
// The SDK's frame rate window (its debug overlay, F3) open from the start (Core of Light #28).
REXCVAR_DEFINE_BOOL(show_fps, false, "UI", "Shows the game's frame rate in the top left corner (F3 switches it too)");

namespace {

void ApplyGameVolume(int percent) {
  rex::audio::SetOutputGain(float(std::clamp(percent, 0, 100)) / 100.0f);
}

// The frame rate window on or off: the SDK's own key bind for it (bind_debug_overlay, F3 unless
// changed), pressed as a key press in the window would.
void ToggleFpsWindow() {
  std::string key = rex::cvar::GetFlagByName("bind_debug_overlay");
  if (key.empty()) key = "F3";
  if (const auto comma = key.find(','); comma != std::string::npos) key.resize(comma);
  rex::ui::KeyEvent event(nullptr, rex::ui::ParseVirtualKey(key), 1, false, false, false, false, false);
  rex::ui::ProcessKeyEvent(event);
}

}  // namespace

REXCVAR_DEFINE_UINT32(restart_wait_pid, 0, "Launcher",
                      "Set by F4's \"Spiel neu starten\": the new game waits for this process to end first");
REXCVAR_DEFINE_BOOL(started_by_launcher, false, "Launcher",
                    "Started by the Core of Light launcher: the settings menu leaves out the "
                    "Graphics page and the start-up settings, which the launcher sets");

namespace skylanders {
namespace {

using namespace menu_draw;
using rex::input::DeviceId;
using Clock = std::chrono::steady_clock;

bool g_german = false;

std::string Tr(const std::string& en, const std::string& de) {
  return g_german && !de.empty() ? de : texts::T(en, de);
}
const char* Tr(const char* en, const char* de) { return texts::Pick(g_german, en, de); }

// What the menu does with one frame of input.
struct Actions {
  bool up = false, down = false, left = false, right = false;
  bool accept = false, back = false, prev_page = false, next_page = false, save = false;
};

// Edges and key repeat for one controller.
class PadReader {
 public:
  Actions Read(const rex::input::X_INPUT_GAMEPAD& pad) {
    Actions a;
    const uint16_t buttons = pad.buttons;
    auto pressed = [&](uint16_t bit) { return (buttons & bit) && !(prev_ & bit); };
    a.accept = pressed(rex::input::X_INPUT_GAMEPAD_A);
    a.save = pressed(rex::input::X_INPUT_GAMEPAD_Y);
    a.back = pressed(rex::input::X_INPUT_GAMEPAD_B) || pressed(rex::input::X_INPUT_GAMEPAD_START) ||
             (menu_input::IsActionChord(menu_input::ButtonAction::kSettingsMenu, buttons) &&
              !menu_input::IsActionChord(menu_input::ButtonAction::kSettingsMenu, prev_));
    const bool lt = pad.left_trigger > 128, rt = pad.right_trigger > 128;
    a.prev_page = pressed(rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER) || (lt && !prev_lt_);
    a.next_page = pressed(rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER) || (rt && !prev_rt_);
    prev_lt_ = lt;
    prev_rt_ = rt;
    const float lx = float(int16_t(pad.thumb_lx)) / 32767.0f;
    const float ly = float(int16_t(pad.thumb_ly)) / 32767.0f;
    const bool dirs[4] = {
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_UP) || ly > 0.55f,
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_DOWN) || ly < -0.55f,
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT) || lx < -0.55f,
        (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.55f,
    };
    bool* outs[4] = {&a.up, &a.down, &a.left, &a.right};
    const auto now = Clock::now();
    for (int i = 0; i < 4; ++i) {
      if (dirs[i] && !held_[i]) {
        *outs[i] = true;
        next_repeat_[i] = now + std::chrono::milliseconds(350);
      } else if (dirs[i] && now >= next_repeat_[i]) {
        *outs[i] = true;
        next_repeat_[i] = now + std::chrono::milliseconds(110);
      }
      held_[i] = dirs[i];
    }
    prev_ = buttons;
    return a;
  }

  static bool Released(const rex::input::X_INPUT_GAMEPAD& pad) {
    return uint16_t(pad.buttons) == 0 && pad.left_trigger < 30 && pad.right_trigger < 30;
  }

 private:
  uint16_t prev_ = 0;
  bool prev_lt_ = false, prev_rt_ = false;
  bool held_[4] = {};
  Clock::time_point next_repeat_[4]{};
};

Actions ReadKeyboard() {
  Actions a;
  auto key = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, true); };
  auto once = [](ImGuiKey k) { return ImGui::IsKeyPressed(k, false); };
  a.up = key(ImGuiKey_UpArrow) || key(ImGuiKey_W);
  a.down = key(ImGuiKey_DownArrow) || key(ImGuiKey_S);
  a.left = key(ImGuiKey_LeftArrow) || key(ImGuiKey_A);
  a.right = key(ImGuiKey_RightArrow) || key(ImGuiKey_D);
  a.accept = once(ImGuiKey_Enter) || once(ImGuiKey_KeypadEnter) || once(ImGuiKey_Space);
  a.back = once(ImGuiKey_Escape) || once(ImGuiKey_Backspace);
  // The keys arrive by their place on a US keyboard: on a German one the key printed Y is ImGui's Z
  // (found 2026-10-24: Y didn't save there). Both save; the menu has no other use for Z.
  a.save = once(ImGuiKey_Y) || once(ImGuiKey_Z);
  a.prev_page = once(ImGuiKey_Q) || once(ImGuiKey_1);
  a.next_page = once(ImGuiKey_E) || once(ImGuiKey_3);
  return a;
}

bool Any(const Actions& a) {
  return a.up || a.down || a.left || a.right || a.accept || a.back || a.prev_page || a.next_page ||
         a.save;
}

void Merge(Actions& into, const Actions& from) {
  into.up |= from.up;
  into.down |= from.down;
  into.left |= from.left;
  into.right |= from.right;
  into.accept |= from.accept;
  into.back |= from.back;
  into.prev_page |= from.prev_page;
  into.next_page |= from.next_page;
  into.save |= from.save;
}

// Shared by every menu instance: the pages and what was changed this session.
struct SettingsState {
  // The pages as the menu lists them: all_pages without the rows whose shown_by cvar is off,
  // rebuilt each time the menu opens and when such a cvar changes in it.
  std::vector<SettingsPage> pages;
  std::vector<SettingsPage> all_pages;
  std::filesystem::path config_path;
  std::unordered_map<std::string, std::string> startup;  // cvar -> value at start-up
  std::unordered_map<std::string, std::string> stored;   // cvar -> value written this session
  // The open menu's changes, applied but not saved yet, and each changed cvar's value before.
  std::unordered_map<std::string, std::string> edits;
  std::unordered_map<std::string, std::string> before;
  bool trimmed = false;  // started by the launcher: graphics and start-up settings left out
};
SettingsState g_state;  // UI thread only
void ListPages();
bool CvarOn(const char* name);
// Whether each row with a shown_by cvar is listed, in all_pages' order.
std::vector<bool> ListedNow() {
  std::vector<bool> listed;
  for (const SettingsPage& page : g_state.all_pages) {
    for (const Setting& s : page.settings) {
      if (!s.shown_by.empty()) listed.push_back(CvarOn(s.shown_by.c_str()));
    }
  }
  return listed;
}
ControllerPicture g_picture;  // UI thread only

// What the menu was opened with: the keyboard (F4) or a controller's buttons. UI thread only.
bool g_opened_by_keyboard = false;
std::optional<DeviceId> g_opened_by_device;

// The kind of controller the controls page draws and names buttons for (the one last used in
// the menu). UI thread only.
input_pictures::PadKind g_pad_kind = input_pictures::PadKind::kXbox;
// One button entry of a *_buttons value: "back+start" or "hold_back".
struct ButtonEntry {
  std::vector<std::string> buttons;
  bool hold = false;
};

std::vector<ButtonEntry> ParseButtonEntries(const std::string& value) {
  std::vector<ButtonEntry> out;
  size_t start = 0;
  while (start <= value.size()) {
    const size_t comma = std::min(value.find(',', start), value.size());
    std::string token;
    for (char c : value.substr(start, comma - start)) {
      if (c != ' ') token.push_back(char(std::tolower(static_cast<unsigned char>(c))));
    }
    start = comma + 1;
    if (token.empty()) continue;
    ButtonEntry entry;
    if (token.rfind("hold_", 0) == 0) {
      entry.hold = true;
      token.erase(0, 5);
    }
    size_t from = 0;
    while (from <= token.size()) {
      const size_t plus = std::min(token.find('+', from), token.size());
      if (plus > from) entry.buttons.push_back(token.substr(from, plus - from));
      from = plus + 1;
    }
    if (!entry.buttons.empty()) out.push_back(std::move(entry));
  }
  return out;
}

std::string ButtonName(const std::string& button) {
  using input_pictures::PadKind;
  if (button == "guide") {
    switch (g_pad_kind) {
      case PadKind::kXbox: return Tr("Xbox button", "Xbox-Taste");
      case PadKind::kPlayStation: return Tr("PS button", "PS-Taste");
      case PadKind::kNintendo: return Tr("Home button", "Home-Taste");
      case PadKind::kGeneric: return Tr("Guide button", "Guide-Taste");
    }
  }
  if (const char* name = input_pictures::PadButtonName(g_pad_kind, button, g_german)) return name;
  if (button == "up") return Tr("D-pad up", "Steuerkreuz hoch");
  if (button == "down") return Tr("D-pad down", "Steuerkreuz runter");
  if (button == "left") return Tr("D-pad left", "Steuerkreuz links");
  if (button == "right") return Tr("D-pad right", "Steuerkreuz rechts");
  std::string upper = button;
  for (char& c : upper) c = char(std::toupper(static_cast<unsigned char>(c)));
  return upper;
}

// "Back + Start", "hold Back" / "Back halten".
std::string EntryName(const ButtonEntry& entry) {
  std::string names;
  for (const std::string& button : entry.buttons) {
    names += (names.empty() ? "" : " + ") + ButtonName(button);
  }
  if (!entry.hold) return names;
  return g_german ? names + " halten" : texts::T("hold ") + names;
}

// The keyboard bind that does the same as a *_buttons setting (they are registered next to it).
const char* KeyboardBindOf(const std::string& cvar) {
  if (cvar == "portal_menu_open_buttons") return "bind_portal_menu";
  if (cvar == "portal_item_off_buttons") return "bind_portal_item_off";
  if (cvar == "player_menu_buttons") return "bind_player_menu";
  if (cvar == "settings_menu_buttons") return "bind_settings_menu";
  if (cvar == "portal_quick_swap_buttons") return "bind_portal_quick_swap";
  if (cvar == "photo_mode_buttons") return "bind_photo_mode";
  return nullptr;
}

// "Semicolon,Space" -> {"Semicolon", "Space"}.
std::vector<std::string> SplitKeys(const std::string& value) {
  std::vector<std::string> keys;
  size_t start = 0;
  while (start <= value.size()) {
    const size_t comma = std::min(value.find(',', start), value.size());
    std::string key;
    for (char c : value.substr(start, comma - start)) {
      if (c != ' ') key.push_back(c);
    }
    if (!key.empty()) keys.push_back(std::move(key));
    start = comma + 1;
  }
  return keys;
}

// The keyboard's controller emulation (the SDK's keybind_* settings, mnk_mode) and the button
// each one stands for, as printed on the key.
struct GameKey {
  const char* cvar;
  const char* en;
  const char* de;
};
constexpr GameKey kGameKeys[] = {
    {"keybind_a", "A", "A"},
    {"keybind_b", "B", "B"},
    {"keybind_x", "X", "X"},
    {"keybind_y", "Y", "Y"},
    {"keybind_left_trigger", "LT", "LT"},
    {"keybind_right_trigger", "RT", "RT"},
    {"keybind_left_shoulder", "LB", "LB"},
    {"keybind_right_shoulder", "RB", "RB"},
    {"keybind_lstick_up", "Move", "Laufen"},
    {"keybind_lstick_down", "Move", "Laufen"},
    {"keybind_lstick_left", "Move", "Laufen"},
    {"keybind_lstick_right", "Move", "Laufen"},
    {"keybind_lstick_press", "L3", "L3"},
    {"keybind_rstick_up", "Camera", "Kamera"},
    {"keybind_rstick_down", "Camera", "Kamera"},
    {"keybind_rstick_left", "Camera", "Kamera"},
    {"keybind_rstick_right", "Camera", "Kamera"},
    {"keybind_rstick_press", "R3", "R3"},
    {"keybind_dpad_up", "D-pad", "Kreuz"},
    {"keybind_dpad_down", "D-pad", "Kreuz"},
    {"keybind_dpad_left", "D-pad", "Kreuz"},
    {"keybind_dpad_right", "D-pad", "Kreuz"},
    {"keybind_back", "Back", "Back"},
    {"keybind_start", "Start", "Start"},
    {"keybind_guide", "Guide", "Guide"},
};
constexpr ImU32 kGameKeyColour = IM_COL32(178, 188, 224, 255);

// The "Tastatur" page (SwapForceRecomp #63 part 2): a row per button of the keyboard's controller
// emulation, its key changeable (Setting::key_bind). Added to the in-game menu only; the launcher
// shows the controller pages of the game's card.
struct KeyRow {
  const char* cvar;
  const char* en;
  const char* de;
};
constexpr KeyRow kKeyRows[] = {
    {"keybind_a", "A button", "A-Taste"},
    {"keybind_b", "B button", "B-Taste"},
    {"keybind_x", "X button", "X-Taste"},
    {"keybind_y", "Y button", "Y-Taste"},
    {"keybind_lstick_up", "Move up", "Laufen: hoch"},
    {"keybind_lstick_down", "Move down", "Laufen: runter"},
    {"keybind_lstick_left", "Move left", "Laufen: links"},
    {"keybind_lstick_right", "Move right", "Laufen: rechts"},
    {"keybind_rstick_up", "Camera up", "Kamera: hoch"},
    {"keybind_rstick_down", "Camera down", "Kamera: runter"},
    {"keybind_rstick_left", "Camera left", "Kamera: links"},
    {"keybind_rstick_right", "Camera right", "Kamera: rechts"},
    {"keybind_left_trigger", "Left trigger (LT)", "Linker Trigger (LT)"},
    {"keybind_right_trigger", "Right trigger (RT)", "Rechter Trigger (RT)"},
    {"keybind_left_shoulder", "Left shoulder (LB)", "Linke Schultertaste (LB)"},
    {"keybind_right_shoulder", "Right shoulder (RB)", "Rechte Schultertaste (RB)"},
    {"keybind_lstick_press", "Left stick press (L3)", "Linken Stick dr\xC3\xBC" "cken (L3)"},
    {"keybind_rstick_press", "Right stick press (R3)", "Rechten Stick dr\xC3\xBC" "cken (R3)"},
    {"keybind_dpad_up", "D-pad up", "Steuerkreuz hoch"},
    {"keybind_dpad_down", "D-pad down", "Steuerkreuz runter"},
    {"keybind_dpad_left", "D-pad left", "Steuerkreuz links"},
    {"keybind_dpad_right", "D-pad right", "Steuerkreuz rechts"},
    {"keybind_back", "Back", "Back"},
    {"keybind_start", "Start", "Start"},
};

void EditSetting(const std::string& cvar, const std::string& value);  // below

std::map<std::string, std::string>& KeyDefaults() {
  static std::map<std::string, std::string> defaults;
  return defaults;
}

SettingsPage KeyboardPage() {
  SettingsPage page{"Keyboard", "Tastatur", {}};
  for (const KeyRow& row : kKeyRows) {
    if (!rex::cvar::GetFlagInfo(row.cvar)) continue;
    Setting s;
    s.cvar = row.cvar;
    s.en = row.en;
    s.de = row.de;
    s.help_en = "The key for this controller button.\n"
                "Press A (or click), then the key you want.\n"
                "Esc: keeps the old one.\n"
                "Delete: puts the default back.\n"
                "\n"
                "Y saves.";
    s.help_de = "Die Taste f\xC3\xBCr diese Controller-Taste.\n"
                "A (oder ein Klick), dann die gew\xC3\xBC" "nschte Taste dr\xC3\xBC" "cken.\n"
                "Esc: l\xC3\xA4sst die alte.\n"
                "Entf: holt die Standardtaste zur\xC3\xBC" "ck.\n"
                "\n"
                "Y speichert.";
    s.key_bind = true;
    s.enabled_by = "mnk_mode";  // greyed while the keyboard doesn't play
    page.settings.push_back(std::move(s));
  }
  if (page.settings.empty()) return page;
  // Every key back to its default at once (SwapForceRecomp #66), saved with Y like a single one.
  Setting reset;
  reset.en = "Reset all keys";
  reset.de = "Alle Tasten zur\xC3\xBC" "cksetzen";
  reset.help_en = "Puts every key on this page back to its default. Y saves, B leaves them as they were.";
  reset.help_de = "Setzt alle Tasten dieser Seite auf den Standard zur\xC3\xBC" "ck. Y speichert, B l\xC3\xA4sst "
                  "sie, wie sie waren.";
  reset.keep_open = true;
  reset.action = [] {
    for (const KeyRow& row : kKeyRows) {
      if (rex::cvar::GetFlagInfo(row.cvar)) EditSetting(row.cvar, KeyDefault(row.cvar));
    }
  };
  page.settings.push_back(std::move(reset));
  return page;
}

// The controller page: what each button does in the game (pad_map_*, portal_menu_input.cpp;
// SwapForceRecomp #71, e.g. a shoulder button for the ability on B).
struct PadRow {
  const char* cvar;
  const char* en;
  const char* de;
};
constexpr PadRow kPadRows[] = {
    {"pad_map_a", "A button", "A-Taste"},
    {"pad_map_b", "B button", "B-Taste"},
    {"pad_map_x", "X button", "X-Taste"},
    {"pad_map_y", "Y button", "Y-Taste"},
    {"pad_map_lb", "Left shoulder (LB)", "Linke Schultertaste (LB)"},
    {"pad_map_rb", "Right shoulder (RB)", "Rechte Schultertaste (RB)"},
    {"pad_map_lt", "Left trigger (LT)", "Linker Trigger (LT)"},
    {"pad_map_rt", "Right trigger (RT)", "Rechter Trigger (RT)"},
    {"pad_map_ls", "Left stick press (L3)", "Linken Stick dr\xC3\xBC" "cken (L3)"},
    {"pad_map_rs", "Right stick press (R3)", "Rechten Stick dr\xC3\xBC" "cken (R3)"},
};

SettingsPage ControllerPage() {
  SettingsPage page{"Controller", "Controller", {}};
  // The buttons of a Nintendo controller by their labels (Core of Light #95): first, before the single buttons'
  // jobs, which then go by the labels too.
  if (rex::cvar::GetFlagInfo("pad_layout")) {
    Setting s;
    s.cvar = "pad_layout";
    s.en = "Button layout";
    s.de = "Tastenbelegung";
    s.help_en = "Xbox: buttons by position, the bottom one confirms (as on an Xbox controller).\n"
                "Nintendo: on a Nintendo controller, buttons by their labels: the right one (A) confirms, the "
                "bottom one (B) goes back, in the game and in these menus. Other controllers stay as they are.\n"
                "The Nintendo button icons follow when the game starts again.";
    s.help_de = "Xbox: die Tasten nach ihrer Lage, die untere best\xC3\xA4tigt (wie auf einem Xbox-Controller).\n"
                "Nintendo: auf einem Nintendo-Controller die Tasten nach ihrer Beschriftung: Die rechte (A) "
                "best\xC3\xA4tigt, die untere (B) geht zur\xC3\xBC" "ck, im Spiel und in diesen Men\xC3\xBCs. Andere "
                "Controller bleiben, wie sie sind.\n"
                "Die Nintendo-Symbole folgen beim n\xC3\xA4" "chsten Spielstart.";
    s.options = {{"xbox", "Xbox", "Xbox"}, {"nintendo", "Nintendo", "Nintendo"}};
    page.settings.push_back(std::move(s));
  }
  for (const PadRow& row : kPadRows) {
    if (!rex::cvar::GetFlagInfo(row.cvar)) continue;
    Setting s;
    s.cvar = row.cvar;
    s.en = row.en;
    s.de = row.de;
    s.help_en = "What this button does in the game.\n"
                "Normal: its own job.\n"
                "Another button: that button's job, e.g. RB on B for the ability; B keeps its own.\n"
                "Nothing: the button does nothing.";
    s.help_de = "Was diese Taste im Spiel macht.\n"
                "Normal: ihre eigene Aufgabe.\n"
                "Eine andere Taste: deren Aufgabe, z. B. RB auf B f\xC3\xBCr die F\xC3\xA4higkeit; B beh\xC3\xA4lt "
                "seine eigene.\n"
                "Nichts: Die Taste macht nichts.";
    s.options = {{"", "Normal", "Normal"}, {"a", "A", "A"}, {"b", "B", "B"},
                 {"x", "X", "X"}, {"y", "Y", "Y"}, {"lb", "LB", "LB"}, {"rb", "RB", "RB"},
                 {"lt", "LT", "LT"}, {"rt", "RT", "RT"}, {"ls", "L3", "L3"}, {"rs", "R3", "R3"},
                 {"off", "Nothing", "Nichts"}};
    page.settings.push_back(std::move(s));
  }
  // How strongly each player's controller vibrates, felt at once when changed (SwapForceRecomp #73).
  for (int player = 1; player <= 2; ++player) {
    const std::string cvar = "pad_rumble_p" + std::to_string(player);
    if (!rex::cvar::GetFlagInfo(cvar)) continue;
    Setting s;
    s.cvar = cvar;
    s.en = "Vibration, player " + std::to_string(player);
    s.de = "Vibration, Spieler " + std::to_string(player);
    s.help_en = "How strongly this player's controller vibrates.\n"
                "\n"
                "It buzzes briefly at each change, so you feel the new strength.";
    s.help_de = "Wie stark der Controller dieses Spielers vibriert.\n"
                "\n"
                "Bei jeder \xC3\x84nderung vibriert er kurz, so sp\xC3\xBCrst du die neue St\xC3\xA4rke.";
    for (int p = 0; p <= 100; p += 10) {
      const std::string label = p == 0 ? std::string("Aus") : std::to_string(p) + " %";
      s.options.push_back({std::to_string(p), p == 0 ? std::string("Off") : std::to_string(p) + " %", label});
    }
    page.settings.push_back(std::move(s));
  }
  // Playing with another window or screen in front (Core of Light #111).
  if (rex::cvar::GetFlagInfo("controller_in_background")) {
    Setting s;
    s.cvar = "controller_in_background";
    s.en = "Controller in the background";
    s.de = "Controller im Hintergrund";
    s.help_en = "The controller keeps working while another window or screen is in front of the game.\n"
                "The keyboard only works with the game in front.";
    s.help_de = "Der Controller funktioniert weiter, w\xC3\xA4hrend ein anderes Fenster oder ein anderer "
                "Bildschirm vor dem Spiel ist.\n"
                "Die Tastatur geht nur, wenn das Spiel vorne ist.";
    page.settings.push_back(std::move(s));
  }
  return page;
}

// A key that prints a character, named as this PC's keyboard prints it: the settings keep the SDK's
// names, which go by the key's place on a US keyboard, so on a German one the key printed "\xC3\x96" was
// shown as "Semicolon" (the owner, SwapForceRecomp #66). The US layout gives the key's scan code,
// Windows' active layout its name. Empty for other keys (Space, F1, ...), which keep their names.
std::string LayoutKeyName(const std::string& sdk_name) {
  const uint16_t vk = uint16_t(rex::ui::ParseVirtualKey(sdk_name));
  const bool printable = (vk >= '0' && vk <= '9') || (vk >= 'A' && vk <= 'Z') || (vk >= 0xBA && vk <= 0xC0) ||
                         (vk >= 0xDB && vk <= 0xDF) || vk == 0xE2;
  if (!printable) return {};
#ifdef _WIN32
  static HKL us = LoadKeyboardLayoutW(L"00000409", KLF_NOTELLSHELL);
  const UINT scan = MapVirtualKeyExW(vk, MAPVK_VK_TO_VSC, us ? us : GetKeyboardLayout(0));
  wchar_t text[32] = {};
  const int length = scan ? GetKeyNameTextW(LONG(scan) << 16, text, 32) : 0;
  if (length <= 0) return {};
  if (length == 1) CharUpperBuffW(text, 1);  // a letter as printed on the key: a capital
  char utf8[96] = {};
  const int n = WideCharToMultiByte(CP_UTF8, 0, text, -1, utf8, sizeof(utf8), nullptr, nullptr);
  return n > 1 ? std::string(utf8) : std::string();
#else
  if ((SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) == 0) return {};
  SDL_Scancode sc = SDL_SCANCODE_UNKNOWN;
  if (vk == '0') sc = SDL_SCANCODE_0;
  else if (vk >= '1' && vk <= '9') sc = static_cast<SDL_Scancode>(SDL_SCANCODE_1 + (vk - '1'));
  else if (vk >= 'A' && vk <= 'Z') sc = static_cast<SDL_Scancode>(SDL_SCANCODE_A + (vk - 'A'));
  else if (vk == 0xBA) sc = SDL_SCANCODE_SEMICOLON;
  else if (vk == 0xBB) sc = SDL_SCANCODE_EQUALS;
  else if (vk == 0xBC) sc = SDL_SCANCODE_COMMA;
  else if (vk == 0xBD) sc = SDL_SCANCODE_MINUS;
  else if (vk == 0xBE) sc = SDL_SCANCODE_PERIOD;
  else if (vk == 0xBF) sc = SDL_SCANCODE_SLASH;
  else if (vk == 0xC0) sc = SDL_SCANCODE_GRAVE;
  else if (vk == 0xDB) sc = SDL_SCANCODE_LEFTBRACKET;
  else if (vk == 0xDC) sc = SDL_SCANCODE_BACKSLASH;
  else if (vk == 0xDD) sc = SDL_SCANCODE_RIGHTBRACKET;
  else if (vk == 0xDE) sc = SDL_SCANCODE_APOSTROPHE;
  else if (vk == 0xE2) sc = SDL_SCANCODE_NONUSBACKSLASH;
  if (sc == SDL_SCANCODE_UNKNOWN) return {};
  const SDL_Keycode key = SDL_GetKeyFromScancode(sc, SDL_KMOD_NONE, false);
  const char* name = key ? SDL_GetKeyName(key) : "";
  if (name == nullptr || *name == '\0') return {};
  std::string out(name);
  if (out.size() == 1 && out[0] >= 'a' && out[0] <= 'z') {
    out[0] = static_cast<char>(out[0] - ('a' - 'A'));
  }
  return out;
#endif
}

// One key as shown.
std::string KeyLabel(const std::string& key) {
  if (const std::string printed = LayoutKeyName(key); !printed.empty()) return printed;
  if (key == "Space") return Tr("Space", "Leertaste");
  if (key == "Return") return "Enter";
  if (key == "Escape") return "Esc";
  if (key == "Backspace" || key == "Back") return Tr("Backspace", "R\xC3\xBC" "cktaste");
  if (key == "Delete") return Tr("Delete", "Entf");
  if (key == "Up") return Tr("Up", "Pfeil hoch");
  if (key == "Down") return Tr("Down", "Pfeil runter");
  if (key == "Left") return Tr("Left", "Pfeil links");
  if (key == "Right") return Tr("Right", "Pfeil rechts");
  if (key == "Control") return Tr("Ctrl", "Strg");
  if (key == "Shift") return Tr("Shift", "Umschalt");
  // Mouse buttons (the SDK's bind names, keybind_x "L,LMB" since 2026-12-15).
  if (key == "LMB") return Tr("Left click", "Linksklick");
  if (key == "RMB") return Tr("Right click", "Rechtsklick");
  if (key == "MMB") return Tr("Middle click", "Mittelklick");
  return key;
}

// A key setting's value as shown: "Semicolon,Space" -> "\xC3\x96 / Leertaste" on a German keyboard,
// "Shift+Up" -> "Umschalt+Pfeil hoch".
std::string KeysLabel(const std::string& value) {
  std::string out;
  for (const std::string& key : SplitKeys(value)) {
    std::string name;
    size_t start = 0;
    for (size_t plus; (plus = key.find('+', start)) != std::string::npos; start = plus + 1) {
      name += KeyLabel(key.substr(start, plus - start)) + "+";
    }
    name += KeyLabel(key.substr(start));
    out += (out.empty() ? "" : " / ") + name;
  }
  return out.empty() ? std::string(Tr("none", "keine")) : out;
}

// The SDK's key for an ImGui key (as its own settings overlay maps them), or kNone.
rex::ui::VirtualKey VirtualKeyOf(ImGuiKey key) {
  using VK = rex::ui::VirtualKey;
  if (key >= ImGuiKey_A && key <= ImGuiKey_Z) return VK(uint16_t(VK::kA) + (key - ImGuiKey_A));
  if (key >= ImGuiKey_0 && key <= ImGuiKey_9) return VK(uint16_t(VK::k0) + (key - ImGuiKey_0));
  if (key >= ImGuiKey_F1 && key <= ImGuiKey_F24) return VK(uint16_t(VK::kF1) + (key - ImGuiKey_F1));
  if (key >= ImGuiKey_Keypad0 && key <= ImGuiKey_Keypad9) {
    return VK(uint16_t(VK::kNumpad0) + (key - ImGuiKey_Keypad0));
  }
  switch (key) {
    case ImGuiKey_Space: return VK::kSpace;
    case ImGuiKey_Enter: case ImGuiKey_KeypadEnter: return VK::kReturn;
    case ImGuiKey_Tab: return VK::kTab;
    case ImGuiKey_Backspace: return VK::kBack;
    case ImGuiKey_Insert: return VK::kInsert;
    case ImGuiKey_Home: return VK::kHome;
    case ImGuiKey_End: return VK::kEnd;
    case ImGuiKey_PageUp: return VK::kPrior;
    case ImGuiKey_PageDown: return VK::kNext;
    case ImGuiKey_LeftArrow: return VK::kLeft;
    case ImGuiKey_RightArrow: return VK::kRight;
    case ImGuiKey_UpArrow: return VK::kUp;
    case ImGuiKey_DownArrow: return VK::kDown;
    case ImGuiKey_LeftShift: case ImGuiKey_RightShift: return VK::kShift;
    case ImGuiKey_LeftCtrl: case ImGuiKey_RightCtrl: return VK::kControl;
    case ImGuiKey_LeftAlt: case ImGuiKey_RightAlt: return VK::kMenu;
    case ImGuiKey_CapsLock: return VK::kCapital;
    case ImGuiKey_GraveAccent: return VK::kOem3;
    case ImGuiKey_Minus: return VK::kOemMinus;
    case ImGuiKey_Equal: return VK::kOemPlus;
    case ImGuiKey_LeftBracket: return VK::kOem4;
    case ImGuiKey_RightBracket: return VK::kOem6;
    case ImGuiKey_Backslash: return VK::kOem5;
    case ImGuiKey_Semicolon: return VK::kOem1;
    case ImGuiKey_Apostrophe: return VK::kOem7;
    case ImGuiKey_Comma: return VK::kOemComma;
    case ImGuiKey_Period: return VK::kOemPeriod;
    case ImGuiKey_Slash: return VK::kOem2;
    case ImGuiKey_KeypadAdd: return VK::kAdd;
    case ImGuiKey_KeypadSubtract: return VK::kSubtract;
    case ImGuiKey_KeypadMultiply: return VK::kMultiply;
    case ImGuiKey_KeypadDivide: return VK::kDivide;
    case ImGuiKey_MouseLeft: return VK::kLButton;
    case ImGuiKey_MouseRight: return VK::kRButton;
    case ImGuiKey_MouseMiddle: return VK::kMButton;
    default: return VK::kNone;
  }
}

// One colour per button setting (or entry) on the controls page's pictures: as many as a page has of them (seven with
// Gather players), each readable on the white controller and on the dark blue.
constexpr ImU32 kColours[] = {IM_COL32(244, 196, 84, 255), IM_COL32(90, 200, 255, 255),
                              IM_COL32(120, 220, 130, 255), IM_COL32(240, 120, 200, 255),
                              IM_COL32(232, 84, 66, 255), IM_COL32(150, 116, 255, 255),
                              IM_COL32(20, 160, 150, 255), IM_COL32(176, 124, 80, 255)};
constexpr ImU32 kNoButtonColour = IM_COL32(112, 124, 160, 255);  // a function that is off: nothing on the picture

// The new look's sizes (1080p units): the explanation's letters; the smallest ones for it, the choices, the notes and the
// lines beside the pictures (a text that doesn't fit gets more room or fewer words instead); the list's row and heading.
constexpr float kHelpSize = 21, kSmallest = 19, kRowHeight = 58, kHeadingHeight = 44;
float SmallText() { return S(NewLook() ? kSmallest : 18); }

bool CvarOn(const char* name) {
  const std::string v = rex::cvar::GetFlagByName(name);
  return v == "true" || v == "1";
}

const std::vector<SettingOption>& BoolOptions() {
  static const std::vector<SettingOption> options = {{"false", "Off", "Aus"}, {"true", "On", "An"}};
  return options;
}

// A button row without a setting of its own: shows the page's button settings together.
bool IsOverview(const Setting& s) { return s.buttons && s.cvar.empty() && !s.action; }

const std::vector<SettingOption>& OptionsOf(const Setting& s) {
  static const std::vector<SettingOption> kNone;
  if (IsOverview(s) || s.key_bind) return kNone;
  return s.options.empty() && !s.action ? BoolOptions() : s.options;
}

bool SameValue(const std::string& a, const std::string& b) {
  if (a == b) return true;
  char* end_a = nullptr;
  char* end_b = nullptr;
  const double x = std::strtod(a.c_str(), &end_a);
  const double y = std::strtod(b.c_str(), &end_b);
  return !a.empty() && !b.empty() && *end_a == 0 && *end_b == 0 && x == y;
}

// The value as saved: written this session, else the running one.
std::string SavedValue(const std::string& cvar) {
  if (auto it = g_state.stored.find(cvar); it != g_state.stored.end()) return it->second;
  return rex::cvar::GetFlagByName(cvar);
}

// A changed value: applied now (where the setting allows it), saved only with Y.
void EditSetting(const std::string& cvar, const std::string& value) {
  if (!g_state.before.contains(cvar)) g_state.before[cvar] = SavedValue(cvar);
  if (StoreSetting({}, cvar, value)) g_state.edits[cvar] = value;
}

// The value the menu shows: an unsaved change first.
std::string ValueOf(const std::string& cvar) {
  if (auto it = g_state.edits.find(cvar); it != g_state.edits.end()) return it->second;
  return SavedValue(cvar);
}

std::string CurrentValue(const Setting& s) {
  if (s.current) return s.current();
  return ValueOf(s.cvar);
}

bool HasUnsaved() {
  for (const auto& [cvar, value] : g_state.edits) {
    auto before = g_state.before.find(cvar);
    if (before == g_state.before.end() || !SameValue(value, before->second)) return true;
  }
  return false;
}

int IndexOf(const Setting& s) {
  const std::string value = CurrentValue(s);
  const auto& options = OptionsOf(s);
  for (size_t i = 0; i < options.size(); ++i) {
    if (SameValue(options[i].value, value)) return int(i);
  }
  return -1;
}

std::atomic<bool> g_settings_open{false};

portal::PixelSize GameScreenSize();

bool ApplyLater(const Setting& s) {
  if (s.restart) return true;
  if (s.cvar.empty()) return false;
  const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(s.cvar);
  return info && info->lifecycle != rex::cvar::Lifecycle::kHotReload;
}

// Changed this session (saved or not) and only applied at the next start.
bool Pending(const Setting& s) {
  if (!ApplyLater(s) || s.cvar.empty()) return false;
  auto startup = g_state.startup.find(s.cvar);
  return startup != g_state.startup.end() && !SameValue(ValueOf(s.cvar), startup->second);
}

class SettingsMenuDialog final : public rex::ui::ImGuiDialog {
 public:
  // `wait_for_menu`: another menu was asked to close (CloseOpenMenu); come up once it has.
  SettingsMenuDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done,
                     rex::ui::WindowedAppContext* app_context, bool wait_for_menu)
      : ImGuiDialog(drawer),
        on_done_(std::move(on_done)),
        app_context_(app_context),
        waiting_for_menu_(wait_for_menu) {
    g_german = menu_draw::GermanText();
    if (!waiting_for_menu_) Start();
  }

  ~SettingsMenuDialog() override {
    if (!done_ && !waiting_for_menu_) menu_input::SetMenuOpen(false);
    g_settings_open = false;
  }

  void Close() {
    if (done_) return;
    done_ = true;
    if (!waiting_for_menu_) {
      menu_input::SetMenuOpen(false);
      REXLOG_INFO("Settings menu: closed");
    }
    g_settings_open = false;
    ApplyPortalMode();
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    if (waiting_for_menu_) {
      // The portal menu takes a moment to put the figure back; give up if it doesn't close.
      if (menu_input::MenuOpen()) {
        if (Clock::now() - created_ > std::chrono::seconds(3)) Close();
        return;
      }
      waiting_for_menu_ = false;
      Start();
    }
    SetScale(io.DisplaySize.y / 1080.0f);
    click_taken_ = !listen_cvar_.empty();
    if (!listen_cvar_.empty()) {
      ListenForKey();
    } else {
      HandleInput(ReadActions());
    }
    if (done_) return;
    ListAgain();

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##settings_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    // In the new look the tabs stand where the title is, the word for the menu at the right, as the portal menu's player.
    const bool classic = !NewLook();
    const char* title = Tr("Settings", "Einstellungen");
    const MenuPage page = DrawMenuPage(dl, W, H, classic ? title : "", W);
    float top = page.a.y;
    if (classic) {
      DrawTabs(dl, page.a, page.b.x);
      top += S(68);
    } else {
      DrawWordTabs(dl, page, title);
    }
    const float list_right = page.a.x + (page.b.x - page.a.x) * 0.60f;
    if (!classic && list_right - page.a.x < S(700)) {
      // A narrow window has no room for a name, its value and the explanation in one line: that goes under the list. It
      // gets the height the page's longest text needs, so the list stays as it is from row to row; the list keeps a
      // heading and three rows, and only a text that is too long for that in the smallest letters takes more.
      const float whole = page.b.y - top, width = page.b.x - page.a.x;
      const auto leaving = [&](int rows) { return whole - S(kHeadingHeight + kRowHeight * float(rows) + 13); };
      float info = whole * 0.52f;
      if (const SettingsPage* shown = Page()) {
        for (const Setting& s : shown->settings) {
          info = std::max(info, std::min(InfoHeight(s, width, S(kHelpSize)), leaving(3)));
        }
      }
      if (const Setting* s = Selected()) {
        info = std::max(info, std::min(InfoHeight(*s, width, S(kSmallest)), leaving(1)));
      }
      const float split = page.b.y - info;
      DrawRows(dl, {page.a.x, top}, {page.b.x - S(20), split - S(12)});
      DrawInfo(dl, {page.a.x, split}, page.b);
    } else {
      DrawRows(dl, {page.a.x, top}, {list_right, page.b.y});
      DrawInfo(dl, {list_right + S(classic ? 30 : 46), top}, page.b);
    }
    DrawFooter(dl, page);
    if (confirm_) DrawConfirm(dl, {0, 0}, {W, H});
    if (ask_) DrawAsk(dl, {0, 0}, {W, H});
    FadeVertices(dl, first_vertex,
                 std::chrono::duration<float>(Clock::now() - open_time_).count() / 0.15f);
    ImGui::End();
  }

 private:
  // A setting other rows are listed by has changed (Show cheats): they come or go now, the choice stays on its row.
  void ListAgain() {
    if (ask_ || !listen_cvar_.empty()) return;
    std::vector<bool> listed = ListedNow();
    if (listed == listed_) return;
    listed_ = std::move(listed);
    const SettingsPage* const page = Page();
    const Setting* const chosen = Selected();
    const std::string title = page ? page->en : std::string();
    const std::string cvar = chosen ? chosen->cvar : std::string(), name = chosen ? chosen->en : std::string();
    ListPages();
    for (size_t p = 0; p < g_state.pages.size(); ++p) {
      if (g_state.pages[p].en != title) continue;
      page_ = p;
      const std::vector<Setting>& rows = g_state.pages[p].settings;
      for (size_t r = 0; r < rows.size(); ++r) {
        if (rows[r].cvar == cvar && rows[r].en == name) row_ = r;
      }
    }
    if (const SettingsPage* now = Page()) row_ = std::min(row_, now->settings.size() - 1);
    followed_row_ = SIZE_MAX;
  }

  const SettingsPage* Page() const {
    if (g_state.pages.empty()) return nullptr;
    return &g_state.pages[std::min(page_, g_state.pages.size() - 1)];
  }

  const Setting* Selected() const {
    const SettingsPage* page = Page();
    if (!page || page->settings.empty()) return nullptr;
    return &page->settings[std::min(row_, page->settings.size() - 1)];
  }

  Actions ReadActions() {
    Actions actions;
    bool released = true;
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (!device.pollable || device.guest) continue;  // the co-op guest steers none of the host's screens
      const auto pad = menu_input::ReadPad(device.id);
      if (!pad) continue;
      released = released && PadReader::Released(*pad);
      const Actions read = pads_[uint64_t(device.id)].Read(*pad);
      if (waiting_for_release_) continue;
      Merge(actions, read);
      // The controls page shows the device that was used last; the hints follow it.
      if (Any(read)) {
        UseDevice(device);
        menu_draw::UseKeyboardHints(device.keyboard);
      }
    }
    if (waiting_for_release_) {
      if (released && !ImGui::IsKeyDown(ImGuiKey_F4)) waiting_for_release_ = false;
      return {};
    }
    const Actions keys = ReadKeyboard();
    if (Any(keys)) {
      keyboard_view_ = true;
      menu_draw::UseKeyboardHints(true);
    }
    Merge(actions, keys);
    if (ImGui::IsKeyPressed(ImGuiKey_F4, false)) actions.back = true;
    return actions;
  }

  void UseDevice(const menu_input::ConnectedDevice& device) {
    keyboard_view_ = device.keyboard;
    if (!device.keyboard) g_pad_kind = input_pictures::PadKindOf(device.name);
  }

  void Start() {
    g_settings_open = true;
    screen_ = GameScreenSize();
    g_state.edits.clear();
    g_state.before.clear();
    // Start with the picture of what opened the menu.
    keyboard_view_ = g_opened_by_keyboard;
    g_pad_kind = input_pictures::PadKind::kXbox;
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (g_opened_by_device && device.id == *g_opened_by_device) UseDevice(device);
    }
    menu_draw::UseKeyboardHints(keyboard_view_, true);
    menu_input::SetMenuOpen(true);
    open_time_ = Clock::now();
    REXLOG_INFO("Settings menu: opened");
  }

  // Back, F4, Start: leaves at once, or asks first when there are unsaved changes.
  void RequestClose() {
    if (HasUnsaved()) {
      confirm_ = true;
      confirm_choice_ = 0;
      return;
    }
    Leave();
  }

  // Closes and then runs the action that was waiting for it, if any.
  void Leave() {
    confirm_ = false;
    std::function<void()> action = std::move(pending_action_);
    pending_action_ = nullptr;
    Close();
    if (action && app_context_) app_context_->CallInUIThreadDeferred(std::move(action));
  }

  // Writes the changes into the settings file.
  void Save() {
    bool wrote = false;
    for (const auto& [cvar, value] : g_state.edits) {
      auto before = g_state.before.find(cvar);
      if (before != g_state.before.end() && SameValue(value, before->second)) continue;
      if (StoreSetting(g_state.config_path, cvar, value)) {
        // A problem that began with a changed setting is in the report then (SessionSummary's last events).
        REXLOG_INFO("Settings menu: {} {} -> {}", cvar,
                    before != g_state.before.end() ? SettingForLog(cvar, before->second) : std::string("?"),
                    SettingForLog(cvar, value));
        g_state.stored[cvar] = value;
        wrote = true;
      }
    }
    g_state.edits.clear();
    g_state.before.clear();
    if (wrote) {
      saved_at_ = Clock::now();
      REXLOG_INFO("Settings menu: changes saved");
    }
  }

  // Puts the values from before the changes back.
  void Discard() {
    for (const auto& [cvar, value] : g_state.before) StoreSetting({}, cvar, value);
    g_state.edits.clear();
    g_state.before.clear();
    REXLOG_INFO("Settings menu: changes discarded");
  }

  // 0 save, 1 don't save, 2 back to the menu.
  void ChooseConfirm(int choice) {
    if (choice == 0) {
      Save();
      Leave();
    } else if (choice == 1) {
      Discard();
      Leave();
    } else {
      confirm_ = false;
      pending_action_ = nullptr;
    }
  }

  void HandleInput(const Actions& a) {
    // An action row's question: yes runs it (after the unsaved-changes question, if any).
    if (ask_) {
      if (a.up || a.down || a.left || a.right) ask_choice_ = 1 - ask_choice_;
      if (a.back) ask_ = false;
      else if (a.accept) ChooseAsk(ask_choice_);
      return;
    }
    if (confirm_) {
      if (a.up || a.left) confirm_choice_ = (confirm_choice_ + 2) % 3;
      if (a.down || a.right) confirm_choice_ = (confirm_choice_ + 1) % 3;
      if (a.back) ChooseConfirm(2);
      else if (a.save) ChooseConfirm(0);
      else if (a.accept) ChooseConfirm(confirm_choice_);
      return;
    }
    if (a.save) {
      Save();
      return;
    }
    if (a.back) {
      RequestClose();
      return;
    }
    const size_t pages = g_state.pages.size();
    if (!pages) return;
    if (a.prev_page || a.next_page) {
      page_ = (page_ + pages + (a.next_page ? 1 : -1)) % pages;
      row_ = scroll_ = 0;
      followed_row_ = SIZE_MAX;  // follow the choice again
    }
    const SettingsPage* page = Page();
    const size_t rows = page ? page->settings.size() : 0;
    if (!rows) return;
    if (a.up) row_ = (row_ + rows - 1) % rows;
    if (a.down) row_ = (row_ + 1) % rows;
    const Setting& s = page->settings[std::min(row_, rows - 1)];
    if (s.action) {
      if (a.accept) RunAction(s);
      return;
    }
    if (!Enabled(s)) return;  // greyed: its enabled_by setting is off
    if (s.key_bind) {
      if (a.accept || a.left || a.right) Listen(s.cvar);
      return;
    }
    if (a.left) Change(s, -1);
    if (a.right || a.accept) Change(s, +1);
  }

  // A key row waits for its key: the first key pressed becomes the bind; Esc (or a controller's B)
  // keeps the old one, Delete puts the default back.
  // A left click for this menu. While a key row waits the click is that row's, and it must not press what is under it too.
  bool Clicked() const { return !click_taken_ && ImGui::IsMouseClicked(0); }

  void ListenForKey() {
    const Actions a = ReadActions();
    for (int k = ImGuiKey_NamedKey_BEGIN; k < ImGuiKey_NamedKey_END; ++k) {
      const ImGuiKey key = ImGuiKey(k);
      if (!ImGui::IsKeyPressed(key, false)) continue;
      if (key == ImGuiKey_Escape) {
        listen_cvar_.clear();
        return;
      }
      if (key == ImGuiKey_Delete) {
        const std::string standard = KeyDefault(listen_cvar_);
        for (const std::string& name : portal::key_binds::Split(standard)) {
          if (portal::key_binds::IsClick(name)) TakeClickFromOthers(name);
        }
        EditSetting(listen_cvar_, standard);
        listen_cvar_.clear();
        return;
      }
      const std::string name = rex::ui::VirtualKeyToString(VirtualKeyOf(key));
      if (name.empty()) continue;  // a controller's, or one the SDK can't bind
      if (portal::key_binds::IsClick(name)) {
        // The second half of a double click on the row isn't meant as its key.
        if (Clock::now() - listen_since_ < std::chrono::milliseconds(400)) continue;
        TakeClickFromOthers(name);
      }
      const std::string value = portal::key_binds::With(ValueOf(listen_cvar_), name);
      EditSetting(listen_cvar_, value);
      REXLOG_INFO("Settings menu: {} = {}", listen_cvar_, value);
      listen_cvar_.clear();
      return;
    }
    if (a.back) listen_cvar_.clear();
  }

  // A click only takes the place of a click, and one row has it: on two it would press both buttons.
  void TakeClickFromOthers(const std::string& click) {
    for (const KeyRow& row : kKeyRows) {
      if (listen_cvar_ == row.cvar || !rex::cvar::GetFlagInfo(row.cvar)) continue;
      const std::string before = ValueOf(row.cvar), after = portal::key_binds::Without(before, click);
      if (portal::key_binds::Split(before) != portal::key_binds::Split(after)) EditSetting(row.cvar, after);
    }
  }

  void Listen(const std::string& cvar) {
    listen_cvar_ = cvar;
    listen_since_ = Clock::now();
  }

  static setting_look::Look LookOf(const Setting& s) { return setting_look::LookOf(s.cvar, s.en); }

  // An action row that opens something; the others ask first and quit or restart, or change rows of this page.
  static bool Opens(const Setting& s) { return s.action && !s.keep_open && s.confirm_en.empty(); }

  static bool Enabled(const Setting& s) {
    return !s.launcher_only && (s.enabled_by.empty() || CvarOn(s.enabled_by.c_str()));
  }

  // The setting of any page with that cvar (for "only with ... on"), or null.
  static const Setting* FindSetting(const std::string& cvar) {
    for (const SettingsPage& page : g_state.pages) {
      for (const Setting& s : page.settings) {
        if (s.cvar == cvar) return &s;
      }
    }
    return nullptr;
  }

  void Change(const Setting& s, int delta) {
    const auto& options = OptionsOf(s);
    if (options.empty()) return;
    const int n = int(options.size());
    const int index = IndexOf(s);
    const int next = index < 0 ? std::max(0, delta - 1) % n : (index + delta + n) % n;  // from no value: the first, forward
    const std::string& value = options[size_t(next)].value;
    // Applied now (where the setting allows it) but saved only with Y.
    if (s.preset) {
      for (const auto& [cvar, v] : s.preset(value)) EditSetting(cvar, v);
    } else {
      EditSetting(s.cvar, value);
    }
    // The vibration strength: felt at once on that player's controller.
    if (s.cvar.rfind("pad_rumble_p", 0) == 0) {
      menu_input::RumbleTest(uint32_t(s.cvar.back() - '1'), std::atoi(value.c_str()));
    }
    // The volume: heard at once. The frame rate display: shown or hidden at once.
    if (s.cvar == "game_volume") ApplyGameVolume(std::atoi(value.c_str()));
    if (s.cvar == "show_fps") ToggleFpsWindow();
    // Controllers in the background: SDL takes the hint at once.
    if (s.cvar == "controller_in_background") menu_input::ApplyControllerBackground();
  }

  // Actions run with the menu closed, after this frame (one may open another overlay); unsaved
  // changes are asked about first.
  void RunAction(const Setting& s) {
    // Changes rows: runs here, the menu stays, Y saves them.
    if (s.keep_open) {
      s.action();
      return;
    }
    if (!s.confirm_en.empty()) {
      ask_ = true;
      ask_choice_ = 1;  // "No" first: A twice by mistake doesn't quit the game
      ask_en_ = s.confirm_en;
      ask_de_ = s.confirm_de;
      ask_action_ = s.action;
      return;
    }
    pending_action_ = s.action;
    RequestClose();
  }

  // 0 yes, 1 no.
  void ChooseAsk(int choice) {
    ask_ = false;
    if (choice != 0) return;
    pending_action_ = std::move(ask_action_);
    RequestClose();
  }

  // An action row's question: yes or no.
  void DrawAsk(ImDrawList* dl, ImVec2 p0, ImVec2 p1) {
    dl->AddRectFilled(p0, p1, Rgba(4, 6, 20, 170));
    const float w = std::min(S(760), p1.x - p0.x - S(40)), h = S(300);
    const ImVec2 c{(p0.x + p1.x) / 2, (p0.y + p1.y) / 2};
    const ImVec2 a{c.x - w / 2, c.y - h / 2}, b{c.x + w / 2, c.y + h / 2};
    NewLook() ? DrawWindow(dl, a, b) : DrawPanel(dl, a, b);
    OutlinedLabel(dl, TitleFont(), S(36), {a.x + S(36), a.y + S(28)}, kGold, Tr(ask_en_, ask_de_),
                  S(2));
    const char* options[2] = {Tr("Yes", "Ja"), Tr("No", "Nein")};
    float y = a.y + S(110);
    for (int i = 0; i < 2; ++i) {
      const ImVec2 r0{a.x + S(36), y}, r1{b.x - S(36), y + S(60)};
      if (ImGui::IsMouseHoveringRect(r0, r1)) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) ask_choice_ = i;
        if (Clicked()) {
          ChooseAsk(i);
          return;
        }
      }
      const bool active = i == ask_choice_;
      DrawListRow(dl, r0, r1, active);
      Label(dl, BoldFont(), S(23), {r0.x + S(22), r0.y + S(15)}, active ? kGold : kWhite,
            options[i]);
      y += S(72);
    }
  }

  // Unsaved changes when leaving: save, don't save, or back to the menu.
  void DrawConfirm(ImDrawList* dl, ImVec2 p0, ImVec2 p1) {
    dl->AddRectFilled(p0, p1, Rgba(4, 6, 20, 170));
    const float w = std::min(S(760), p1.x - p0.x - S(40)), h = S(420);
    const ImVec2 c{(p0.x + p1.x) / 2, (p0.y + p1.y) / 2};
    const ImVec2 a{c.x - w / 2, c.y - h / 2}, b{c.x + w / 2, c.y + h / 2};
    NewLook() ? DrawWindow(dl, a, b) : DrawPanel(dl, a, b);
    OutlinedLabel(dl, TitleFont(), S(36), {a.x + S(36), a.y + S(28)}, kGold,
                  Tr("Save changes?", "\xC3\x84nderungen speichern?"), S(2));
    Label(dl, BoldFont(), S(21), {a.x + S(36), a.y + S(88)}, kDim,
          Tr("You changed settings that are not saved yet.",
             "Du hast Einstellungen ge\xC3\xA4ndert, die noch nicht gespeichert sind."),
          w - S(72));
    const char* options[3] = {Tr("Save", "Speichern"), Tr("Don't save", "Nicht speichern"),
                              Tr("Back to the settings", "Zur\xC3\xBC" "ck zu den Einstellungen")};
    float y = a.y + S(150);
    for (int i = 0; i < 3; ++i) {
      const ImVec2 r0{a.x + S(36), y}, r1{b.x - S(36), y + S(60)};
      if (ImGui::IsMouseHoveringRect(r0, r1)) {
        const ImGuiIO& io = ImGui::GetIO();
        if (io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f) confirm_choice_ = i;
        if (Clicked()) {
          ChooseConfirm(i);
          return;
        }
      }
      const bool active = i == confirm_choice_;
      DrawListRow(dl, r0, r1, active);
      Label(dl, BoldFont(), S(23), {r0.x + S(22), r0.y + S(15)}, active ? kGold : kWhite,
            options[i]);
      y += S(72);
    }
  }

  // The pages' tabs (DrawTabRow: smaller, then scrolling when they don't fit; before, the ones past the edge were left
  // out, the chosen one too).
  void DrawTabs(ImDrawList* dl, ImVec2 a, float right) {
    std::vector<std::string> titles;
    titles.reserve(g_state.pages.size());
    for (const auto& page : g_state.pages) titles.emplace_back(Tr(page.en, page.de));
    if (const int t = DrawTabRow(dl, a, right, titles, page_, page_first_, !confirm_ && !ask_); t >= 0) {
      page_ = size_t(t);
      row_ = scroll_ = 0;
      followed_row_ = SIZE_MAX;  // follow the choice again
    }
  }

  // The new look: plain words between the two buttons that turn them.
  void DrawWordTabs(ImDrawList* dl, const MenuPage& page, const char* title) {
    std::vector<std::string> titles;
    titles.reserve(g_state.pages.size());
    for (const auto& p : g_state.pages) titles.emplace_back(Tr(p.en, p.de));
    const float ty = S(68), size = S(29), mid = ty + size * 0.85f;
    const ImU32 grey = Rgba(50, 74, 124);
    const float glyph = HintWidth("LB", "", false, "Q") - S(10);
    const ImVec2 ts = TextSize(BoldFont(), S(25), title);
    Hint(dl, {page.a.x, mid - S(15)}, "LB", grey, "", false, "Q");
    float end = 0;
    if (const int t = DrawPlainTabs(dl, {page.a.x + glyph, ty}, page.b.x - ts.x - S(60) - glyph, size, titles, page_,
                                    page_first_, !confirm_ && !ask_, &end);
        t >= 0) {
      page_ = size_t(t);
      row_ = scroll_ = 0;
      followed_row_ = SIZE_MAX;  // follow the choice again
    }
    Hint(dl, {end + S(26), mid - S(15)}, "RB", grey, "", false, "E");
    OutlinedLabel(dl, BoldFont(), S(25), {page.b.x - ts.x, CapCentredY(mid, S(25))}, kWhite, title, S(1.5f));
  }

  void DrawRows(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const bool classic = !NewLook();
    const SettingsPage* page = Page();
    if (!page) return;
    const float row_h = S(classic ? 64 : kRowHeight), gap = S(classic ? 8 : 0), heading_h = S(kHeadingHeight);
    // The headings (new look): how many the page has, and the one above a row.
    const auto look = [&](size_t i) { return LookOf(page->settings[i]); };
    const size_t count = page->settings.size();
    std::vector<float> heights(count, row_h + gap);
    for (size_t i = 0; !classic && i < count; ++i) {
      if (setting_look::HeadingAbove(i, count, look)) heights[i] += heading_h;
    }
    const float list_h = b.y - a.y + gap;
    // The chosen row stays in view when it changes, then the wheel and the ends (ScrollList).
    if (followed_row_ != row_) {
      followed_row_ = row_;
      scroll_ = std::max(std::min(scroll_, row_), setting_look::FirstShowing(heights, row_, list_h));
    }
    const size_t last_first = setting_look::FirstShowing(heights, count - 1, list_h);
    ScrollList(scroll_, followed_row_, wheel_, row_, 1, last_first + 1, !confirm_ && !ask_);
    const size_t visible = setting_look::RowsFitting(heights, scroll_, list_h);
    float next_y = a.y;
    for (size_t i = scroll_; i < page->settings.size() && i < scroll_ + visible; ++i) {
      const Setting& s = page->settings[i];
      const auto heading = classic ? setting_look::kNoHeading : setting_look::HeadingAbove(i, count, look);
      if (heading) {
        const setting_look::Heading& words = setting_look::kHeadings[heading];
        OutlinedLabel(dl, BoldFont(), S(20), {a.x + S(20), next_y + (i > scroll_ ? S(13) : S(4))}, Rgba(143, 182, 234),
                      Tr(words.en, words.de), S(1.2f));
        next_y += heading_h;
      }
      const ImVec2 r0{a.x, next_y}, r1{b.x, r0.y + row_h};
      next_y += row_h + gap;
      // The middle of what a row shows: the stone bar's inside sits a little above the bar's own middle.
      const float row_mid = r0.y + (classic ? row_h / 2 : S(27.5f));
      const bool active = i == row_;
      if (!confirm_ && !ask_ && ImGui::IsMouseHoveringRect(r0, r1) &&
          (ImGui::GetIO().MouseDelta.x != 0.0f || ImGui::GetIO().MouseDelta.y != 0.0f)) {
        row_ = i;
      }
      const bool enabled = Enabled(s);
      // Readable on the blue row too, and over the game's picture; not see-through there: the words' dark edge would
      // darken them.
      const ImU32 greyed = active ? Rgba(190, 204, 232) : classic ? Rgba(255, 255, 255, 90) : Rgba(146, 158, 192);
      // The row as a tile (the owner 2026-11-18 with the stone frame: the tiles and arrows a little nicer, not too
      // much): lighter at the top with a fine highlight line; the chosen one in a soft gold glow under its gold rim.
      if (classic) {
        GradientRect(dl, r0, r1, active ? Rgba(255, 255, 255, 64) : Rgba(255, 255, 255, 22),
                     active ? Rgba(255, 255, 255, 30) : Rgba(255, 255, 255, 8), S(14), 0);
        dl->AddLine({r0.x + S(14), r0.y + S(1.5f)}, {r1.x - S(14), r0.y + S(1.5f)},
                    Rgba(255, 255, 255, active ? 70 : 26), S(1));
        if (active) {
          for (int g = 3; g >= 1; --g) {
            const float o = S(2) * float(g);
            dl->AddRect({r0.x - o, r0.y - o}, {r1.x + o, r1.y + o}, ((enabled ? kGold : greyed) & 0x00FFFFFFu) | (14u << 24),
                        S(14) + o, 0, S(2));
          }
          dl->AddRect(r0, r1, enabled ? kGold : greyed, S(14), 0, S(3));
        }
      } else if (active) {
        DrawStoneRow(dl, r0, r1);
      } else if (i > scroll_ && !heading && i != row_ + 1) {
        dl->AddLine({r0.x + S(70), r0.y}, {r1.x - S(20), r0.y}, Rgba(130, 165, 240, 38), S(1));
      }
      // The same symbol again right under it says nothing: only the first of them has it.
      const bool repeated = i > scroll_ && !heading && std::string_view(look(i).symbol) == look(i - 1).symbol;
      if (!classic && !repeated) {
        DrawSettingSymbol(dl, look(i).symbol, {r0.x + S(40), row_mid}, S(27),
                          !enabled ? greyed : active ? kWhite : Rgba(176, 200, 240));
      }
      const std::string& label = Tr(s.en, s.de);
      const float label_x = S(classic ? 22 : 70);
      float label_size = S(23);
      if (!classic) {
        const float room = r1.x - r0.x - label_x - S(18 + 400) - (Pending(s) ? S(20) : 0.0f);
        while (label_size > S(15) && TextSize(BoldFont(), label_size, label).x > room) label_size -= S(1);
      }
      if (classic) {
        Label(dl, BoldFont(), S(23), {r0.x + label_x, r0.y + S(17)}, enabled ? kWhite : greyed, label);
      } else {
        OutlinedLabel(dl, BoldFont(), label_size, {r0.x + label_x, CapCentredY(row_mid, label_size)},
                      enabled ? kWhite : greyed, label, S(1));
      }
      if (Pending(s)) {
        const float lx = r0.x + label_x + S(8) + TextSize(BoldFont(), label_size, label).x;
        dl->AddCircleFilled({lx, row_mid}, S(6), kGold);
      }
      if (s.action) {
        if (Opens(s)) {
          const char* go = Tr("Open", "\xC3\x96" "ffnen");
          const ImVec2 ts = TextSize(BoldFont(), S(21), go);
          Label(dl, BoldFont(), S(21), {r1.x - S(24) - ts.x, CapCentredY(row_mid, S(21))}, kGold, go);
        }
        if (!confirm_ && !ask_ && ImGui::IsMouseHoveringRect(r0, r1) && Clicked()) {
          RunAction(s);
          return;
        }
        continue;
      }
      if (IsOverview(s)) continue;
      // The value between arrows, right-aligned.
      const auto& options = OptionsOf(s);
      const int index = IndexOf(s);
      const std::string value =
          s.key_bind ? (listen_cvar_ == s.cvar ? std::string(Tr("Press a key ...", "Taste dr\xC3\xBC" "cken ..."))
                                               : KeysLabel(CurrentValue(s)))
          : index >= 0 ? Tr(options[size_t(index)].en, options[size_t(index)].de)
          : s.current ? std::string(Tr("Custom", "Eigene"))
                      : CurrentValue(s);
      const float box_w = S(classic ? 270 : 400);
      const float inset = S(classic ? 12 : 9);
      const ImVec2 v0{r1.x - S(18) - box_w, r0.y + inset}, v1{r1.x - S(18), r1.y - inset};
      // The value's box: deep blue, lighter at the top, with a fine blue rim (the stone frame's colour).
      // The new look has the value plain on the row, its arrows on the chosen row and under the mouse.
      if (classic) {
        GradientRect(dl, v0, v1, active ? Rgba(30, 44, 104, 240) : Rgba(22, 30, 76, 170),
                     active ? Rgba(10, 14, 40, 240) : Rgba(10, 14, 40, 150), S(20), 0);
        dl->AddRect(v0, v1, active ? Rgba(130, 165, 240, 120) : Rgba(130, 165, 240, 45), S(20), 0, S(1.5f));
      }
      // A short list shows where its value sits: a dot per choice under the value.
      const bool dots = (classic || enabled) && !s.key_bind && index >= 0 && options.size() >= 2 && options.size() <= 7;
      // Long values get a smaller font so they stay between the arrows.
      float size = S(21);
      ImVec2 vs = TextSize(BoldFont(), size, value);
      while (vs.x > box_w - S(84) && size > S(13)) {
        size -= S(1);
        vs = TextSize(BoldFont(), size, value);
      }
      // New look: the value and its dots together in the middle, both well inside the chosen row's stone.
      const float value_y = classic ? (v0.y + v1.y - vs.y) / 2 - (dots ? S(4) : 0.0f)
                                    : CapCentredY(row_mid - (dots ? S(5) : 0.0f), size);
      Label(dl, BoldFont(), size, {(v0.x + v1.x - vs.x) / 2, value_y},
            !enabled ? greyed : active || !classic ? kGold : kWhite, value);
      if (dots && enabled) {
        const float step = S(10), dy = classic ? v1.y - S(5) : row_mid + S(10);
        const float x0 = (v0.x + v1.x) / 2 - step * float(options.size() - 1) / 2;
        for (size_t d = 0; d < options.size(); ++d) {
          const bool on = int(d) == index;
          dl->AddCircleFilled({x0 + step * float(d), dy}, on ? S(2.6f) : S(2),
                              on ? (active ? kGold : kWhite) : Rgba(255, 255, 255, 60));
        }
      }
      if (!enabled) continue;  // no arrows, no clicks
      // The arrows as chevrons on small round buttons at the box's ends (were the letters < and >); the one under the
      // mouse a little lighter.
      const ImU32 arrow = active ? kGold : Rgba(255, 255, 255, 110);
      const float br = S(13);
      const bool arrows = classic || active || ImGui::IsMouseHoveringRect(v0, v1);
      for (int side = 0; arrows && side < 2; ++side) {
        const float dir = side == 0 ? -1.0f : 1.0f;
        const ImVec2 c{side == 0 ? v0.x + S(21) : v1.x - S(21), row_mid};
        const bool hover = ImGui::IsMouseHoveringRect({c.x - br, c.y - br}, {c.x + br, c.y + br});
        dl->AddCircleFilled(c, br, Rgba(255, 255, 255, hover ? 44 : active ? 26 : 12));
        dl->AddCircle(c, br, Rgba(130, 165, 240, active ? 110 : 50), 0, S(1.2f));
        const float w = S(4), h = S(6.5f);
        const ImVec2 pts[3] = {{c.x - dir * w + dir * S(1), c.y - h}, {c.x + dir * w + dir * S(1), c.y},
                               {c.x - dir * w + dir * S(1), c.y + h}};
        dl->AddPolyline(pts, 3, arrow, 0, S(3));
      }
      if (!confirm_ && !ask_ && listen_cvar_.empty() && ImGui::IsMouseHoveringRect(v0, v1) &&
          Clicked()) {
        row_ = i;
        if (s.key_bind) {
          Listen(s.cvar);
        } else {
          Change(s, ImGui::GetIO().MousePos.x < (v0.x + v1.x) / 2 ? -1 : +1);
        }
      }
    }
    const size_t total = page->settings.size();
    if (total > visible) {
      const float track_h = b.y - a.y;
      const float thumb_h = track_h * float(visible) / float(total);
      const float thumb_y = a.y + track_h * float(scroll_) / float(total);
      dl->AddRectFilled({b.x + S(8), thumb_y}, {b.x + S(14), thumb_y + thumb_h},
                        Rgba(255, 255, 255, 90), S(3));
    }
  }

  // How high the buttons with a setting's choices get between x0 and x1 (as DrawInfo lays them out).
  static float ChoicesHeight(const Setting& s, float x0, float x1) {
    float x = x0, h = S(54);
    for (const auto& option : OptionsOf(s)) {
      const float w = TextSize(BoldFont(), SmallText(), Tr(option.en, option.de)).x;
      if (x + w + S(28) > x1) {
        x = x0;
        h += S(42);
      }
      x += w + S(40);
    }
    return h;
  }

  // What the chosen Resolution costs, under its explanation (Core of Light #339). The console's own size is only known to
  // the game, whose "Base resolution" row names it ("Original (1040x620)").
  std::string DrawnSizeText(const Setting& s) const {
    portal::PixelSize console;
    if (const Setting* scene = FindSetting("scene_size")) {
      for (const SettingOption& option : scene->options) {
        if (option.value.empty()) console = portal::SizeIn(option.en);
      }
    }
    const portal::PixelSize drawn =
        portal::DrawnSize(portal::SizeIn(ValueOf("scene_size")), console, NativeRenderer() || !VulkanRenderer(),
                          std::atoi(CurrentValue(s).c_str()));
    if (!drawn || !screen_) return {};
    return "\n" + texts::Fill(texts::Pick(g_german,
                                          "With this choice it draws about {}, your screen shows {}. More than the screen "
                                          "shows costs a lot of speed and brings little.",
                                          "Mit dieser Wahl zeichnet es etwa {}, dein Bildschirm zeigt {}. Mehr als der "
                                          "Bildschirm zeigt, kostet viel Tempo und bringt wenig."),
                              {portal::SizeText(drawn), portal::SizeText(screen_)});
  }

  // A setting's explanation, with what stands in its way before it.
  std::string HelpText(const Setting& s) const {
    // The overview's text is about the controller; with the keyboard in use it says what the
    // keyboard picture shows instead.
    static const std::string kKeyboardHelpEn =
        "Every menu key on the keyboard, and the keys you play with: each shows the controller "
        "button it stands for. You change them on the Keyboard page.";
    static const std::string kKeyboardHelpDe =
        "Alle Men\xC3\xBC-Tasten auf der Tastatur und die Tasten, mit denen du spielst: Bei jeder steht, welche "
        "Controller-Taste sie ist. "
        "\xC3\x84ndern kannst du sie auf der Seite Tastatur.";
    std::string help =
        keyboard_view_ && IsOverview(s) ? Tr(kKeyboardHelpEn, kKeyboardHelpDe) : Tr(s.help_en, s.help_de);
    if (s.cvar == "resolution_scale") help += DrawnSizeText(s);
    if (s.launcher_only) {
      return Tr("Changed in Core of Light: the game's settings, before it starts. ",
                "Wird in Core of Light ge\xC3\xA4ndert: Einstellungen des Spiels, vor dem Start. ") +
             help;
    }
    if (const Setting* needs = Enabled(s) ? nullptr : FindSetting(s.enabled_by)) {
      return (g_german ? "Nur mit \xE2\x80\x9E" + needs->de + "\xE2\x80\x9C an. " : texts::Fill(texts::T("Only with \"%s\" on. "), {texts::T(needs->en, needs->de)})) + help;
    }
    return help;
  }

  // How high the new look's panel has to be for all of a setting, its explanation in letters of `help_size` (as DrawInfo
  // lays it out).
  float InfoHeight(const Setting& s, float width, float help_size) const {
    const float inner = width - S(16 + 48);
    float h = S(8 + 24) + (s.buttons ? TextSize(TitleFont(), S(34), Tr(s.en, s.de)).y + S(16) : S(64 + 20));
    if (const std::string help = HelpText(s); !help.empty()) h += TextSize(BoldFont(), help_size, help, inner).y + S(22);
    if (!s.action && !IsOverview(s)) h += ChoicesHeight(s, 0, inner);
    if (ApplyLater(s) && !s.launcher_only) h += S(48);
    if (s.buttons) h += S(230);  // the controller, with its lines beside it
    return h + S(12 + 8);
  }

  void DrawInfo(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    const Setting* s = Selected();
    const ImVec2 panel{b.x - a.x, b.y - a.y};
    if (!NewLook()) {
      GradientRect(dl, a, b, Rgba(40, 52, 120, 235), Rgba(20, 26, 66, 235), S(20));
      dl->AddRect(a, b, Rgba(255, 255, 255, 40), S(20), 0, S(1.5f));
    } else {
      DrawWindow(dl, a, b);
      a = {a.x + S(8), a.y + S(8)};
      b = {b.x - S(8), b.y - S(8)};
    }
    if (!s) return;
    const float wrap = b.x - a.x - S(48);
    float y = a.y + S(24);
    const std::string& title = Tr(s->en, s->de);
    // The row's symbol in a ring before the title; not on the pages whose controller picture needs the room.
    float title_x = a.x + S(24);
    if (NewLook() && !s->buttons) {
      const ImVec2 c{title_x + S(32), y + S(32)};
      dl->AddCircleFilled(c, S(32), Rgba(30, 66, 134));
      dl->AddCircle(c, S(32), Rgba(118, 176, 236), 0, S(3));
      DrawSettingSymbol(dl, LookOf(*s).symbol, c, S(34), kWhite);
      title_x += S(82);
    }
    float title_size = S(34);
    while (TextSize(TitleFont(), title_size, title).x > b.x - S(20) - title_x && title_size > S(20)) title_size -= S(1);
    const float title_h = TextSize(TitleFont(), title_size, title).y;
    if (title_x > a.x + S(24)) {
      OutlinedLabel(dl, TitleFont(), title_size, {title_x, CapCentredY(y + S(32), title_size)}, kWhite, title, S(2));
      y += S(64) + S(20);
    } else {
      OutlinedLabel(dl, TitleFont(), title_size, {title_x, y}, kWhite, title, S(2));
      y += title_h + S(16);
    }
    if (const std::string help = HelpText(*s); !help.empty()) {
      float help_size = S(kHelpSize);
      while (NewLook() && help_size > S(kSmallest) && InfoHeight(*s, panel.x, help_size) > panel.y) {
        help_size = std::max(S(kSmallest), help_size - S(1));
      }
      Label(dl, BoldFont(), help_size, {a.x + S(24), y}, kDim, help, wrap);
      y += TextSize(BoldFont(), help_size, help, wrap).y + S(22);
    }
    // What the resolution's steps do: the same picture at 1x and at the chosen step beside each other, where there is room
    // above the choices; a long text makes it a little smaller.
    const float whole_h = (b.x - a.x - S(48)) * 302.0f / 640.0f;
    const float below_h = S(20) + ChoicesHeight(*s, 0, b.x - a.x - S(48)) + (ApplyLater(*s) ? S(48) : 0.0f);
    const float example_h = std::min(whole_h, b.y - y - below_h);
    if (NewLook() && s->cvar == "resolution_scale" && example_h > whole_h * 0.6f) {
      if (const ImTextureID sheet = ResolutionStepsTexture()) {
        const float mid = (a.x + b.x) / 2, half = example_h * 320.0f / 302.0f, x0 = mid - half, x1 = mid + half;
        const int step = std::clamp(std::atoi(CurrentValue(*s).c_str()), 1, 4);
        const float u0 = float((step - 1) % 2) * 0.5f, v0 = float((step - 1) / 2) * 0.5f, in = 0.001f;
        dl->AddImage(sheet, {x0, y}, {mid, y + example_h}, {in, in}, {0.25f, 0.5f - in});
        dl->AddImage(sheet, {mid, y}, {x1, y + example_h}, {u0 + 0.25f, v0 + in}, {u0 + 0.5f - in, v0 + 0.5f - in});
        dl->AddRect({x0, y}, {x1, y + example_h}, Rgba(118, 176, 236), 0, 0, S(2));
        dl->AddLine({mid, y}, {mid, y + example_h}, kGold, S(2));
        const auto tag = [&](const std::string& text, bool right) {
          const float w = TextSize(BoldFont(), SmallText(), text).x + S(20), x = right ? x1 - w - S(10) : x0 + S(10);
          dl->AddRectFilled({x, y + example_h - S(40)}, {x + w, y + example_h - S(10)}, Rgba(10, 20, 53, 225), S(7));
          Label(dl, BoldFont(), SmallText(), {x + S(10), CapCentredY(y + example_h - S(25), SmallText())}, kWhite, text);
        };
        tag("1x", false);
        tag(std::to_string(step) + "x", true);
        y += example_h + S(20);
      }
    }
    // Every choice, the current one in gold; a click takes it.
    int wanted = 0;
    if (!s->action && !IsOverview(*s)) {
      const auto& options = OptionsOf(*s);
      const int index = IndexOf(*s);
      float x = a.x + S(24);
      for (size_t i = 0; i < options.size(); ++i) {
        const std::string& text = Tr(options[i].en, options[i].de);
        const ImVec2 ts = TextSize(BoldFont(), SmallText(), text);
        if (x + ts.x + S(28) > b.x - S(24)) {
          x = a.x + S(24);
          y += S(42);
        }
        const bool current = int(i) == index;
        const ImVec2 c0{x, y}, c1{x + ts.x + S(28), y + S(34)};
        const bool over = !confirm_ && !ask_ && Enabled(*s) && ImGui::IsMouseHoveringRect(c0, c1);
        if (NewLook()) {
          dl->AddRectFilled(c0, c1, current ? Rgba(47, 99, 184) : over ? Rgba(38, 62, 118) : Rgba(16, 30, 68), S(8));
          if (current) dl->AddRect(c0, c1, kGold, S(8), 0, S(2));
        } else {
          dl->AddRectFilled(c0, c1, current ? kGold : Rgba(255, 255, 255, 30), S(17));
        }
        Label(dl, BoldFont(), SmallText(), {x + S(14), NewLook() ? CapCentredY(y + S(17), SmallText()) : y + S(6)},
              !current ? kWhite : NewLook() ? kGold : kInk, text);
        if (over && !current && Clicked()) wanted = index < 0 ? int(i) + 1 : int(i) - index;
        x += ts.x + S(40);
      }
      y += S(54);
    }
    if (ApplyLater(*s) && !s->launcher_only) {  // a launcher-only row can't change here
      const char* text = Pending(*s) ? Tr("Changed: applies at the next start",
                                          "Ge\xC3\xA4ndert: gilt ab dem n\xC3\xA4" "chsten Start")
                                     : Tr("Applies at the next start",
                                          "Gilt ab dem n\xC3\xA4" "chsten Start");
      const ImVec2 ts = TextSize(BoldFont(), SmallText(), text);
      dl->AddRectFilled({a.x + S(24), y}, {a.x + S(48) + ts.x, y + S(32)},
                        Pending(*s) ? kGold : Rgba(255, 255, 255, 40), S(16));
      Label(dl, BoldFont(), SmallText(), {a.x + S(36), NewLook() ? CapCentredY(y + S(16), SmallText()) : y + S(5)},
            Pending(*s) ? kInk : kWhite, text);
      y += S(48);
    }
    if (s->buttons) DrawButtons(dl, *s, {a.x + S(24), y}, {b.x - S(24), b.y - S(20)});
    if (wanted) Change(*s, wanted);  // last: it may list the pages anew
  }

  // The lines beside or under a picture: a dot in the function's colour and its words, all in one size; a long one goes on
  // in a second line.
  using Legend = std::vector<std::pair<ImU32, std::string>>;
  static float LegendTextHeight(const Legend& lines, float width) {
    float h = 0;
    for (const auto& line : lines) h += TextSize(BoldFont(), S(kSmallest), line.second, width - S(30)).y;
    return h;
  }
  // Under a picture: with air between the lines, but not much more than half of the `room` for both.
  static float LegendHeight(const Legend& lines, float width, float room) {
    const float text = LegendTextHeight(lines, width), n = float(lines.size());
    return std::max(S(34), std::min(text + n * S(13), std::max(text + n * S(3), room * 0.55f)));
  }
  static void DrawLegend(ImDrawList* dl, const Legend& lines, ImVec2 a, ImVec2 b) {
    if (lines.empty()) return;
    const float size = S(kSmallest), wrap = b.x - a.x - S(30);
    const float gap = std::clamp((b.y - a.y - LegendTextHeight(lines, b.x - a.x)) / float(lines.size()), S(3), S(13));
    float y = a.y;
    for (const auto& [colour, text] : lines) {
      // The capitals' middle is 0.548 of the size below the top (CapCentredY).
      dl->AddCircleFilled({a.x + S(10), y + size * 0.548f}, S(9), colour);
      Label(dl, BoldFont(), size, {a.x + S(30), y}, kWhite, text, wrap);
      y += TextSize(BoldFont(), size, text, wrap).y + gap;
    }
  }

  // One ring per button on the controller picture and a line per colour under it. A button setting shows its
  // current choice, one colour per entry; an overview row every button setting of its page, one
  // colour per setting.
  // The keyboard instead of the controller (the menu is used with the keyboard): a button setting
  // marks its keyboard key; the overview marks every menu key of the page, one colour each, and
  // the keys of the keyboard's controller emulation with the button they stand for.
  void DrawKeys(ImDrawList* dl, const Setting& s, ImVec2 a, ImVec2 b) {
    std::vector<input_pictures::KeyMark> marks;
    Legend lines;
    auto add_menu_key = [&](const Setting& setting) {
      const char* bind = KeyboardBindOf(setting.cvar);
      if (!bind) return;
      const ImU32 colour = kColours[lines.size() % std::size(kColours)];
      std::string text = Tr(setting.en, setting.de) + std::string(texts::Colon());
      const std::vector<std::string> keys = SplitKeys(rex::cvar::GetFlagByName(bind));
      for (size_t i = 0; i < keys.size(); ++i) {
        text += (i ? " / " : "") + input_pictures::KeyLegend(keys[i], g_german);
        marks.push_back({input_pictures::MainKey(keys[i]), colour, {}});
      }
      if (keys.empty()) text += Tr("no key", "keine Taste");
      lines.emplace_back(colour, std::move(text));
    };
    const bool overview = IsOverview(s);
    if (overview) {
      for (const Setting& other : Page()->settings) {
        if (other.buttons && !other.cvar.empty()) add_menu_key(other);
      }
      if (CvarOn("mnk_mode")) {
        // Mouse buttons aren't on the drawn keyboard: a line of their own ("Mouse: Left click X, Right click Y").
        std::string mouse;
        for (const GameKey& k : kGameKeys) {
          for (const std::string& key : SplitKeys(rex::cvar::GetFlagByName(k.cvar))) {
            const std::string main = input_pictures::MainKey(key);
            marks.push_back({main, kGameKeyColour, Tr(k.en, k.de)});
            // The main key, so a bind with a modifier ("Shift+LMB") counts too (code review 2026-12-15).
            if (main == "LMB" || main == "RMB" || main == "MMB") {
              mouse += (mouse.empty() ? "" : ", ") + input_pictures::KeyLegend(main, g_german) + " " + Tr(k.en, k.de);
            }
          }
        }
        lines.emplace_back(kGameKeyColour, Tr("In the game: the controller button each key presses",
                                              "Im Spiel: welche Controller-Taste jede Taste dr\xC3\xBC" "ckt"));
        if (!mouse.empty()) lines.emplace_back(kGameKeyColour, Tr("Mouse: ", "Maus: ") + mouse);
      } else {
        lines.emplace_back(kGameKeyColour,
                           Tr("Playing with the keyboard is off (Keyboard and mouse)",
                              "Spielen mit der Tastatur ist aus (Tastatur und Maus)"));
      }
    } else {
      add_menu_key(s);
    }
    // The keyboard is wide and flat: the lines go right under it.
    const bool beside = b.x - a.x > 2.0f * (b.y - a.y);
    const float lines_h = LegendHeight(lines, b.x - a.x, b.y - a.y);
    const float half = (a.x + b.x) / 2;
    const float keyboard_h = input_pictures::DrawKeyboard(
        dl, a, beside ? ImVec2{half - S(10), b.y} : ImVec2{b.x, b.y - lines_h - S(12)}, marks, g_german);
    DrawLegend(dl, lines, beside ? ImVec2{half + S(10), a.y} : ImVec2{a.x, a.y + keyboard_h + S(24)}, b);
  }

  void DrawButtons(ImDrawList* dl, const Setting& s, ImVec2 a, ImVec2 b) {
    if (keyboard_view_) {
      DrawKeys(dl, s, a, b);
      return;
    }
    struct Group {
      std::vector<ButtonEntry> entries;
      std::string label;
    };
    std::vector<Group> groups;
    if (IsOverview(s)) {
      for (const Setting& other : Page()->settings) {
        if (!other.buttons || other.cvar.empty()) continue;
        Group group{ParseButtonEntries(ValueOf(other.cvar)), Tr(other.en, other.de) + std::string(texts::Colon())};
        for (size_t i = 0; i < group.entries.size(); ++i) {
          group.label += (i ? " / " : "") + EntryName(group.entries[i]);
        }
        if (group.entries.empty()) group.label += Tr("off", "aus");
        groups.push_back(std::move(group));
      }
    } else {
      const auto& options = OptionsOf(s);
      const int index = IndexOf(s);
      const std::string value = index >= 0 ? options[size_t(index)].value : CurrentValue(s);
      for (ButtonEntry& entry : ParseButtonEntries(value)) {
        std::string label = EntryName(entry);
        groups.push_back({{std::move(entry)}, std::move(label)});
      }
    }
    // A colour per function, and each button marked once, in the colours of all that use it (Back is part of most).
    Legend lines;
    std::vector<input_pictures::PadMark> marks;
    size_t used = 0;
    for (const Group& group : groups) {
      const ImU32 colour = group.entries.empty() ? kNoButtonColour : kColours[used++ % std::size(kColours)];
      lines.emplace_back(colour, group.label);
      for (const ButtonEntry& entry : group.entries) {
        for (const std::string& button : entry.buttons) {
          auto mark = std::find_if(marks.begin(), marks.end(), [&](const auto& m) { return m.button == button; });
          if (mark == marks.end()) mark = marks.insert(marks.end(), {button, {}});
          if (std::find(mark->colours.begin(), mark->colours.end(), colour) == mark->colours.end()) {
            mark->colours.push_back(colour);
          }
        }
      }
    }
    const bool beside = b.x - a.x > 2.0f * (b.y - a.y);
    const float lines_x = beside ? (a.x + b.x) / 2 + S(10) : a.x;
    const ImVec2 lines_end = b;
    const float lines_top = beside ? a.y : b.y - LegendHeight(lines, b.x - a.x, b.y - a.y);
    const float picture_bottom = beside ? b.y : lines_top - S(12);
    if (beside) b.x = lines_x - S(20);
    const ImTextureID texture =
        g_picture.art_key.empty() ? ImTextureID{} : GameArtTexture(g_picture.art_key);
    // The game's own picture is an Xbox controller; any other pad, or a game without a picture,
    // gets a drawn one in its layout.
    if (!texture || g_picture.width <= 0 || g_picture.height <= 0 ||
        g_pad_kind != input_pictures::PadKind::kXbox) {
      input_pictures::DrawController(dl, a, {b.x, picture_bottom}, g_pad_kind, marks);
    } else {
      const float scale = std::min((b.x - a.x) / g_picture.width,
                                   (picture_bottom - a.y) / g_picture.height);
      if (scale > 0.15f) {
        const ImVec2 p0{(a.x + b.x - g_picture.width * scale) / 2, a.y};
        const ImVec2 p1{p0.x + g_picture.width * scale, p0.y + g_picture.height * scale};
        dl->AddImage(texture, p0, p1);
        std::vector<input_pictures::ButtonSpot> all;
        all.reserve(g_picture.spots.size());
        for (const ControllerSpot& spot : g_picture.spots) {
          all.push_back({{p0.x + spot.x * scale, p0.y + spot.y * scale}, spot.radius * scale});
        }
        for (const input_pictures::PadMark& mark : marks) {
          for (size_t i = 0; i < all.size(); ++i) {
            if (g_picture.spots[i].button == mark.button) input_pictures::DrawMark(dl, all[i], all, mark.colours);
          }
        }
      }
    }
    if (groups.empty()) {
      Label(dl, BoldFont(), S(20), {lines_x, lines_top + S(4)}, kDim,
            Tr("Off: no controller button", "Aus: keine Controller-Taste"));
    }
    DrawLegend(dl, lines, {lines_x, lines_top}, lines_end);
  }

  void DrawFooter(ImDrawList* dl, const MenuPage& page) {
    float x = page.hints.x;
    const float y = page.hints.y;
    if (confirm_ || ask_) {
      x += Hint(dl, {x, y}, "A", kAcceptGreen, Tr("Choose", "Ausw\xC3\xA4hlen"), true, "Enter");
      Hint(dl, {x, y}, "B", kBackRed, Tr("Back", "Zur\xC3\xBC" "ck"), true, "Esc");
      return;
    }
    const Setting* s = Selected();
    if (s && s->action) {
      x += Hint(dl, {x, y}, "A", kAcceptGreen,
                Opens(*s) ? Tr("Open", "\xC3\x96" "ffnen") : Tr("Choose", "Ausw\xC3\xA4hlen"), true, "Enter");
    } else if (!s || !IsOverview(*s)) {
      x += Hint(dl, {x, y}, "< / >", kHintGrey, Tr("Change", "\xC3\x84ndern"), false);
    }
    // The new look has them beside the tabs.
    if (page.classic) x += Hint(dl, {x, y}, "LB / RB", kHintGrey, Tr("Page", "Seite"), false, "Q / E");
    x += Hint(dl, {x, y}, "Y", kYellow, Tr("Save", "Speichern"), true, "Y");
    x += Hint(dl, {x, y}, "B", kBackRed, Tr("Close", "Schlie\xC3\x9F" "en"), true, "Esc");
    bool pending = false;
    for (const SettingsPage& page : g_state.pages) {
      for (const Setting& setting : page.settings) pending = pending || Pending(setting);
    }
    // What happened to the changes, else what still applies later.
    const char* status = nullptr;
    const char* status_brief = nullptr;
    ImU32 status_col = kGold;
    if (Clock::now() - saved_at_ < std::chrono::milliseconds(2500)) {
      status = status_brief = Tr("Saved", "Gespeichert");
      status_col = Rgba(120, 220, 130);
    } else if (HasUnsaved()) {
      status = Tr("Not saved yet: Y saves", "Noch nicht gespeichert: Y speichert");
      status_brief = Tr("Not saved yet", "Noch nicht gespeichert");
    }
    // `brief` where the buttons leave no room for `text`: fewer words instead of tiny ones.
    const auto foot = [&](const char* text, const char* brief, ImU32 colour, bool must) {
      float size = S(kSmallest);
      if (!page.classic && TextSize(BoldFont(), size, text).x > page.hints_right - x) text = brief;
      while (page.classic && size > S(14) && TextSize(BoldFont(), size, text).x > page.hints_right - x) size -= S(1);
      const float w = TextSize(BoldFont(), size, text).x;
      if (must || w <= page.hints_right - x) {
        Label(dl, BoldFont(), size, {std::max(x, page.hints_right - w), y + S(4)}, colour, text);
      }
    };
    if (status) {
      foot(status, status_brief, status_col, true);
    } else if (g_state.trimmed && !pending) {
      const char* note = Tr("Graphics and start-up settings are in Core of Light, before the game starts",
                            "Grafik- und Starteinstellungen findest du in Core of Light, vor dem Start");
      foot(note, Tr("Graphics settings: in Core of Light", "Grafik: in Core of Light"), kHintGrey, false);
    } else if (pending) {
      const char* note = Tr("Gold dot beside the name: applies at the next start",
                            "Goldener Punkt am Namen: gilt ab dem n\xC3\xA4"
                            "chsten Start");
      foot(note, Tr("Gold dot: from the next start", "Goldpunkt: ab dem n\xC3\xA4" "chsten Start"), kGold, false);
    }
  }

  std::vector<bool> listed_ = ListedNow();  // as ListPages left it when the menu opened
  std::function<void()> on_done_;
  rex::ui::WindowedAppContext* app_context_;
  bool done_ = false;
  bool first_frame_ = true;
  bool waiting_for_release_ = true;
  bool waiting_for_menu_ = false;  // another menu is still closing
  portal::PixelSize screen_;       // GameScreenSize when the menu opened
  bool confirm_ = false;           // asking about unsaved changes
  int confirm_choice_ = 0;
  bool ask_ = false;               // an action row's question (Setting::confirm_en)
  std::string listen_cvar_;        // a key row waiting for its key (Setting::key_bind)
  Clock::time_point listen_since_{};
  bool click_taken_ = false;       // a key row waited when this frame began
  int ask_choice_ = 1;
  std::string ask_en_, ask_de_;
  std::function<void()> ask_action_;
  std::function<void()> pending_action_;  // an action row waiting for the menu to close
  Clock::time_point created_ = Clock::now();
  Clock::time_point saved_at_{};
  size_t page_ = 0;
  size_t page_first_ = 0;  // the first page tab shown while the row scrolls (DrawTabRow)
  size_t row_ = 0;
  size_t scroll_ = 0;
  size_t followed_row_ = SIZE_MAX;  // ScrollList's
  float wheel_ = 0.0f;
  Clock::time_point open_time_ = Clock::now();
  std::unordered_map<uint64_t, PadReader> pads_;  // by device
  bool keyboard_view_ = false;  // the controls page shows the keyboard (last used) instead of a pad
};

// UI thread only.
std::unique_ptr<SettingsMenuDialog> g_menu;
rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;

// The pages as listed now: rows whose shown_by cvar is off left out, and a page left empty too.
void ListPages() {
  g_state.pages = g_state.all_pages;
  for (SettingsPage& page : g_state.pages) {
    std::erase_if(page.settings, [](const Setting& s) {
      return !s.shown_by.empty() && !CvarOn(s.shown_by.c_str());
    });
    setting_look::Arrange(page.settings, [](const Setting& s) { return setting_look::LookOf(s.cvar, s.en).heading; });
  }
  std::erase_if(g_state.pages, [](const SettingsPage& p) { return p.settings.empty(); });
}

void OpenSettingsMenu() {
  if (g_menu || !g_drawer) return;
  ListPages();
  // Over the portal or the player menu: that one closes like with B (the portal menu puts the
  // figure back), and the settings come up once it is gone.
  bool wait = false;
  if (menu_input::MenuOpen()) {
    if (!menu_input::CloseOpenMenu()) return;
    wait = true;
  }
  g_menu = std::make_unique<SettingsMenuDialog>(
      g_drawer,
      [] {
        // The dialog closes inside its own OnDraw; destroy it afterwards.
        g_app_context->CallInUIThreadDeferred([] { g_menu.reset(); });
      },
      g_app_context, wait);
}

}  // namespace

void RegisterSettingsMenu(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context,
                          std::vector<SettingsPage> pages, std::filesystem::path config_path) {
  g_drawer = drawer;
  g_app_context = app_context;
  RegisterProblemNote(drawer, app_context);
  g_state.pages = std::move(pages);
  FitPagesToSystem(g_state.pages);
  TellRendererLeftOut();
  g_state.config_path = std::move(config_path);
  // The volume and the frame rate display as saved (the launcher writes them too).
  ApplyGameVolume(REXCVAR_GET(game_volume));
  if (REXCVAR_GET(show_fps) && app_context) app_context->CallInUIThreadDeferred([] { ToggleFpsWindow(); });
  // The game's page first (the owner, 2026-10-25: F4 is mostly opened to leave or restart the
  // game; the frame rate is changed seldom), the others in their order.
  if (auto game = std::find_if(g_state.pages.begin(), g_state.pages.end(),
                               [](const SettingsPage& p) { return p.en == "Game"; });
      game != g_state.pages.end()) {
    std::rotate(g_state.pages.begin(), game, game + 1);
  }
  // The keyboard's keys after the controls page (or at the end), where the SDK has its keyboard.
  if (SettingsPage keys = KeyboardPage(); !keys.settings.empty()) {
    auto controls = std::find_if(g_state.pages.begin(), g_state.pages.end(),
                                 [](const SettingsPage& p) { return p.en == "Controls"; });
    if (controls != g_state.pages.end()) {
      // The keyboard on or off and whose it is come first on its own page. The games have them on their controls page,
      // which holds only the menus' buttons then and is called that (the owner, 2026-12-17).
      auto own = std::stable_partition(controls->settings.begin(), controls->settings.end(), [](const Setting& s) {
        return s.cvar != "mnk_mode" && s.cvar != "keyboard_player";
      });
      keys.settings.insert(keys.settings.begin(), std::make_move_iterator(own),
                           std::make_move_iterator(controls->settings.end()));
      controls->settings.erase(own, controls->settings.end());
      controls->en = "Menu buttons";
      controls->de = "Men\xC3\xBC-Tasten";
    }
    g_state.pages.insert(controls == g_state.pages.end() ? g_state.pages.end() : controls + 1, std::move(keys));
  }
  // The controller's buttons next to them.
  if (SettingsPage pads = ControllerPage(); !pads.settings.empty()) {
    auto keyboard = std::find_if(g_state.pages.begin(), g_state.pages.end(),
                                 [](const SettingsPage& p) { return p.en == "Keyboard"; });
    g_state.pages.insert(keyboard == g_state.pages.end() ? g_state.pages.end() : keyboard + 1, std::move(pads));
  }
  if (REXCVAR_GET(started_by_launcher)) {
    // The launcher has these on the game's card (settings_menu.h). Action rows and the controls
    // overview stay; a page left without rows goes.
    std::vector<SettingsPage> kept;
    for (SettingsPage& page : g_state.pages) {
      if (page.en == "Graphics") continue;
      // The portal mode stays in sight, greyed: players look for it here (Core of Light #58).
      for (Setting& s : page.settings) {
        if (s.cvar == "portal_mode") s.launcher_only = true;
      }
      std::erase_if(page.settings, [](const Setting& s) {
        return ApplyLater(s) && !s.launcher_only && !s.keep_when_launched;
      });
      if (!page.settings.empty()) kept.push_back(std::move(page));
    }
    g_state.trimmed = true;
    g_state.pages = std::move(kept);
  }
  for (const SettingsPage& page : g_state.pages) {
    for (const Setting& s : page.settings) {
      if (!s.cvar.empty()) g_state.startup[s.cvar] = rex::cvar::GetFlagByName(s.cvar);
    }
  }
  g_state.all_pages = g_state.pages;
  menu_input::SetButtonHandler(menu_input::ButtonAction::kSettingsMenu,
                               [](DeviceId device, uint32_t) {
                                 if (!g_app_context) return;
                                 g_app_context->CallInUIThread([device] {
                                   g_opened_by_keyboard = false;
                                   g_opened_by_device = device;
                                   OpenSettingsMenu();
                                 });
                               });
  // With the menu open, F4 is read by the menu itself (like B, so unsaved changes are asked about).
  rex::ui::RegisterBind("bind_settings_menu", "F4", "Open or close the settings menu", [] {
    if (g_menu || !menu_input::KeyboardSteersMenu()) return;  // another player's portal menu is open
    g_opened_by_keyboard = true;
    g_opened_by_device.reset();
    OpenSettingsMenu();
  });
}

void SetControllerPicture(ControllerPicture picture) { g_picture = std::move(picture); }

void SetKeyDefault(const std::string& cvar, const std::string& value) { KeyDefaults()[cvar] = value; }

std::string KeyDefault(const std::string& cvar) {
  if (const auto it = KeyDefaults().find(cvar); it != KeyDefaults().end()) return it->second;
  const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(cvar);
  return info ? info->default_value : std::string();
}

void ShutdownSettingsMenu() {
  g_menu.reset();
  ShutdownProblemNote();
}

void CloseGameWindow() {
#if defined(_WIN32)
  EnumWindows(
      [](HWND window, LPARAM) -> BOOL {
        DWORD pid = 0;
        GetWindowThreadProcessId(window, &pid);
        if (pid != GetCurrentProcessId() || !IsWindowVisible(window) || GetWindow(window, GW_OWNER)) {
          return TRUE;
        }
        PostMessageW(window, WM_CLOSE, 0, 0);
        return FALSE;
      },
      0);
#else
  SDL_Event ev{};
  ev.type = SDL_EVENT_QUIT;
  SDL_PushEvent(&ev);
#endif
}

namespace {

// The same exe with the same command line (without an earlier restart's wait), told to wait for
// this process; then this one closes. `plain`: once with the plain picture (settings_schema.h), else without it.
constexpr const char kPlainFlag[] = "--plain_picture=true";

void RestartGame(bool plain = false) {
#if defined(_WIN32)
  wchar_t exe[MAX_PATH] = L"", dir[MAX_PATH] = L"";
  GetModuleFileNameW(nullptr, exe, MAX_PATH);
  GetCurrentDirectoryW(MAX_PATH, dir);
  std::wstring line = GetCommandLineW();
  for (size_t at; (at = line.find(L" --restart_wait_pid=")) != std::wstring::npos;) {
    const size_t end = line.find(L' ', at + 1);
    line.erase(at, end == std::wstring::npos ? std::wstring::npos : end - at);
  }
  const std::wstring plain_flag = L" " + std::wstring(kPlainFlag, kPlainFlag + sizeof(kPlainFlag) - 1);
  for (size_t at; (at = line.find(plain_flag)) != std::wstring::npos;) line.erase(at, plain_flag.size());
  if (plain) line += plain_flag;
  line += L" --restart_wait_pid=" + std::to_wstring(GetCurrentProcessId());
  STARTUPINFOW startup = {sizeof(startup)};
  PROCESS_INFORMATION info = {};
  if (!CreateProcessW(exe, line.data(), nullptr, nullptr, FALSE, 0, nullptr, dir, &startup, &info)) {
    REXLOG_WARN("Settings menu: could not start the game again");
    return;
  }
  CloseHandle(info.hThread);
  CloseHandle(info.hProcess);
  REXLOG_INFO("Settings menu: restarting");
#elif defined(__linux__)
  std::error_code ec;
  const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (ec || exe.empty()) {
    REXLOG_WARN("Settings menu: could not resolve own executable for restart");
    return;
  }
  std::vector<std::string> args;
  {
    std::ifstream in("/proc/self/cmdline", std::ios::binary);
    std::string raw((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    size_t pos = 0;
    while (pos < raw.size()) {
      const size_t nul = raw.find('\0', pos);
      std::string arg = raw.substr(pos, nul == std::string::npos ? std::string::npos : nul - pos);
      pos = nul == std::string::npos ? raw.size() : nul + 1;
      if (arg.starts_with("--restart_wait_pid=") || arg == kPlainFlag) continue;
      if (arg == "--restart_wait_pid") {
        const size_t next_nul = raw.find('\0', pos);
        pos = next_nul == std::string::npos ? raw.size() : next_nul + 1;
        continue;
      }
      args.push_back(std::move(arg));
    }
  }
  if (args.empty()) args.push_back(exe.string());
  if (plain) args.push_back(kPlainFlag);
  args.push_back("--restart_wait_pid=" + std::to_string(getpid()));
  std::vector<char*> argv;
  argv.reserve(args.size() + 1);
  for (std::string& a : args) argv.push_back(a.data());
  argv.push_back(nullptr);
  const pid_t pid = fork();
  if (pid < 0) {
    REXLOG_WARN("Settings menu: could not start the game again");
    return;
  }
  if (pid == 0) {
    execv(exe.c_str(), argv.data());
    _exit(127);
  }
  REXLOG_INFO("Settings menu: restarting");
#endif
  CloseGameWindow();
}

}  // namespace


void AddFrameRateDisplay(SettingsPage& page) {
  Setting fps;
  fps.cvar = "show_fps";
  fps.en = "Show FPS";
  fps.de = "FPS anzeigen";
  fps.help_en = "Shows the game's frame rate in the top left corner. F3 switches it in the game too.";
  fps.help_de = "Zeigt oben links die Bildrate des Spiels. F3 schaltet sie im Spiel auch um.";
  page.settings.push_back(std::move(fps));
  // Min / avg / max under it (the SDK's debug_overlay_compact_stats, rexglue-sdk feat/overlay-fps-stats; a speedrunner's
  // wish, Core of Light #175). With an SDK without that cvar the row isn't shown.
  if (rex::cvar::GetFlagInfo("debug_overlay_compact_stats")) {
    Setting fps_stats;
    fps_stats.cvar = "debug_overlay_compact_stats";
    fps_stats.en = "Show FPS details";
    fps_stats.de = "FPS-Details anzeigen";
    fps_stats.help_en = "Under the frame rate: the lowest, average and highest of the last five seconds.";
    fps_stats.help_de = "Unter der Bildrate: die niedrigste, mittlere und h\xC3\xB6" "chste der letzten f\xC3\xBC" "nf Sekunden.";
    page.settings.push_back(std::move(fps_stats));
  }
}

void AddQuitSettings(SettingsPage& page) {
  // The game's volume and the frame rate display, on every game's "Spiel" page (they come before
  // the rows below, which every game adds last).
  Setting volume;
  volume.cvar = "game_volume";
  volume.en = "Volume";
  volume.de = "Lautst\xC3\xA4rke";
  volume.help_en = "How loud the game is. You hear the change right away.\n"
                   "\n"
                   "Windows' own volume stays as it is.";
  volume.help_de = "Wie laut das Spiel ist, schon beim Verstellen zu h\xC3\xB6ren.\n"
                   "\n"
                   "Die Lautst\xC3\xA4rke von Windows bleibt, wie sie ist.";
  for (int p = 0; p <= 100; p += 10) {
    const std::string label = p == 0 ? std::string() : std::to_string(p) + " %";
    volume.options.push_back({std::to_string(p), p == 0 ? "Off" : label, p == 0 ? "Aus" : label});
  }
  page.settings.push_back(std::move(volume));
  // Sound output (audio_channels, SDK): headphones on an output Windows has set up as 5.1 or 7.1
  // play only front left and right, and voices a game puts on the center channel alone are lost
  // (Spyro's Adventure's movies, Core of Light #61). Stereo mixes the center into both sides, and
  // is the default since 2026-11-25 (ApplyGraphicsDefaults; Core of Light #154).
  Setting output;
  output.cvar = "audio_channels";
  output.en = "Sound output";
  output.de = "Tonausgabe";
  output.help_en = "Stereo (recommended): you hear every voice with headphones or two speakers, whatever Windows is "
                   "set to.\n"
                   "Automatic: surround sound, for real surround speakers that are set up in Windows.";
  output.help_de = "Stereo (empfohlen): Mit Kopfh\xC3\xB6rern oder zwei Lautsprechern h\xC3\xB6rst du jede Stimme, "
                   "egal was in Windows eingestellt ist.\n"
                   "Automatisch: Raumklang, f\xC3\xBCr echte Raumklang-Boxen, die in Windows eingerichtet sind.";
  output.options = {{"auto", "Automatic", "Automatisch"}, {"stereo", "Stereo", "Stereo"}};
  page.settings.push_back(std::move(output));
  // Problem melden (problem_note.h): the picture of this moment, the kind of problem, a few words.
  Setting report;
  report.en = "Report a problem";
  report.de = "Problem melden";
  // The quick note's key as set (F12 unless bind_quick_problem_note says otherwise).
  const std::string quick_key = QuickProblemNoteKey();
  report.help_en =
      "Keeps the picture of this moment and what kind of problem it is (and a few words typed on the "
      "keyboard if you like).\n" +
      quick_key + " in the game keeps the picture of that very moment, without this menu. Your next report takes the last three "
      "along.\n"
      "\n"
      "It puts one file (a ZIP) on your desktop: this game's settings and logs, and the pictures. Nothing is sent by itself: drag it "
      "into your Discord post or GitHub issue.";
  report.help_de =
      "Speichert das Bild von genau jetzt und welche Art Problem es ist (auf Wunsch mit ein paar "
      "Worten von der Tastatur).\n" +
      quick_key + " im Spiel merkt sich das Bild von genau dem Moment, ohne dieses Men\xC3\xBC. Dein n\xC3\xA4" "chster Bericht nimmt "
      "die letzten drei mit.\n"
      "\n"
      "Auf deinem Desktop landet eine einzige Datei (ein ZIP): Einstellungen und Logs dieses Spiels und die Bilder. Von allein wird "
      "nichts verschickt: Zieh sie in deinen Discord- oder GitHub-Beitrag.";
  report.action = [] { OpenProblemNote(); };
  Setting quit;
  quit.en = "Quit the game";
  quit.de = "Spiel beenden";
  quit.help_en = "Closes the game, like the X of its window. What the game saved stays saved.";
  quit.help_de =
      "Schlie\xC3\x9F" "t das Spiel wie das X des Fensters. Was das Spiel gespeichert hat, bleibt "
      "gespeichert.";
  quit.confirm_en = "Quit the game?";
  quit.confirm_de = "Spiel beenden?";
  quit.action = [] { CloseGameWindow(); };
  // At the top of the page, above the game's own rows (the owner, 2026-12-17): F4 is opened mostly to leave, and these were
  // the last rows of it. Quit and Restart ask first, so an A too many closes nothing.
  std::vector<Setting> top;
  top.push_back(std::move(quit));
  Setting restart;
  restart.en = "Restart the game";
  restart.de = "Spiel neu starten";
  restart.help_en =
      "Closes the game and starts it again, for the settings that apply only from the next start.";
  restart.help_de =
      "Schlie\xC3\x9F" "t das Spiel und startet es wieder, f\xC3\xBC" "r die Einstellungen, die "
      "erst beim n\xC3\xA4" "chsten Start gelten.";
  restart.confirm_en = "Restart the game?";
  restart.confirm_de = "Spiel neu starten?";
  restart.action = [] { RestartGame(); };
  if (!REXCVAR_GET(started_by_launcher)) top.push_back(std::move(restart));
  top.push_back(std::move(report));
  // The last seconds before a report (last_seconds.h).
  Setting last_seconds;
  last_seconds.cvar = "report_last_seconds";
  last_seconds.en = "Last 20 seconds for reports";
  last_seconds.de = "Letzte 20 Sekunden f\xC3\xBCr Berichte";
  last_seconds.help_en = "Keeps two small pictures of the game a second, only in memory and only for the last 20 seconds. A problem "
                         "report puts them into its file, so a moment that is already over can still be seen.\n"
                         "\n"
                         "Without a report they are never saved, and nothing is sent by itself.";
  last_seconds.help_de = "Merkt sich zwei kleine Bilder vom Spiel pro Sekunde, nur im Arbeitsspeicher und nur die letzten 20 Sekunden. "
                         "Ein Problembericht legt sie in seine Datei, damit man auch einen Moment sieht, der schon vorbei ist.\n"
                         "\n"
                         "Ohne Bericht werden sie nie gespeichert, und von allein wird nichts verschickt.";
  if (CanKeepLastSeconds()) top.push_back(std::move(last_seconds));
  // The picture check's reload (picture_check.h) for the player: where a wrong picture was only old data, it is right again.
  Setting reload;
  reload.en = "Reload the picture";
  reload.de = "Bild neu laden";
  reload.help_en = "For something that looks wrong and stays that way. Gives the graphics card everything the picture is made "
                   "of again, the game goes on.\n"
                   "\n"
                   "Better report the problem first: the report checks this by itself, and afterwards it may be gone.";
  reload.help_de = "F\xC3\xBCr etwas, das falsch aussieht und so bleibt. Die Grafikkarte bekommt alles neu, woraus das Bild besteht, das "
                   "Spiel l\xC3\xA4uft weiter.\n"
                   "\n"
                   "Melde das Problem am besten vorher: Der Bericht pr\xC3\xBC" "ft das von selbst, und danach ist es vielleicht weg.";
  reload.action = [] { ReloadPicture(); };
  if (CanReloadPicture()) top.push_back(std::move(reload));
  // The start that tells where a wrong picture comes from (the owner, 2026-12-25: a photo shows that something is wrong, not
  // why). In that start the row leads back.
  Setting plain;
  if (PlainPicture()) {
    plain.en = "Back to your own picture";
    plain.de = "Zur\xC3\xBC" "ck zu deinem Bild";
    plain.help_en = "This start has the plain picture. Restarts the game with your own picture settings.\n"
                    "\n"
                    "Is the picture still wrong here? Then report it from here.";
    plain.help_de = "Dieser Start hat das schlichte Bild. Startet das Spiel mit deinen eigenen Bild-Einstellungen neu.\n"
                    "\n"
                    "Ist das Bild auch hier falsch? Dann melde es von hier aus.";
  } else {
    plain.en = "Try the plain picture";
    plain.de = "Schlichtes Bild testen";
    plain.help_en = "For a picture that looks wrong. Restarts the game once without everything that makes it look better than "
                    "on the Xbox 360. Go back to the place: does it look right there?\n"
                    "\n"
                    "Write that into your report, it tells me where to look. Your settings stay as they are, and the next "
                    "start is as usual.";
    plain.help_de = "F\xC3\xBCr ein Bild, das falsch aussieht. Startet das Spiel einmal ohne alles, was es sch\xC3\xB6ner macht "
                    "als auf der Xbox 360. Geh zur selben Stelle und schau: Stimmt das Bild jetzt?\n"
                    "\n"
                    "Schreib das in deinen Bericht, dann wei\xC3\x9F ich, wo ich suchen muss. Deine Einstellungen bleiben, wie "
                    "sie sind, und der n\xC3\xA4" "chste Start ist wie immer.";
  }
  plain.confirm_en = "Restart the game?";
  plain.confirm_de = "Spiel neu starten?";
  plain.action = [] { RestartGame(!PlainPicture()); };
  // From the launcher it would come up behind the launcher's window.
  if (!REXCVAR_GET(started_by_launcher)) top.push_back(std::move(plain));
  page.settings.insert(page.settings.begin(), std::make_move_iterator(top.begin()), std::make_move_iterator(top.end()));
}

void WaitForRestartedInstance() {
  const uint32_t pid = REXCVAR_GET(restart_wait_pid);
  if (!pid) return;
#if defined(_WIN32)
  if (HANDLE old = OpenProcess(SYNCHRONIZE, FALSE, pid)) {
    const bool ended = WaitForSingleObject(old, 20000) == WAIT_OBJECT_0;
    CloseHandle(old);
    REXLOG_INFO("Settings menu: restarted; the old game {}", ended ? "has ended" : "is still running");
  }
#else
  bool ended = true;
  for (int i = 0; i < 400; ++i) {
    if (kill(static_cast<pid_t>(pid), 0) != 0 && errno == ESRCH) {
      ended = true;
      break;
    }
    ended = false;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));
  }
  REXLOG_INFO("Settings menu: restarted; the old game {}", ended ? "has ended" : "is still running");
#endif
}

namespace {

// A screen as SDL numbers them on Windows (SDL_windowsmodes.c WIN_AddDisplays: the main one first,
// then the others in EnumDisplayMonitors' order, each only if its mode reads), so a number here is
// the SDK's `monitor` (window_sdl.cpp centres the window on SDL_GetDisplays()[monitor - 1] before
// it goes fullscreen).
struct MonitorScreen {
  std::wstring device;        // the screen's GDI name, "\\.\DISPLAY2"
  std::string name;           // the monitor's own name ("DELL U2719D"); empty if Windows has none
  int width = 0, height = 0;  // its mode in pixels, whatever its scaling
};

std::vector<MonitorScreen> ScreensInSdlOrder() {
  std::vector<MonitorScreen> screens;
#if defined(_WIN32)
  struct Pass {
    std::vector<MonitorScreen>* screens;
    bool primary;
  };
  for (const bool primary : {true, false}) {
    Pass pass{&screens, primary};
    EnumDisplayMonitors(
        nullptr, nullptr,
        [](HMONITOR monitor, HDC, LPRECT, LPARAM data) -> BOOL {
          Pass& pass = *reinterpret_cast<Pass*>(data);
          MONITORINFOEXW info = {};
          info.cbSize = sizeof(info);
          if (!GetMonitorInfoW(monitor, &info) || ((info.dwFlags & MONITORINFOF_PRIMARY) != 0) != pass.primary) {
            return TRUE;
          }
          DEVMODEW mode = {};
          mode.dmSize = sizeof(mode);
          if (!EnumDisplaySettingsW(info.szDevice, ENUM_CURRENT_SETTINGS, &mode)) return TRUE;
          pass.screens->push_back({info.szDevice, {}, int(mode.dmPelsWidth), int(mode.dmPelsHeight)});
          return TRUE;
        },
        reinterpret_cast<LPARAM>(&pass));
  }
  // The monitors' own names, from the active display paths: the source is the screen (its GDI
  // name), the target the monitor on it. A cloned screen keeps its first monitor's name.
  UINT32 path_count = 0, mode_count = 0;
  if (screens.empty() ||
      GetDisplayConfigBufferSizes(QDC_ONLY_ACTIVE_PATHS, &path_count, &mode_count) != ERROR_SUCCESS) {
    return screens;
  }
  std::vector<DISPLAYCONFIG_PATH_INFO> paths(path_count);
  std::vector<DISPLAYCONFIG_MODE_INFO> modes(mode_count);
  if (QueryDisplayConfig(QDC_ONLY_ACTIVE_PATHS, &path_count, paths.data(), &mode_count, modes.data(), nullptr) !=
      ERROR_SUCCESS) {
    return screens;
  }
  paths.resize(path_count);
  for (const DISPLAYCONFIG_PATH_INFO& path : paths) {
    DISPLAYCONFIG_SOURCE_DEVICE_NAME source = {};
    source.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_SOURCE_NAME;
    source.header.size = sizeof(source);
    source.header.adapterId = path.sourceInfo.adapterId;
    source.header.id = path.sourceInfo.id;
    DISPLAYCONFIG_TARGET_DEVICE_NAME target = {};
    target.header.type = DISPLAYCONFIG_DEVICE_INFO_GET_TARGET_NAME;
    target.header.size = sizeof(target);
    target.header.adapterId = path.targetInfo.adapterId;
    target.header.id = path.targetInfo.id;
    if (DisplayConfigGetDeviceInfo(&source.header) != ERROR_SUCCESS ||
        DisplayConfigGetDeviceInfo(&target.header) != ERROR_SUCCESS) {
      continue;
    }
    char name[256] = {};
    if (WideCharToMultiByte(CP_UTF8, 0, target.monitorFriendlyDeviceName, -1, name, sizeof(name), nullptr,
                            nullptr) <= 1) {
      continue;
    }
    for (MonitorScreen& screen : screens) {
      if (screen.name.empty() && screen.device == source.viewGdiDeviceName) screen.name = name;
    }
  }
#else
  const bool video_inited = (SDL_WasInit(SDL_INIT_VIDEO) & SDL_INIT_VIDEO) != 0;
  if (!video_inited && !SDL_InitSubSystem(SDL_INIT_VIDEO)) return screens;
  int display_count = 0;
  if (SDL_DisplayID* displays = SDL_GetDisplays(&display_count)) {
    for (int i = 0; i < display_count; ++i) {
      const char* name = SDL_GetDisplayName(displays[i]);
      const SDL_DisplayMode* mode = SDL_GetDesktopDisplayMode(displays[i]);
      if (mode && mode->w > 0 && mode->h > 0) {
        screens.push_back({{}, name ? name : "", mode->w, mode->h});
      }
    }
    SDL_free(displays);
  }
  if (!video_inited) SDL_QuitSubSystem(SDL_INIT_VIDEO);
#endif
  return screens;
}

// The mode in pixels of the screen the game opens on (`monitor`, MonitorSetting; else the primary one), whatever its scaling
// (under Gamescope: its output). None when the system doesn't say.
portal::PixelSize GameScreenSize() {
  int width = 0, height = 0;
  const int chosen = std::atoi(rex::cvar::GetFlagByName("monitor").c_str());
  const std::vector<MonitorScreen> screens = ScreensInSdlOrder();
  if (chosen > 0 && chosen <= int(screens.size())) {
    width = screens[size_t(chosen) - 1].width;
    height = screens[size_t(chosen) - 1].height;
  } else if (chosen <= 0 && !screens.empty()) {
    width = screens[0].width;
    height = screens[0].height;
  }
#if defined(_WIN32)
  if (width <= 0 || height <= 0) {
    DEVMODEW mode = {};
    mode.dmSize = sizeof(mode);
    if (!EnumDisplaySettingsW(nullptr, ENUM_CURRENT_SETTINGS, &mode) || !mode.dmPelsWidth || !mode.dmPelsHeight) {
      return {};
    }
    width = int(mode.dmPelsWidth);
    height = int(mode.dmPelsHeight);
  }
#endif
  return {width, height};
}

}  // namespace

bool SettingsMenuOpen() { return g_settings_open; }

void ResolutionFromScreenIfAutomatic() {
  if (!rex::cvar::GetFlagByName("settings_schema").empty()) return;  // the launcher shows the file's value
  if (!rex::cvar::GetFlagByName("resolution").empty() || !CvarOn("fullscreen")) return;
  // Not simply the main screen: a second one with another size or shape would get that one's picture.
  const portal::PixelSize screen = GameScreenSize();
  if (!screen) return;
  const std::string size = portal::SizeText(screen);
  rex::cvar::SetFlagByName("resolution", size.c_str());
  REXLOG_INFO("Settings menu: resolution automatic in fullscreen, the screen's {}", size);
}

Setting MenuLanguageSetting() {
  Setting s{"menu_language", "Menu language", "Men\xC3\xBCsprache",
            "Only for the menus this version adds, like this one: the language of the game itself comes from its disc.\n"
            "Automatic: the language of the game, or that of Windows if your disc doesn't have it.",
            "Nur f\xC3\xBCr die Men\xC3\xBCs, die diese Fassung mitbringt, wie dieses hier: Die Sprache des Spiels selbst kommt "
            "von der Disc.\n"
            "Automatisch: die Sprache des Spiels, oder die von Windows, wenn deine Disc sie nicht hat.",
            {{"auto", "Automatic", "Automatisch"}}};
  for (const std::string& name : texts::Languages()) {
    s.options.push_back({name, texts::OwnName(name), texts::OwnName(name)});
  }
  return s;
}

Setting MonitorSetting() {
  Setting monitor;
  monitor.cvar = "monitor";
  monitor.en = "Monitor";
  monitor.de = "Bildschirm";
  monitor.help_en = "Which screen the game opens on, from the next start.\n"
                    "Automatic: the one Windows picks, usually the main screen (1).";
  monitor.help_de = "Auf welchem Bildschirm sich das Spiel \xC3\xB6" "ffnet, ab dem n\xC3\xA4" "chsten Start.\n"
                    "Automatisch: der, den Windows nimmt, meist der Hauptbildschirm (1).";
  monitor.restart = true;
  monitor.options.push_back({"0", "Automatic", "Automatisch"});
  const std::vector<MonitorScreen> screens = ScreensInSdlOrder();
  if (screens.empty()) {  // not Windows, or nothing read: the numbers alone
    for (int i = 1; i <= 4; ++i) monitor.options.push_back({std::to_string(i), std::to_string(i), std::to_string(i)});
    return monitor;
  }
  for (size_t i = 0; i < screens.size(); ++i) {
    const MonitorScreen& s = screens[i];
    const std::string size = std::to_string(s.width) + "x" + std::to_string(s.height);
    const std::string label =
        std::to_string(i + 1) + ": " + (s.name.empty() ? size : s.name + " (" + size + ")");
    monitor.options.push_back({std::to_string(i + 1), label, label});
  }
  const int saved = std::atoi(rex::cvar::GetFlagByName("monitor").c_str());
  if (saved > int(screens.size())) {
    const std::string number = std::to_string(saved);
    // texts: "not connected"
    monitor.options.push_back({number, number + ": not connected", number + ": nicht angeschlossen"});
  }
  return monitor;
}

}  // namespace skylanders
