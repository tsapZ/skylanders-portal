#include "portal_rex/player_menu.h"
#include "portal_rex/settings_menu.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <functional>
#include <memory>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/input/device.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/keybinds.h>
#include <rex/ui/windowed_app_context.h>

#include "portal/player_columns.h"
#include "portal/texts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_look.h"
#include "portal_rex/portal_menu_input.h"

REXCVAR_DECLARE(std::string, portal_menu_games);

namespace skylanders {
namespace {

using namespace menu_draw;
using rex::input::DeviceId;
using Clock = std::chrono::steady_clock;

// The games have two players (guest users 0 and 1). A last column holds the controllers that don't
// play (guest user 2, the slot the games keep for nobody, and any other a controller isn't playing
// in). With extra players (SetPlayerMenuExtraPlayers) their columns come before it: player 3 on guest
// user 3, player 4 on guest user 2; with four players every guest user plays and that last column
// goes (portal/player_columns.h).
static_assert(rex::input::kMaxGuestUsers >= 4, "the columns use guest users 0..3");
std::atomic<int> g_extra_players{0};

portal::PlayerColumns Cols() { return portal::PlayerColumns{g_extra_players.load(std::memory_order_relaxed)}; }
uint32_t Players() { return Cols().Players(); }
uint32_t Columns() { return Cols().Columns(); }
uint32_t ColumnOf(uint32_t user) { return Cols().ColumnOf(user); }

bool g_german = false;

const char* Tr(const char* english, const char* german) { return texts::Pick(g_german, english, german); }

// Edges of one controller's buttons and stick.
struct PadEdges {
  bool left = false, right = false, close = false, reset = false;
};

class PadState {
 public:
  PadEdges Read(const rex::input::X_INPUT_GAMEPAD& pad) {
    PadEdges e;
    const uint16_t buttons = pad.buttons;
    auto pressed = [&](uint16_t bit) { return (buttons & bit) && !(prev_ & bit); };
    const float lx = float(int16_t(pad.thumb_lx)) / 32767.0f;
    const bool left = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT) || lx < -0.55f;
    const bool right = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT) || lx > 0.55f;
    e.left = left && !prev_left_;
    e.right = right && !prev_right_;
    e.close = pressed(rex::input::X_INPUT_GAMEPAD_A) || pressed(rex::input::X_INPUT_GAMEPAD_B) ||
              pressed(rex::input::X_INPUT_GAMEPAD_START) ||
              (menu_input::IsActionChord(menu_input::ButtonAction::kPlayerMenu, buttons) &&
               !menu_input::IsActionChord(menu_input::ButtonAction::kPlayerMenu, prev_));
    e.reset = pressed(rex::input::X_INPUT_GAMEPAD_Y);
    prev_ = buttons;
    prev_left_ = left;
    prev_right_ = right;
    return e;
  }

  // Nothing counts until every button of the opening press is released.
  static bool Released(const rex::input::X_INPUT_GAMEPAD& pad) {
    return uint16_t(pad.buttons) == 0 && pad.left_trigger < 30 && pad.right_trigger < 30;
  }

 private:
  uint16_t prev_ = 0;
  bool prev_left_ = false, prev_right_ = false;
};

void Move(const menu_input::ConnectedDevice& device, int delta) {
  const portal::PlayerColumns cols = Cols();
  const uint32_t columns = cols.Columns();
  const uint32_t column = uint32_t((int(cols.ColumnOf(device.user)) + int(columns) + delta) % int(columns));
  // A player's guest user; out of the game, its own slot if that one doesn't play, else guest user 2.
  const uint32_t user = cols.UserOfColumn(column, device.natural_user);
  // Back at its own slot, it follows the connection order again.
  menu_input::SetDevicePlayer(device.id, device.natural_user == user ? std::nullopt : std::optional<uint32_t>(user),
                              cols.ColumnOf(user) >= cols.Players());
  // The column, not the guest user: with a third player, user 3 is the Player 3 column (code review 2026-12-05).
  if (cols.ColumnOf(user) >= cols.Players()) {
    REXLOG_INFO("Player menu: {} is not playing", device.keyboard ? "keyboard" : device.name);
  } else {
    REXLOG_INFO("Player menu: {} plays as player {}", device.keyboard ? "keyboard" : device.name,
                cols.ColumnOf(user) + 1);
  }
}

