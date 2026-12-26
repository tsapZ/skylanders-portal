#include "portal_rex/run_shop.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <functional>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/system/system_link.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/windowed_app_context.h>

#include "portal/shop_page.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/menu_parts.h"
#include "portal_rex/player_menu.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/quiet_mouse.h"
#include "portal_rex/run_rules.h"
#include "portal_rex/run_seller.h"
#include "portal_rex/run_shop_look.h"

namespace skylanders::run {
namespace {

using Clock = std::chrono::steady_clock;
using portal::run::ShopPage;

float Seconds(Clock::time_point since) { return std::chrono::duration<float>(Clock::now() - since).count(); }

// The guest user that plays as this player (0-3).
uint32_t UserOfPlayer(uint32_t player) {
  for (uint32_t user = 0; user < rex::input::kMaxGuestUsers; ++user) {
    if (UserPlays(user) && PlayerIndexOfUser(user) == player) return user;
  }
  return player;
}

struct Pressed {
  int move = 0;
  bool buy = false, close = false;
  bool any() const { return move != 0 || buy || close; }
};

class PadEdges {
 public:
  Pressed Read(const rex::input::X_INPUT_GAMEPAD& pad) {
    const uint16_t buttons = pad.buttons;
    const float x = float(int16_t(pad.thumb_lx)) / 32767.0f;
    const bool left = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_LEFT) || x < -0.55f;
    const bool right = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT) || x > 0.55f;
    const auto pressed = [&](uint16_t bit) { return (buttons & bit) && !(before_ & bit); };
    Pressed out;
    out.move = (right && !right_ ? 1 : 0) - (left && !left_ ? 1 : 0);
    out.buy = pressed(rex::input::X_INPUT_GAMEPAD_A);
    out.close = pressed(rex::input::X_INPUT_GAMEPAD_B);
    before_ = buttons;
    left_ = left;
    right_ = right;
    return out;
  }

 private:
  uint16_t before_ = 0;
  bool left_ = false, right_ = false;
};