// A small controller (or keyboard) drawing for the device cards.
void DrawDeviceIcon(ImDrawList* dl, ImVec2 c, float w, bool keyboard, ImU32 col) {
  if (keyboard) {
    const ImVec2 a{c.x - w / 2, c.y - w * 0.28f}, b{c.x + w / 2, c.y + w * 0.28f};
    dl->AddRectFilled(a, b, col, w * 0.10f);
    const ImU32 key = IM_COL32(20, 24, 50, 200);
    for (int row = 0; row < 3; ++row) {
      for (int k = 0; k < 6; ++k) {
        const float kx = a.x + w * 0.08f + k * w * 0.145f, ky = a.y + w * 0.08f + row * w * 0.15f;
        dl->AddRectFilled({kx, ky}, {kx + w * 0.11f, ky + w * 0.10f}, key, w * 0.02f);
      }
    }
    return;
  }
  // Body with two grips, two sticks and four face buttons.
  const float h = w * 0.55f;
  dl->AddRectFilled({c.x - w * 0.36f, c.y - h / 2}, {c.x + w * 0.36f, c.y + h * 0.18f}, col,
                    h * 0.30f);
  dl->AddCircleFilled({c.x - w * 0.32f, c.y + h * 0.12f}, h * 0.36f, col);
  dl->AddCircleFilled({c.x + w * 0.32f, c.y + h * 0.12f}, h * 0.36f, col);
  const ImU32 detail = IM_COL32(20, 24, 50, 220);
  dl->AddCircleFilled({c.x - w * 0.22f, c.y - h * 0.10f}, h * 0.15f, detail);
  dl->AddCircleFilled({c.x + w * 0.10f, c.y + h * 0.16f}, h * 0.13f, detail);
  const ImVec2 f{c.x + w * 0.26f, c.y - h * 0.12f};
  const float d = h * 0.13f;
  dl->AddCircleFilled({f.x, f.y - d}, d * 0.55f, IM_COL32(230, 180, 40, 255));
  dl->AddCircleFilled({f.x - d, f.y}, d * 0.55f, IM_COL32(46, 134, 222, 255));
  dl->AddCircleFilled({f.x + d, f.y}, d * 0.55f, IM_COL32(232, 73, 43, 255));
  dl->AddCircleFilled({f.x, f.y + d}, d * 0.55f, IM_COL32(76, 175, 80, 255));
}

class PlayerMenuDialog final : public rex::ui::ImGuiDialog {
 public:
  PlayerMenuDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done)
      : ImGuiDialog(drawer), on_done_(std::move(on_done)) {
    g_german = menu_draw::GermanText();
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close(); });  // the settings menu takes over
    REXLOG_INFO("Player menu: opened");
  }

  ~PlayerMenuDialog() override {
    if (!done_) menu_input::SetMenuOpen(false);
  }

  void Close() {
    if (done_) return;
    done_ = true;
    menu_input::SetMenuOpen(false);
    REXLOG_INFO("Player menu: closed");
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    SetScale(io.DisplaySize.y / 1080.0f);
    const std::vector<menu_input::ConnectedDevice> devices = menu_input::ConnectedDevices();
    HandleInput(devices);
    if (done_) return;

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##player_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    const MenuPage page = DrawMenuPage(dl, W, H, Tr("Players", "Spieler"), S(1500), 0.72f);
    Label(dl, BoldFont(), S(21), {page.a.x + S(2), page.a.y - S(16)}, kDim,
          Tr("Each controller picks its player with left / right.",
             "Jeder Controller w\xC3\xA4hlt mit links / rechts seinen Spieler."));
    DrawColumns(dl, {page.a.x, page.a.y + S(30)}, {page.b.x, std::min(page.b.y, page.a.y + S(660))}, devices);
    float x = page.hints.x;
    const float y = page.hints.y;
    const int first_hint = dl->VtxBuffer.Size;
    x += Hint(dl, {x, y}, "< / >", kHintGrey, Tr("Change player", "Spieler wechseln"), false);
    x += Hint(dl, {x, y}, "Y", kYellow, Tr("Connection order", "Verbindungsreihenfolge"), true, "R");
    x += Hint(dl, {x, y}, "A", kAcceptGreen, Tr("Done", "Fertig"), true, "Enter");
    CentreHints(dl, page, first_hint, x);
    FadeVertices(dl, first_vertex,
                 std::chrono::duration<float>(Clock::now() - open_time_).count() / 0.15f);
    ImGui::End();
  }

 private:
  void HandleInput(const std::vector<menu_input::ConnectedDevice>& devices) {
    bool released = true;
    bool close = false, reset = false;
    std::vector<std::pair<const menu_input::ConnectedDevice*, int>> moves;
    for (const menu_input::ConnectedDevice& device : devices) {
      if (!device.pollable || device.guest) continue;  // the co-op guest steers none of the host's screens
      const auto pad = menu_input::ReadPad(device.id);
      if (!pad) continue;
      released = released && PadState::Released(*pad);
      const PadEdges e = pads_[uint64_t(device.id)].Read(*pad);
      if (waiting_for_release_) continue;
      if (e.left || e.right || e.close || e.reset) UseKeyboardHints(device.keyboard);
      if (e.left) moves.push_back({&device, -1});
      if (e.right) moves.push_back({&device, +1});
      close |= e.close;
      reset |= e.reset;
    }
    if (waiting_for_release_) {
      if (released && !ImGui::IsKeyDown(ImGuiKey_F9)) waiting_for_release_ = false;
      return;
    }
    // The keyboard moves itself with the arrow keys.
    for (const menu_input::ConnectedDevice& device : devices) {
      if (!device.keyboard) continue;
      if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false)) moves.push_back({&device, -1});
      if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false)) moves.push_back({&device, +1});
    }
    close |= ImGui::IsKeyPressed(ImGuiKey_Enter, false) ||
             ImGui::IsKeyPressed(ImGuiKey_Escape, false) || ImGui::IsKeyPressed(ImGuiKey_F9, false);
    reset |= ImGui::IsKeyPressed(ImGuiKey_R, false);
    for (const auto& [device, delta] : moves) Move(*device, delta);
    if (reset) {
      for (const menu_input::ConnectedDevice& device : devices) {
        menu_input::SetDevicePlayer(device.id, std::nullopt);
      }
      REXLOG_INFO("Player menu: every controller back in connection order");
    }
    if (close) Close();
  }

  void DrawColumns(ImDrawList* dl, ImVec2 a, ImVec2 b,
                   const std::vector<menu_input::ConnectedDevice>& devices) {
    const float gap = S(18);
    const uint32_t columns = Columns();
    const float col_w = (b.x - a.x - gap * float(columns - 1)) / float(columns);
    for (uint32_t column = 0; column < columns; ++column) {
      const ImVec2 c0{a.x + column * (col_w + gap), a.y}, c1{c0.x + col_w, b.y};
      const bool playing = column < Players();
      dl->AddRectFilled(c0, c1, Rgba(255, 255, 255, playing ? 14 : 8), S(18));
      // Header in the player's colour.
      const ImVec2 h1{c1.x, c0.y + S(56)};
      dl->AddRectFilled(c0, h1, playing ? PlayerColor(column) : Rgba(70, 78, 112), S(18),
                        ImDrawFlags_RoundCornersTop);
      char title[32];
      if (playing) {
        std::snprintf(title, sizeof(title), Tr("Player %u", "Spieler %u"), column + 1);
      } else {
        std::snprintf(title, sizeof(title), "%s", Tr("Not playing", "Spielt nicht mit"));
      }
      const ImVec2 ts = TextSize(BoldFont(), S(26), title);
      Label(dl, BoldFont(), S(26), {(c0.x + c1.x - ts.x) / 2, c0.y + S(12)}, kWhite, title);
      float y = h1.y + S(16);
      bool any = false;
      for (const menu_input::ConnectedDevice& device : devices) {
        if (ColumnOf(device.user) != column) continue;
        any = true;
        const ImVec2 d0{c0.x + S(14), y}, d1{c1.x - S(14), y + S(132)};
        GradientRect(dl, d0, d1, Rgba(52, 62, 120), Rgba(28, 34, 76), S(14));
        dl->AddRect(d0, d1, device.reassigned ? kGold : Rgba(255, 255, 255, 50), S(14), 0,
                    device.reassigned ? S(2.5f) : S(1.5f));
        DrawDeviceIcon(dl, {(d0.x + d1.x) / 2, d0.y + S(44)}, S(92), device.keyboard,
                       Rgba(225, 230, 245));
        std::string name = device.keyboard ? Tr("Keyboard", "Tastatur")
                           : device.name.empty() ? Tr("Controller", "Controller")
                                                 : device.name;
        const float wrap = d1.x - d0.x - S(20);
        dl->PushClipRect(d0, d1, true);
        const ImVec2 ns = TextSize(BoldFont(), S(18), name, wrap);
        Label(dl, BoldFont(), S(18), {ns.x < wrap ? (d0.x + d1.x - ns.x) / 2 : d0.x + S(10),
                                      d0.y + S(84)},
              kWhite, name, wrap);
        dl->PopClipRect();
        // Arrows: this card moves with left / right.
        Label(dl, BoldFont(), S(26), {d0.x + S(8), d0.y + S(30)}, Rgba(255, 255, 255, 110), "<");
        Label(dl, BoldFont(), S(26), {d1.x - S(22), d0.y + S(30)}, Rgba(255, 255, 255, 110), ">");
        y = d1.y + S(12);
        if (y > c1.y - S(140)) break;
      }
      if (!any) {
        const char* none = Tr("No controller", "Kein Controller");
        const ImVec2 ns = TextSize(BoldFont(), S(19), none);
        Label(dl, BoldFont(), S(19), {(c0.x + c1.x - ns.x) / 2, h1.y + S(28)},
              Rgba(205, 214, 238, 140), none);
      }
    }
  }

  std::function<void()> on_done_;
  bool done_ = false;
  bool first_frame_ = true;
  bool waiting_for_release_ = true;
  Clock::time_point open_time_ = Clock::now();
  std::unordered_map<uint64_t, PadState> pads_;  // by device
};