class ShopDialog final : public rex::ui::ImGuiDialog {
 public:
  ShopDialog(rex::ui::ImGuiDrawer* drawer, uint32_t player, uint32_t visit, std::function<void()> on_done)
      : ImGuiDialog(drawer), player_(player), user_(UserOfPlayer(player)), visit_(visit), on_done_(std::move(on_done)) {
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close("another menu"); });
    held_ = menu_draw::HoldGameStill();
    if (!held_) menu_input::SetMenuOwner(user_);  // the others play on
    // The purse is the whole run's: only the player who talked to the seller spends from it, with the mouse too. The
    // controllers are found by the player, so there is no opener to name.
    menu_input::SetMenuSteeredBy(user_, {}, menu_input::KeyboardUser() == user_);
    Look();
    REXLOG_INFO("Shop: opened for player {}, {} offer(s), {} coins, game {}", player_ + 1, page_.cards().size(), page_.coins(),
                held_ ? "paused" : "plays on");
  }

  ~ShopDialog() override {
    if (!done_) menu_input::SetMenuOpen(false);
    Release();
  }

  void Close(const char* why) {
    if (done_) return;
    done_ = true;
    REXLOG_INFO("Shop: closed ({})", why);
    SellerClosed(player_, visit_);
    Release();
    menu_input::SetMenuOpen(false);
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    if (!SellerHolds(player_, visit_)) {
      Close("the seller's visit is over");
      return;
    }
    if (Seconds(used_) * 1000 >= float(portal::run::SellerDesk::kTimeoutMs)) {
      Close("not used");
      return;
    }
    if (Seconds(looked_) >= 0.5f) Look();  // another player's purchase, in another copy of the game too
    const QuietMouse quiet_mouse(io, !menu_input::KeyboardSteersMenu());
    const Pressed pressed = ReadInput(io);
    if (pressed.any()) {
      used_ = Clock::now();
      SellerUsed(player_, visit_);
    }
    if (pressed.close) {
      Close("by the player");
      return;
    }
    if (pressed.move != 0) {
      page_.Move(pressed.move);
      told_ = {};
    }
    if (pressed.buy) Buy();

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##run_shop", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    menu_draw::ShopLook look;
    look.page = &page_;
    look.german = menu_draw::GermanText();
    look.before_first = !AnyLevelFinished();
    look.opens_in = opens_in_;
    look.player = SeveralPlay() ? int(player_) : -1;
    if (told_ != Clock::time_point{} && Seconds(told_) < 3.5f) {
      look.joined = joined_;
      look.failed = joined_.empty();
    }
    look.refused = std::max(0.0f, 1.0f - Seconds(refused_) / 0.35f);
    const menu_draw::ShopHit hit = menu_draw::DrawShopPage(dl, io.DisplaySize, look);
    menu_draw::FadeVertices(dl, first_vertex, Seconds(opened_) / 0.15f);
    ImGui::End();

    if (hit.over != ShopPage::kNone && hit.over != page_.chosen()) {
      page_.Point(hit.over);
      told_ = {};
    }
    if (hit.over != ShopPage::kNone || hit.buy) {
      used_ = Clock::now();
      SellerUsed(player_, visit_);
    }
    if (hit.close) Close("by the player");
    else if (hit.buy) Buy();
  }

 private:
  // What the run has now.
  void Look() {
    looked_ = Clock::now();
    std::vector<std::string> stock;
    for (SellerWare& ware : SellerWares()) stock.push_back(std::move(ware.skylander));
    const Choices now = CurrentChoices();
    opens_in_ = now.shop_in;
    page_.Update(stock, now.coins, portal::run::kShopPrice);
  }

  void Buy() {
    switch (page_.Accept()) {
      case ShopPage::Press::kNothing:
        return;
      case ShopPage::Press::kTooFew:
        refused_ = Clock::now();
        told_ = {};
        return;
      case ShopPage::Press::kBuy:
        break;
    }
    const std::string name = page_.chosen_name();
    const bool bought = run::Buy(name);
    REXLOG_INFO("Shop: player {} {} {}", player_ + 1, bought ? "bought" : "couldn't buy", name);
    joined_ = bought ? name : std::string();
    told_ = Clock::now();
    Look();
  }

  Pressed ReadInput(const ImGuiIO&) {
    Pressed out;
    bool released = true, keyboard = true;
    // Only the player who talked to the seller; a co-op guest too.
    for (const auto id : menu_input::PadsOfUser(user_)) {
      const auto pad = menu_input::ReadPad(id);
      if (!pad) continue;
      keyboard = false;
      released = released && uint16_t(pad->buttons) == 0;
      const Pressed read = pads_[uint64_t(id)].Read(*pad);
      if (waiting_for_release_) continue;
      if (read.any()) menu_draw::UseKeyboardHints(false);
      out.move += read.move;
      out.buy |= read.buy;
      out.close |= read.close;
    }
    if (waiting_for_release_) {
      // Whoever holds the button that opened the page doesn't buy with it.
      if (released) waiting_for_release_ = false;
      return {};
    }
    // The keys when the keyboard is his or he has no controller; Esc always, so nobody at this PC gets stuck.
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      keyboard |= device.keyboard && device.user == user_;
    }
    Pressed keys;
    if (keyboard) {
      keys.move = (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) ? 1 : 0) - (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) ? 1 : 0);
      keys.buy = ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false);
    }
    keys.close = ImGui::IsKeyPressed(ImGuiKey_Escape, false);
    if (keys.any()) menu_draw::UseKeyboardHints(true);
    out.move += keys.move;
    out.buy |= keys.buy;
    out.close |= keys.close;
    return out;
  }

  static bool SeveralPlay() {
    uint32_t users = 0;
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (UserPlays(device.user)) users |= 1u << device.user;
    }
    return (users & (users - 1)) != 0 || rex::system::system_link::enabled();
  }

  void Release() {
    if (held_) menu_draw::ReleaseGameStill();
    held_ = false;
  }

  const uint32_t player_, user_, visit_;
  std::function<void()> on_done_;
  ShopPage page_;
  uint32_t opens_in_ = 0;  // ShopLook::opens_in
  bool held_ = false, done_ = false, first_frame_ = true, waiting_for_release_ = true;
  std::unordered_map<uint64_t, PadEdges> pads_;  // by device
  std::string joined_;                           // of the last purchase; empty: it failed
  Clock::time_point opened_ = Clock::now(), used_ = Clock::now(), looked_, told_, refused_;
};

// UI thread only.
std::unique_ptr<ShopDialog> g_page;
rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;

void Open(uint32_t player, uint32_t visit) {
  if (!g_drawer) return;
  // With a friend's own copy linked, both games hear the press: only the PC the player sits at shows the page.
  if (rex::system::system_link::enabled() && !menu_input::LocalDeviceOfUser(UserOfPlayer(player))) return;
  if (g_page || menu_input::MenuOpen()) {
    REXLOG_INFO("Shop: not now, another menu is open");
    SellerClosed(player, visit);
    return;
  }
  g_page = std::make_unique<ShopDialog>(g_drawer, player, visit, [] {
    // The dialog closes inside its own OnDraw; destroy it afterwards.
    g_app_context->CallInUIThreadDeferred([] { g_page.reset(); });
  });
}

}  // namespace

void RegisterShopPage(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context) {
  g_drawer = drawer;
  g_app_context = app_context;
}

void ShutdownShopPage() {
  g_page.reset();
  g_drawer = nullptr;
}

void OpenShopPage(uint32_t player, uint32_t visit) {
  if (g_app_context) g_app_context->CallInUIThread([player, visit] { Open(player, visit); });
  else SellerClosed(player, visit);
}

}  // namespace skylanders::run