// UI thread only.
std::unique_ptr<PlayerMenuDialog> g_menu;
rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;

void OpenPlayerMenu() {
  if (g_menu || !g_drawer || menu_input::MenuOpen()) return;
  g_menu = std::make_unique<PlayerMenuDialog>(g_drawer, [] {
    // The dialog closes inside its own OnDraw; destroy it afterwards.
    g_app_context->CallInUIThreadDeferred([] { g_menu.reset(); });
  });
}

}  // namespace

void RegisterPlayerMenu(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context) {
  g_drawer = drawer;
  g_app_context = app_context;
  menu_input::SetButtonHandler(menu_input::ButtonAction::kPlayerMenu, [](DeviceId, uint32_t) {
    if (g_app_context) g_app_context->CallInUIThread(OpenPlayerMenu);
  });
  rex::ui::RegisterBind("bind_player_menu", "F9",
                        "Open or close the player menu (which controller plays as which player)",
                        [] {
                          if (g_menu) {
                            g_menu->Close();
                          } else {
                            OpenPlayerMenu();
                          }
                        });
}

void ShutdownPlayerMenu() { g_menu.reset(); }

void SetPlayerMenuExtraPlayers(int extras) {
  g_extra_players.store(std::clamp(extras, 0, 2), std::memory_order_relaxed);
  // The controllers in connection order: the third one is player 3 (Core of Light #183).
  const portal::PlayerColumns cols{std::clamp(extras, 0, 2)};
  std::array<uint32_t, rex::input::kMaxGuestUsers> users{};
  for (uint32_t slot = 0; slot < users.size(); ++slot) users[slot] = cols.UserOfSlot(slot);
  menu_input::SetSlotUsers(users);
}

void SetPlayerMenuThirdPlayer(bool on) {
  // A game that set four players and then this (code review 2026-12-09) keeps them.
  if (on && g_extra_players.load(std::memory_order_relaxed) == 2) return;
  SetPlayerMenuExtraPlayers(on ? 1 : 0);
}

bool UserPlays(uint32_t user) {
  const portal::PlayerColumns cols = Cols();
  return cols.ColumnOf(user) < cols.Players();
}

bool SilentForGame(uint32_t user, bool put_there, bool other_plays) {
  return Cols().SilentForGame(user, put_there, other_plays);
}

uint32_t GuestPlaceOfUser(uint32_t user, uint32_t taken) { return Cols().GuestPlace(user, taken); }

uint32_t PlayerIndexOfUser(uint32_t user) {
  const portal::PlayerColumns cols = Cols();
  const uint32_t column = cols.ColumnOf(user);
  return column < cols.Players() ? column : user;
}

Setting PlayerMenuSetting() {
  Setting s;
  s.en = "Open the player menu";
  s.de = "Spieler-Men\xC3\xBC \xC3\xB6" "ffnen";
  s.help_en = "Which controller plays as which player (also with its button combination, F9 on the keyboard).";
  s.help_de =
      "Welcher Controller welcher Spieler ist (auch mit seiner Tastenkombination, F9 auf der "
      "Tastatur).";
  s.action = [] { OpenPlayerMenu(); };
  return s;
}

void AddSwapWheelSettings(SettingsPage& page) {
  Setting button{
      "portal_swap_wheel_buttons", "Swap wheel", "Tauschrad",
      "Hold the button and a wheel with eight Skylanders comes up: point at one with the right stick and let go, and "
      "it takes the place of yours. The others play on. Pinned Skylanders (R3 under Recent in the portal menu) keep "
      "their place, the rest are the ones you played last.\n"
      "\n"
      "Left and right on the D-pad turn the page. The rows below say which pages there are, and one without anything on "
      "it doesn't show up.\n"
      "\n"
      "The game no longer sees the button you choose here.",
      "Halte die Taste, und ein Rad mit acht Skylandern erscheint: Zeig mit dem rechten Stick auf einen und lass "
      "los, dann kommt er anstelle von deinem aufs Portal. Die anderen spielen weiter. Angepinnte Skylander (R3 "
      "unter Zuletzt im Portal-Men\xC3\xBC) behalten ihren Platz, der Rest sind die zuletzt gespielten.\n"
      "\n"
      "Links und rechts auf dem Steuerkreuz bl\xC3\xA4ttern um. Welche Seiten es gibt, sagen die Zeilen darunter, und "
      "leere Seiten erscheinen nicht.\n"
      "\n"
      "Das Spiel sieht die Taste, die du hier w\xC3\xA4hlst, nicht mehr.",
      {{"", "Off", "Aus"},
       {"lb", "LB", "LB"},
       {"rb", "RB", "RB"},
       {"ls", "L3 (press the left stick)", "L3 (linken Stick dr\xC3\xBC" "cken)"},
       {"rs", "R3 (press the right stick and tilt it)", "R3 (rechten Stick dr\xC3\xBC" "cken und neigen)"}}};
  button.buttons = true;
  Setting second = button;
  second.cvar = "portal_swap_wheel_beside_buttons";
  second.en = "Second wheel";
  second.de = "Zweites Tauschrad";
  second.help_en =
      "A wheel with a button of its own for what stands beside your Skylander: magic items, and traps, vehicles or sidekicks in the "
      "games that have them. The first wheel then only has Skylanders.\n"
      "\n"
      "The game no longer sees the button you choose here. In SuperChargers and Imaginators RB is also the button to talk to somebody.";
  second.help_de =
      "Ein Rad mit eigener Taste f\xC3\xBCr alles, was neben deinem Skylander steht: magische Gegenst\xC3\xA4nde und, je nach Spiel, "
      "Fallen, Fahrzeuge oder Sidekicks. Im ersten Rad sind dann nur noch Skylander.\n"
      "\n"
      "Das Spiel sieht die Taste, die du hier w\xC3\xA4hlst, nicht mehr. In SuperChargers und Imaginators sprichst du mit RB auch "
      "jemanden an.";
  page.settings.push_back(std::move(button));
  page.settings.push_back(std::move(second));
  page.settings.push_back(
      {"portal_swap_wheel_place", "Swap wheel position", "Position des Tauschrads",
       "Above your Skylander, or at your health bar. If the game doesn't say where your Skylander is, the health "
       "bar is used.",
       "\xC3\x9C" "ber deinem Skylander oder an deiner Lebensleiste. Wo das Spiel nicht sagt, wo dein Skylander ist, "
       "erscheint es an der Lebensleiste.",
       {{"skylander", "Above the Skylander", "\xC3\x9C" "ber dem Skylander"},
        {"bar", "Health bar", "Lebensleiste"}}});
  page.settings.push_back(
      {"portal_swap_wheel_elements", "Wheel: elements", "Rad: Elemente",
       "A page of the swap wheel for every element, with the eight Skylanders you have played the longest.",
       "Eine Seite im Tauschrad f\xC3\xBCr jedes Element, mit den acht Skylandern, die du am l\xC3\xA4ngsten "
       "gespielt hast."});
  page.settings.push_back({"portal_swap_wheel_items", "Wheel: magic items", "Rad: Magische Gegenst\xC3\xA4nde",
                           "Pages of the swap wheel with your magic items.",
                           "Seiten im Tauschrad mit deinen magischen Gegenst\xC3\xA4nden."});
  // Only where the game has something of the kind: Spyro's Adventure has none, and a vehicle holds up Imaginators' story.
  const std::string games = REXCVAR_GET(portal_menu_games);
  const auto has = [&](const char* game) { return games.find(game) != std::string::npos; };
  if (has("Imaginators")) {
  } else if (has("SuperChargers")) {
    page.settings.push_back({"portal_swap_wheel_companions", "Wheel: vehicles", "Rad: Fahrzeuge",
                             "Pages of the swap wheel with your vehicles.", "Seiten im Tauschrad mit deinen Fahrzeugen."});
  } else if (has("Trap Team")) {
    page.settings.push_back({"portal_swap_wheel_companions", "Wheel: traps", "Rad: Fallen",
                             "Pages of the swap wheel with your traps, the villain's name in the middle.",
                             "Seiten im Tauschrad mit deinen Fallen, der Name des Schurken steht in der Mitte."});
  } else if (has("Giants") || has("Swap Force")) {
    page.settings.push_back({"portal_swap_wheel_companions", "Wheel: sidekicks", "Rad: Sidekicks",
                             "Pages of the swap wheel with your sidekicks.", "Seiten im Tauschrad mit deinen Sidekicks."});
  }
  page.settings.push_back(
      {"portal_swap_row", "Swap preview", "Tausch-Vorschau",
       "Three Skylanders you can swap to, small above your health bar.",
       "Drei Skylander zum Wechseln, klein \xC3\xBC" "ber deiner Lebensleiste.",
       {{"", "Off", "Aus"},
        {"swap", "After a swap", "Nach einem Wechsel"},
        {"always", "Always", "Immer"}}});
  page.settings.push_back(
      {"portal_swap_row_from", "Preview shows", "Vorschau zeigt",
       "The ones you played last, or the ones you pinned yourself: R3 under Recent in the portal menu.",
       "Die zuletzt gespielten oder die, die du selbst angepinnt hast: R3 unter Zuletzt im Portal-Men\xC3\xBC.",
       {{"recent", "Recently played", "Zuletzt gespielt"},
        {"pinned", "Pinned", "Angepinnte"}}});
}

}  // namespace skylanders
