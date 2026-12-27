#include "portal_rex/achievements_ui.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <deque>
#include <fstream>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <unordered_map>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/runtime.h>
#include <rex/system/achievement_manager.h>
#include <rex/system/kernel_state.h>
#include <rex/system/util/xdbf_utils.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/overlay/achievement_icon_cache.h>
#include <rex/ui/overlay/achievement_notification.h>
#include <rex/ui/windowed_app_context.h>

#include "portal/soul_gem_view.h"
#include "portal/texts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_look.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/run_rules.h"
#include "portal_rex/soul_gems.h"
#include "portal_rex/title_icon.h"
#include "portal_rex/utf8_path.h"

// The owner's wish (2026-11-03): the cheats can be hidden completely. Off, every CheatSetting row
// leaves the Extras page and is switched off (ShowCheatsSetting, SwitchCheatsOffIfHidden).
REXCVAR_DEFINE_BOOL(show_cheats, true, "Extras",
                    "List the cheats on the Extras page; off also switches them all off");
REXCVAR_DEFINE_BOOL(cheats_pause_achievements, true, "Extras",
                    "While a cheat is on, achievements don't unlock; off lets them unlock with cheats on too");
// Read by the games' own hooks where a Skylander earns gold, XP or Gearbits (CheatGoldMultiplier,
// CheatXpMultiplier, CheatGearbitMultiplier); only the games that have such a hook list the rows.
REXCVAR_DEFINE_INT32(cheat_gold_multiplier, 1, "Extras",
                     "Gold your Skylanders pick up is multiplied by this (1 = as the game gives it)");
REXCVAR_DEFINE_INT32(cheat_xp_multiplier, 1, "Extras",
                     "XP your Skylanders pick up is multiplied by this (1 = as the game gives it)");
REXCVAR_DEFINE_INT32(cheat_gearbit_multiplier, 1, "Extras",
                     "Gearbits you pick up are multiplied by this (1 = as the game gives them), not in a run");

namespace skylanders {
namespace {

using namespace menu_draw;
using Clock = std::chrono::steady_clock;
using rex::system::AchievementEvent;
using rex::system::AchievementInfo;

const char* Tr(const char* en, const char* de) { return texts::Pick(GermanText(), en, de); }

ImTextureID IconTexture(rex::ui::AchievementIconCache& cache, const AchievementInfo& a) {
  return reinterpret_cast<ImTextureID>(cache.GetIcon(a));
}

// ---- The pop-up -----------------------------------------------------------------------------
// Like the Xbox 360's: a round icon in the bottom middle opens sideways into a dark bar, holds,
// and closes again. Queued, one at a time.

constexpr float kOpenSeconds = 0.35f, kHoldSeconds = 4.6f, kCloseSeconds = 0.35f;
constexpr float kToastSeconds = kOpenSeconds + kHoldSeconds + kCloseSeconds;

class AchievementToast final : public rex::ui::AchievementNotificationDialog {
 public:
  AchievementToast(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer,
                   rex::Runtime* runtime)
      : AchievementNotificationDialog(drawer), icons_(immediate_drawer, runtime) {
    // Registered only while there is something to show, as the SDK's own toast (ReXApp adds it
    // again on every event): a registered dialog makes the presenter paint from the UI thread.
    drawer->RemoveDialog(this);
  }

  void Push(const AchievementEvent& event) override {
    std::lock_guard<std::mutex> lock(mutex_);
    queue_.push_back({event, std::nullopt});
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    const auto now = Clock::now();
    Pending toast;
    float age = 0;
    {
      std::lock_guard<std::mutex> lock(mutex_);
      while (!queue_.empty()) {
        if (!queue_.front().since) queue_.front().since = now;
        age = std::chrono::duration<float>(now - *queue_.front().since).count();
        if (age < kToastSeconds) break;
        queue_.pop_front();
      }
      if (queue_.empty()) {
        imgui_drawer()->RemoveDialog(this);
        return;
      }
      toast = queue_.front();
    }
    SetScale(io.DisplaySize.y / 1080.0f);
    // How far the bar is open: 0 = only the round icon, 1 = full width.
    float open = 1;
    if (age < kOpenSeconds) open = age / kOpenSeconds;
    if (age > kToastSeconds - kCloseSeconds) open = (kToastSeconds - age) / kCloseSeconds;
    open = std::clamp(open, 0.0f, 1.0f);
    open = open * open * (3 - 2 * open);
    const float alpha = std::clamp(std::min(age, kToastSeconds - age) / 0.15f, 0.0f, 1.0f);

    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##achievement_toast", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;

    const AchievementInfo& a = toast.event.achievement;
    const char* title = Tr("Achievement unlocked", "Erfolg freigeschaltet");
    char line[512];
    std::snprintf(line, sizeof(line), "%uG - %s", unsigned(a.gamerscore), a.label.c_str());
    const float h = S(84), icon_r = h / 2;
    const float text_w =
        std::max(TextSize(BoldFont(), S(20), title).x, TextSize(BoldFont(), S(26), line).x);
    const float full_w = std::min(io.DisplaySize.x * 0.9f, h + S(28) + text_w + S(36));
    const float w = h + (full_w - h) * open;
    const float cx = io.DisplaySize.x / 2, top = io.DisplaySize.y * 0.82f;
    const ImVec2 p0{cx - w / 2, top}, p1{cx + w / 2, top + h};
    // The bar: near-black with a soft light edge, like the 360's.
    dl->AddRectFilled({p0.x, p0.y + S(5)}, {p1.x, p1.y + S(5)}, Rgba(0, 0, 0, 110), h / 2);
    GradientRect(dl, p0, p1, Rgba(62, 64, 70, 240), Rgba(22, 23, 27, 245), h / 2);
    dl->AddRect(p0, p1, Rgba(255, 255, 255, 60), h / 2, 0, S(1.5f));
    // The icon in its ring at the left end.
    const ImVec2 ic{p0.x + icon_r, p0.y + icon_r};
    dl->AddCircleFilled(ic, icon_r - S(6), Rgba(18, 18, 22), 48);
    if (ImTextureID t = IconTexture(icons_, a)) {
      const float r = icon_r - S(12);
      dl->AddImageRounded(t, {ic.x - r, ic.y - r}, {ic.x + r, ic.y + r}, {0, 0}, {1, 1},
                          IM_COL32_WHITE, r);
    } else {
      const ImVec2 ts = TextSize(TitleFont(), S(34), "G");
      Label(dl, TitleFont(), S(34), {ic.x - ts.x / 2, ic.y - ts.y / 2}, kWhite, "G");
    }
    dl->AddCircle(ic, icon_r - S(6), Rgba(120, 200, 90), 48, S(3));
    // The text, shown once the bar has opened far enough for it.
    if (open > 0.6f) {
      const float x = p0.x + h + S(14);
      dl->PushClipRect({x, p0.y}, {p1.x - S(18), p1.y}, true);
      Label(dl, BoldFont(), S(20), {x, p0.y + S(12)}, Rgba(200, 204, 214), title);
      Label(dl, BoldFont(), S(26), {x, p0.y + S(38)}, kWhite, line);
      dl->PopClipRect();
    }
    FadeVertices(dl, first_vertex, alpha);
    ImGui::End();
  }

 private:
  struct Pending {
    AchievementEvent event;
    std::optional<Clock::time_point> since;
  };
  std::mutex mutex_;
  std::deque<Pending> queue_;
  rex::ui::AchievementIconCache icons_;
};

// ---- The list -------------------------------------------------------------------------------

struct Edges {
  bool up = false, down = false, page_up = false, page_down = false, close = false;
  bool switch_page = false;  // Y: the achievements or the Soul Gems
};

// Edges and key repeat for one controller.
class PadEdges {
 public:
  Edges Read(const rex::input::X_INPUT_GAMEPAD& pad) {
    Edges e;
    const uint16_t buttons = pad.buttons;
    auto pressed = [&](uint16_t bit) { return (buttons & bit) && !(prev_ & bit); };
    const float ly = float(int16_t(pad.thumb_ly)) / 32767.0f;
    const bool up = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_UP) || ly > 0.55f;
    const bool down = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_DOWN) || ly < -0.55f;
    const auto now = Clock::now();
    auto repeat = [&](bool held, bool& was, Clock::time_point& next) {
      bool fire = false;
      if (held && !was) {
        fire = true;
        next = now + std::chrono::milliseconds(380);
      } else if (held && now >= next) {
        fire = true;
        next = now + std::chrono::milliseconds(90);
      }
      was = held;
      return fire;
    };
    e.up = repeat(up, up_, up_next_);
    e.down = repeat(down, down_, down_next_);
    e.page_up = pressed(rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER);
    e.page_down = pressed(rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER);
    e.switch_page = pressed(rex::input::X_INPUT_GAMEPAD_Y);
    e.close = pressed(rex::input::X_INPUT_GAMEPAD_B) || pressed(rex::input::X_INPUT_GAMEPAD_BACK) ||
              pressed(rex::input::X_INPUT_GAMEPAD_START);
    prev_ = buttons;
    return e;
  }

  static bool Released(const rex::input::X_INPUT_GAMEPAD& pad) {
    return uint16_t(pad.buttons) == 0 && pad.left_trigger < 30 && pad.right_trigger < 30;
  }

 private:
  uint16_t prev_ = 0;
  bool up_ = false, down_ = false;
  Clock::time_point up_next_, down_next_;
};

// "21.10.2026" / "10/21/2026" from a FILETIME.
std::string UnlockDate(uint64_t filetime) {
  if (!filetime) return {};
  const std::time_t t = std::time_t(filetime / 10000000ull - 11644473600ull);
  std::tm tm{};
#if defined(_WIN32)
  localtime_s(&tm, &t);
#else
  localtime_r(&t, &tm);
#endif
  char text[32];
  if (GermanText()) {
    std::snprintf(text, sizeof(text), "%02d.%02d.%04d", tm.tm_mday, tm.tm_mon + 1, tm.tm_year + 1900);
  } else {
    std::snprintf(text, sizeof(text), "%02d/%02d/%04d", tm.tm_mon + 1, tm.tm_mday, tm.tm_year + 1900);
  }
  return text;
}

// The Soul Gem page (Core of Light #214: "are they viewable in game?"): the page and the save last shown, kept for
// the next opening in this session. UI thread.
bool g_show_gems = false;
std::string g_gem_slot_label;

// `text` cut with "..." to fit `width`.
std::string FitText(ImFont* font, float size, const std::string& text, float width) {
  if (TextSize(font, size, text).x <= width) return text;
  std::string out = text;
  while (!out.empty()) {
    // One whole UTF-8 character: its continuation bytes, then its lead byte.
    while (!out.empty() && (static_cast<unsigned char>(out.back()) & 0xC0) == 0x80) out.pop_back();
    if (!out.empty()) out.pop_back();
    if (TextSize(font, size, out + "...").x <= width) return out + "...";
  }
  return out;
}

class AchievementsMenu final : public rex::ui::ImGuiDialog {
 public:
  AchievementsMenu(rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer,
                   rex::Runtime* runtime, rex::system::AchievementManager* manager,
                   std::function<void()> on_done)
      : ImGuiDialog(drawer), icons_(immediate_drawer, runtime), on_done_(std::move(on_done)) {
    for (const AchievementInfo& a : manager->ListAchievements()) {
      Row row{a, manager->IsUnlocked(a.id), manager->GetUnlockTime(a.id)};
      rows_.push_back(std::move(row));
    }
    // Unlocked first (newest on top), then the rest in the game's order.
    std::stable_sort(rows_.begin(), rows_.end(), [](const Row& x, const Row& y) {
      if (x.unlocked != y.unlocked) return x.unlocked;
      return x.unlocked && x.time > y.time;
    });
    // The Soul Gems as the game's saves hold them (soul_gems.h CacheSoulGems; nothing in a game without the cache).
    if (const std::optional<portal::SoulGemCache> cache = CurrentSoulGems(); cache && !cache->all.empty()) {
      gems_ = portal::BuildSoulGemView(*cache);
      // The save shown last, else the one with the most finds.
      for (size_t i = 0; i < gems_->slots.size(); ++i) {
        if (gems_->slots[i].label == g_gem_slot_label) {
          gem_slot_ = i;
          break;
        }
        if (gems_->slots[i].count > gems_->slots[gem_slot_].count) gem_slot_ = i;
      }
      // Kept from now on, also when the player never switches (code review 2026-12-08: else a save with more finds
      // later took its place at the next opening).
      if (!gems_->slots.empty()) g_gem_slot_label = gems_->slots[gem_slot_].label;
      show_gems_ = g_show_gems;
    }
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close(); });
    REXLOG_INFO("Achievements: list opened ({} of {} unlocked{})", Unlocked(), rows_.size(),
                gems_ ? ", Soul Gems page" : "");
  }

  ~AchievementsMenu() override {
    if (!done_) menu_input::SetMenuOpen(false);
  }

  void Close() {
    if (done_) return;
    done_ = true;
    menu_input::SetMenuOpen(false);
    REXLOG_INFO("Achievements: list closed");
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    SetScale(io.DisplaySize.y / 1080.0f);
    HandleInput();
    if (done_) return;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    if (first_frame_) {
      ImGui::SetNextWindowFocus();
      first_frame_ = false;
    }
    ImGui::Begin("##achievements_menu", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                     ImGuiWindowFlags_NoBackground | ImGuiWindowFlags_NoSavedSettings |
                     ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoScrollWithMouse);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const int first_vertex = dl->VtxBuffer.Size;
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    const char* title = show_gems_ ? Tr("Soul Gems", "Seelensteine") : Tr("Achievements", "Erfolge");
    const MenuPage page = DrawMenuPage(dl, W, H, title, S(1500));
    // The totals at the top right.
    char summary[160];
    if (show_gems_) {
      GemSummary(summary, sizeof(summary));
    } else {
      unsigned score = 0, total = 0;
      for (const Row& r : rows_) {
        total += r.info.gamerscore;
        if (r.unlocked) score += r.info.gamerscore;
      }
      std::snprintf(summary, sizeof(summary), Tr("%zu of %zu  -  %uG of %uG", "%zu von %zu  -  %uG von %uG"),
                    Unlocked(), rows_.size(), score, total);
    }
    const ImVec2 ss = TextSize(BoldFont(), S(24), summary);
    OutlinedLabel(dl, BoldFont(), S(24), {page.b.x - ss.x, NewLook() ? CapCentredY(S(68) + S(29) * 0.85f, S(24)) : page.a.y - S(66)},
                  kWhite, summary, S(1.5f));

    const ImVec2 l0 = page.a, l1 = page.b;
    page_classic_ = page.classic;
    if (show_gems_) {
      DrawGems(dl, l0, l1);
    } else {
      DrawList(dl, l0, l1);
    }
    float x = page.hints.x;
    const float y = page.hints.y;
    const int first_hint = dl->VtxBuffer.Size;
    if (!show_gems_ || gem_max_scroll_ > 0) {
      x += Hint(dl, {x, y}, Tr("Up / Down", "Hoch / Runter"), kHintGrey, Tr("Scroll", "Bl\xC3\xA4ttern"), false);
    }
    if (!show_gems_) {
      x += Hint(dl, {x, y}, "LB / RB", kHintGrey, Tr("Page", "Seite"), false, "PgUp / PgDn");
    } else if (gems_->slots.size() > 1) {
      x += Hint(dl, {x, y}, "LB / RB", kHintGrey, Tr("Save", "Spielstand"), false, "PgUp / PgDn");
    }
    if (gems_) {
      x += Hint(dl, {x, y}, "Y", kYellow, show_gems_ ? Tr("Achievements", "Erfolge") : Tr("Soul Gems", "Seelensteine"),
                true, "P");
    }
    x += Hint(dl, {x, y}, "B", kBackRed, Tr("Close", "Schlie\xC3\x9F" "en"), true, "Esc");
    CentreHints(dl, page, first_hint, x);
    FadeVertices(dl, first_vertex, std::chrono::duration<float>(Clock::now() - open_time_).count() / 0.15f);
    ImGui::End();
  }

 private:
  struct Row {
    AchievementInfo info;
    bool unlocked = false;
    uint64_t time = 0;
  };

  size_t Unlocked() const {
    return size_t(std::count_if(rows_.begin(), rows_.end(), [](const Row& r) { return r.unlocked; }));
  }

  void HandleInput() {
    Edges e;
    bool released = true;
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (!device.pollable || device.guest) continue;  // the co-op guest steers none of the host's screens
      const auto pad = menu_input::ReadPad(device.id);
      if (!pad) continue;
      released = released && PadEdges::Released(*pad);
      const Edges r = pads_[uint64_t(device.id)].Read(*pad);
      if (waiting_for_release_) continue;
      if (r.up || r.down || r.page_up || r.page_down || r.close || r.switch_page) UseKeyboardHints(device.keyboard);
      e.up |= r.up;
      e.down |= r.down;
      e.page_up |= r.page_up;
      e.page_down |= r.page_down;
      e.close |= r.close;
      e.switch_page |= r.switch_page;
    }
    if (waiting_for_release_) {
      if (released) waiting_for_release_ = false;
      return;
    }
    e.up |= ImGui::IsKeyPressed(ImGuiKey_UpArrow, true);
    e.down |= ImGui::IsKeyPressed(ImGuiKey_DownArrow, true);
    e.page_up |= ImGui::IsKeyPressed(ImGuiKey_PageUp, true);
    e.page_down |= ImGui::IsKeyPressed(ImGuiKey_PageDown, true);
    e.close |= ImGui::IsKeyPressed(ImGuiKey_Escape, false) ||
               ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    // The keyboard emulation's Y (P) and Tab; the emulation itself can't be polled here (ReadPad).
    e.switch_page |= ImGui::IsKeyPressed(ImGuiKey_P, false) || ImGui::IsKeyPressed(ImGuiKey_Tab, false);
    const float wheel = ImGui::GetIO().MouseWheel;
    if (wheel > 0) e.up = true;
    if (wheel < 0) e.down = true;
    if (e.switch_page && gems_) {
      show_gems_ = g_show_gems = !show_gems_;
      REXLOG_INFO("Achievements: {} shown", show_gems_ ? "Soul Gems" : "achievements");
    }
    if (show_gems_) {
      const size_t saves = gems_->slots.size();
      if (saves > 1 && (e.page_up || e.page_down)) {
        gem_slot_ = (gem_slot_ + (e.page_up ? saves - 1 : 1)) % saves;
        g_gem_slot_label = gems_->slots[gem_slot_].label;
        gem_scroll_ = 0;
      }
      if (e.up) --gem_scroll_;
      if (e.down) ++gem_scroll_;
      gem_scroll_ = std::clamp(gem_scroll_, 0, gem_max_scroll_);
      if (e.close) Close();
      return;
    }
    if (rows_.empty()) {
      if (e.close) Close();
      return;
    }
    const int n = int(rows_.size());
    if (e.up) focus_ = std::max(0, focus_ - 1);
    if (e.down) focus_ = std::min(n - 1, focus_ + 1);
    if (e.page_up) focus_ = std::max(0, focus_ - visible_);
    if (e.page_down) focus_ = std::min(n - 1, focus_ + visible_);
    if (e.close) Close();
  }

  // "Save 4  -  12 of 28": the save shown and its count, the game's own (a level's "one of two" counts once).
  void GemSummary(char* out, size_t size) const {
    if (gems_->slots.empty()) {
      std::snprintf(out, size, Tr("%zu Soul Gems", "%zu Seelensteine"), gems_->all.size());
      return;
    }
    const portal::SoulGemViewSlot& slot = gems_->slots[gem_slot_];
    const std::string name = slot.shared   ? Tr("All saves", "Alle Spielst\xC3\xA4nde")
                             : slot.number ? std::string(Tr("Save ", "Spielstand ")) + std::to_string(slot.number)
                                           : slot.label;
    std::snprintf(out, size, Tr("%s  -  %d of %zu", "%s  -  %d von %zu"), name.c_str(), slot.count,
                  gems_->all.size());
  }

  // The game's Soul Gem Skylanders as round pictures, the shown save's finds bright with a gold ring, "one of two" (a
  // Spyro's Adventure level with two gems, one found: the save can't say which) half bright with a blue ring; as
  // Core of Light's overview draws them. As large as lets the whole list (28 to 41) fit, down to 60 %, then it scrolls.
  void DrawGems(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    if (gems_->slots.empty()) {
      gem_max_scroll_ = 0;
      Label(dl, BoldFont(), S(24), a, kDim,
            Tr("No save yet: the Soul Gems show up once the game has one.",
               "Noch kein Spielstand: Die Seelensteine erscheinen, sobald das Spiel einen hat."));
      return;
    }
    const portal::SoulGemViewSlot& slot = gems_->slots[gem_slot_];
    // The share found, a gold bar across the top.
    const float done = std::min(1.0f, float(slot.count) / float(gems_->all.size()));
    dl->AddRectFilled({a.x, a.y}, {b.x, a.y + S(10)}, Rgba(40, 50, 100), S(5));
    if (done > 0) dl->AddRectFilled({a.x, a.y}, {a.x + (b.x - a.x) * done, a.y + S(10)}, kGold, S(5));
    const int n = int(gems_->all.size());
    const float top = a.y + S(30), width = b.x - a.x;
    float k = 1.0f;
    for (; k > 0.6f; k -= 0.05f) {
      const int cols = std::max(1, int(width / S(150 * k)));
      if (float((n + cols - 1) / cols) * S(150 * k) <= b.y - top) break;
    }
    const float cell_w = S(150 * k), cell_h = S(150 * k), icon = S(96 * k);
    const float name_size = S(18 * std::max(0.8f, k));  // the names stay readable
    const int columns = std::max(1, int(width / cell_w));
    const int rows = (n + columns - 1) / columns;
    const int rows_visible = std::max(1, int((b.y - top) / cell_h));
    gem_max_scroll_ = std::max(0, rows - rows_visible);
    gem_scroll_ = std::clamp(gem_scroll_, 0, gem_max_scroll_);
    const float left = a.x + (width - float(columns) * cell_w) * 0.5f;
    for (int i = gem_scroll_ * columns; i < n && i < (gem_scroll_ + rows_visible) * columns; ++i) {
      const portal::SoulGemSkylander& sky = gems_->all[size_t(i)];
      const int state = size_t(i) < slot.found.size() ? slot.found[size_t(i)] : 0;
      const float x = left + float(i % columns) * cell_w;
      const float y = top + float(i / columns - gem_scroll_) * cell_h;
      const ImVec2 c{x + cell_w * 0.5f, y + S(6 * k) + icon * 0.5f};
      const float r = icon * 0.5f;
      dl->AddCircleFilled(c, r, Rgba(18, 18, 26), 48);
      const ImU32 tint = state == 1 ? kWhite : state == 2 ? Rgba(255, 255, 255, 150) : Rgba(255, 255, 255, 55);
      const ImTextureID picture = sky.has_toy ? FigurePictureTexture(sky.toy, sky.variant) : ImTextureID{};
      if (picture) {
        dl->AddImageRounded(picture, {c.x - r, c.y - r}, {c.x + r, c.y + r}, {0, 0}, {1, 1}, tint, r);
      } else if (!sky.name.empty()) {
        // No picture: Imaginators' Creation Crystal classes ("Sorcerer"), or one not made yet. Its first letter.
        size_t lead = 1;
        while (lead < sky.name.size() && (static_cast<unsigned char>(sky.name[lead]) & 0xC0) == 0x80) ++lead;
        const std::string letter = sky.name.substr(0, lead);
        const ImVec2 ls = TextSize(TitleFont(), r, letter);
        Label(dl, TitleFont(), r, {c.x - ls.x * 0.5f, c.y - ls.y * 0.5f}, tint, letter);
      }
      if (state == 1) dl->AddCircle(c, r, kGold, 48, S(3));
      if (state == 2) dl->AddCircle(c, r, Rgba(90, 150, 230), 48, S(3));
      const ImU32 col = state == 1 ? kWhite : state == 2 ? Rgba(170, 200, 240) : Rgba(130, 140, 175);
      const std::string name = FitText(BoldFont(), name_size, sky.name, cell_w - S(8));
      const float name_y = c.y + r + S(6 * k);
      Label(dl, BoldFont(), name_size, {x + (cell_w - TextSize(BoldFont(), name_size, name).x) * 0.5f, name_y}, col,
            name);
      if (state == 2) {
        const char* maybe = Tr("one of two", "einer von zwei");
        const float ms = S(15 * std::max(0.8f, k));
        Label(dl, BoldFont(), ms, {x + (cell_w - TextSize(BoldFont(), ms, maybe).x) * 0.5f, name_y + name_size},
              Rgba(140, 170, 220), maybe);
      }
    }
    // More below: a small arrow under the grid.
    if (gem_scroll_ < gem_max_scroll_) {
      const float ax = (a.x + b.x) * 0.5f, ay = top + float(rows_visible) * cell_h;
      dl->AddTriangleFilled({ax - S(12), ay}, {ax + S(12), ay}, {ax, ay + S(12)}, kGold);
    }
  }

  void DrawList(ImDrawList* dl, ImVec2 a, ImVec2 b) {
    if (rows_.empty()) {
      Label(dl, BoldFont(), S(24), a, kDim,
            Tr("This game lists no achievements.", "Dieses Spiel hat keine Erfolge."));
      return;
    }
    const float row_h = S(96), gap = S(10);
    visible_ = std::max(1, int((b.y - a.y + gap) / (row_h + gap)));
    if (focus_ < scroll_) scroll_ = focus_;
    if (focus_ >= scroll_ + visible_) scroll_ = focus_ - visible_ + 1;
    scroll_ = std::clamp(scroll_, 0, std::max(0, int(rows_.size()) - visible_));
    const float text_w = b.x - a.x - S(240);
    for (int i = scroll_; i < int(rows_.size()) && i < scroll_ + visible_; ++i) {
      const Row& r = rows_[size_t(i)];
      const float y = a.y + float(i - scroll_) * (row_h + gap);
      const ImVec2 r0{a.x, y}, r1{b.x - S(14), y + row_h};
      const bool focused = i == focus_;
      if (page_classic_) {
        GradientRect(dl, r0, r1, r.unlocked ? Rgba(52, 66, 128, 235) : Rgba(30, 34, 62, 225),
                     r.unlocked ? Rgba(34, 44, 94, 235) : Rgba(22, 24, 46, 225), S(16));
        dl->AddRect(r0, r1, focused ? kGold : Rgba(255, 255, 255, 30), S(16), 0,
                    focused ? S(3) : S(1.5f));
      } else {
        DrawListRow(dl, r0, r1, focused);
      }
      // The icon, greyed while locked.
      const float is = row_h - S(20);
      const ImVec2 i0{r0.x + S(10), r0.y + S(10)}, i1{i0.x + is, i0.y + is};
      dl->AddRectFilled(i0, i1, Rgba(10, 12, 24), S(10));
      if (ImTextureID t = IconTexture(icons_, r.info)) {
        dl->AddImageRounded(t, i0, i1, {0, 0}, {1, 1},
                            r.unlocked ? IM_COL32_WHITE : Rgba(110, 110, 125, 150), S(10));
      }
      const float tx = i1.x + S(18);
      Label(dl, BoldFont(), S(24), {tx, r0.y + S(12)}, r.unlocked ? kWhite : kDim, r.info.label,
            text_w);
      const std::string& text = !r.unlocked && !r.info.unachieved_description.empty()
                                    ? r.info.unachieved_description
                                    : r.info.description;
      dl->PushClipRect({tx, r0.y}, {tx + text_w, r1.y - S(6)}, true);
      Label(dl, BoldFont(), S(18), {tx, r0.y + S(44)}, Rgba(185, 194, 222, r.unlocked ? 255 : 170),
            text, text_w);
      dl->PopClipRect();
      // The gamerscore, and the day it was unlocked.
      char score[16];
      std::snprintf(score, sizeof(score), "%uG", unsigned(r.info.gamerscore));
      const ImVec2 gs = TextSize(TitleFont(), S(28), score);
      Label(dl, TitleFont(), S(28), {r1.x - S(20) - gs.x, r0.y + S(14)},
            r.unlocked ? kGold : Rgba(150, 156, 180), score);
      const std::string when = r.unlocked ? UnlockDate(r.time) : std::string(Tr("Locked", "Gesperrt"));
      const ImVec2 ws = TextSize(BoldFont(), S(17), when);
      Label(dl, BoldFont(), S(17), {r1.x - S(20) - ws.x, r0.y + S(58)}, kDim, when);
    }
    // A scroll bar when not everything fits.
    if (int(rows_.size()) > visible_) {
      const float track = b.y - a.y;
      const float knob = std::max(S(40), track * float(visible_) / float(rows_.size()));
      const float at = (track - knob) * float(scroll_) / float(int(rows_.size()) - visible_);
      dl->AddRectFilled({b.x - S(6), a.y}, {b.x, b.y}, Rgba(255, 255, 255, 20), S(3));
      dl->AddRectFilled({b.x - S(6), a.y + at}, {b.x, a.y + at + knob}, kGold, S(3));
    }
  }

  rex::ui::AchievementIconCache icons_;
  std::function<void()> on_done_;
  std::vector<Row> rows_;
  int focus_ = 0, scroll_ = 0, visible_ = 1;
  std::optional<portal::SoulGemView> gems_;  // the Soul Gem page; none in a game without the cache
  bool show_gems_ = false;
  bool page_classic_ = false;
  size_t gem_slot_ = 0;
  int gem_scroll_ = 0, gem_max_scroll_ = 0;
  bool done_ = false;
  bool first_frame_ = true;
  bool waiting_for_release_ = true;
  Clock::time_point open_time_ = Clock::now();
  std::unordered_map<uint64_t, PadEdges> pads_;
};

// UI thread only.
std::unique_ptr<AchievementsMenu> g_menu;
rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::ImmediateDrawer* g_immediate_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;
rex::Runtime* g_runtime = nullptr;
std::function<rex::system::AchievementManager*()> g_manager;
// Set once the four above are (RegisterAchievementsMenu), for the launcher's cache thread, which
// only reads them after that.
std::atomic<bool> g_registered{false};
std::atomic<bool> g_cache_stop{false};

void UpdateCheatHold();  // below, with CheatSetting

// One field of achievements.txt: no tabs or line breaks inside.
std::string CacheField(std::string text) {
  for (char& c : text) {
    if (c == '\t' || c == '\n' || c == '\r') c = ' ';
  }
  return text;
}

}  // namespace

std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementToast(
    rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer,
    rex::Runtime* runtime) {
  if (!drawer || !immediate_drawer || !runtime) return nullptr;
  return std::make_unique<AchievementToast>(drawer, immediate_drawer, runtime);
}

void RegisterAchievementsMenu(rex::ui::ImGuiDrawer* drawer,
                              rex::ui::ImmediateDrawer* immediate_drawer,
                              rex::ui::WindowedAppContext* app_context, rex::Runtime* runtime,
                              std::function<rex::system::AchievementManager*()> manager) {
  g_drawer = drawer;
  g_immediate_drawer = immediate_drawer;
  g_app_context = app_context;
  g_runtime = runtime;
  g_manager = std::move(manager);
  g_registered.store(true, std::memory_order_release);
  // A cheat already on from the settings file holds the unlocks from the start (CheatSetting).
  UpdateCheatHold();
  // The window's icon from the exe (title_icon.h): every game passes the runtime and app context here.
  StartTitleIcon(runtime, app_context);
}

void ToggleAchievementsMenu() {
  if (g_menu) {
    g_menu->Close();
    return;
  }
  if (!g_drawer || !g_immediate_drawer || !g_runtime || !g_manager || menu_input::MenuOpen()) {
    return;
  }
  rex::system::AchievementManager* manager = g_manager();
  if (!manager) return;
  g_menu = std::make_unique<AchievementsMenu>(g_drawer, g_immediate_drawer, g_runtime, manager, [] {
    // The dialog closes inside its own OnDraw; destroy it afterwards.
    if (g_app_context) g_app_context->CallInUIThreadDeferred([] { g_menu.reset(); });
  });
}

void ShutdownAchievementsMenu() {
  g_cache_stop = true;
  StopTitleIcon();
  g_menu.reset();
}

void StartAchievementCache(std::filesystem::path dir) {
  std::thread([dir] {
    namespace fs = std::filesystem;
    using namespace std::chrono_literals;
    // The list is the kernel's from launch on, once the game's module is loaded: asked every
    // second for up to two minutes.
    rex::system::AchievementManager* manager = nullptr;
    std::vector<rex::system::AchievementInfo> list;
    for (int i = 0; i < 120 && !g_cache_stop; ++i) {
      std::this_thread::sleep_for(1s);
      if (!g_registered.load(std::memory_order_acquire)) continue;
      manager = g_manager();
      if (manager) list = manager->ListAchievements();
      if (!list.empty()) break;
    }
    if (list.empty() || g_cache_stop || !g_runtime || !g_runtime->kernel_state()) return;
    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) return;
    const auto db = g_runtime->kernel_state()->title_xdbf();
    char title[16];
    std::snprintf(title, sizeof(title), "%08X", g_runtime->kernel_state()->title_id());
    std::string text = std::string("title\t") + title + "\n";
    size_t pictures = 0;
    for (const rex::system::AchievementInfo& a : list) {
      std::string picture;
      if (db.is_valid() && a.image_id) {
        const auto block = db.GetEntry(rex::system::util::XdbfSection::kImage, uint64_t(a.image_id));
        if (block && block.size > 0) {
          picture = "ach-" + std::to_string(a.image_id) + ".png";
          std::ofstream out(dir / picture, std::ios::binary | std::ios::trunc);
          out.write(reinterpret_cast<const char*>(block.buffer), std::streamsize(block.size));
          if (out) ++pictures;
          else picture.clear();
        }
      }
      text += std::to_string(a.id) + "\t" + std::to_string(a.gamerscore) + "\t" + picture + "\t" +
              CacheField(a.label) + "\t" + CacheField(a.description) + "\t" +
              CacheField(a.unachieved_description) + "\n";
    }
    const fs::path temp = dir / "achievements.txt.new";
    {
      std::ofstream out(temp, std::ios::binary | std::ios::trunc);
      out << text;
      if (!out) return;
    }
    fs::rename(temp, dir / "achievements.txt", ec);
    if (!ec) {
      REXLOG_INFO("Achievements: {} ({} pictures) for the launcher in {}", list.size(), pictures,
                  Utf8Path(dir));
    }
  }).detach();
}

Setting AchievementsSetting() {
  Setting s;
  s.en = "Achievements";
  s.de = "Erfolge";
  // The Soul Gem page is only in the games that leave the Soul Gem list (CacheSoulGems; not Giants yet, code review
  // 2026-12-08); the help says so instead of promising it everywhere.
  s.help_en = "Every achievement of the game, the unlocked ones first (also with F7). In most games, Y there also shows "
              "the Soul Gems in your saves.";
  s.help_de = "Alle Erfolge des Spiels, die freigeschalteten zuerst (auch mit F7). In den meisten Spielen zeigt Y dort "
              "auch die Seelensteine deiner Spielst\xC3\xA4nde.";
  s.action = [] { ToggleAchievementsMenu(); };
  return s;
}

namespace {

struct CheatCvar {
  std::string cvar;
  std::string off;  // "false" for a bool cvar, else the first option's value ("1" for a multiplier)
};
std::mutex g_cheat_mutex;
std::vector<CheatCvar> g_cheat_cvars;  // CheatSetting's, each once
bool g_edited_figure = false;          // SetEditedFigureOnPortal; under g_cheat_mutex

bool CheatOn(const CheatCvar& cheat) {
  const std::string value = rex::cvar::GetFlagByName(cheat.cvar);
  return !value.empty() && value != cheat.off;
}

// show_cheats off: every cheat goes off as well (a hidden cheat can't be on), at start-up too when
// the settings file still has one on. The cvars are set outside the lock: their change callbacks
// take it (UpdateCheatHold).
void SwitchCheatsOffIfHidden() {
  if (REXCVAR_GET(show_cheats)) return;
  std::vector<CheatCvar> cheats;
  {
    std::lock_guard lock(g_cheat_mutex);
    cheats = g_cheat_cvars;
  }
  for (const CheatCvar& cheat : cheats) {
    if (CheatOn(cheat)) rex::cvar::SetFlagByName(cheat.cvar, cheat.off);
  }
}

// Holds the achievement unlocks while any cheat is on (and lets them go once none is).
void UpdateCheatHold() {
  if (!g_registered.load(std::memory_order_acquire) || !g_manager) return;
  std::string on;
  {
    std::lock_guard lock(g_cheat_mutex);
    for (const CheatCvar& cheat : g_cheat_cvars) {
      if (CheatOn(cheat)) on += (on.empty() ? "" : ", ") + cheat.cvar;
    }
    if (g_edited_figure) on += (on.empty() ? "" : ", ") + std::string("an edited figure on the portal");
  }
  // "No achievements with cheats" off: they unlock with cheats on too (CheatsPauseAchievementsSetting).
  const bool hold = !on.empty() && REXCVAR_GET(cheats_pause_achievements);
  if (rex::system::AchievementManager* manager = g_manager()) {
    manager->SetUnlocksHeld(hold, hold ? "cheats on: " + on : std::string());
  }
}

}  // namespace

void SetEditedFigureOnPortal(bool there) {
  {
    std::lock_guard lock(g_cheat_mutex);
    if (g_edited_figure == there) return;
    g_edited_figure = there;
  }
  UpdateCheatHold();
}

Setting CheatSetting(Setting setting) {
  setting.help_en += "\n"
                     "\n"
                     "While this is on, achievements don't unlock (unless \"No achievements with cheats\" is off).";
  setting.help_de +=
      "\n"
      "\n"
      "Solange das an ist, werden keine Erfolge freigeschaltet (au\xC3\x9F" "er \xE2\x80\x9EKeine Erfolge mit "
      "Cheats\xE2\x80\x9C ist aus).";
  // Behind show_cheats: on the page as long as it is on.
  setting.shown_by = "show_cheats";
  if (setting.enabled_by.empty()) setting.enabled_by = "show_cheats";
  static bool show_cheats_watched = false;
  if (!show_cheats_watched) {
    show_cheats_watched = true;
    rex::cvar::RegisterChangeCallback("show_cheats", [](std::string_view, std::string_view) {
      SwitchCheatsOffIfHidden();
      UpdateCheatHold();
    });
  }
  bool added = false;
  {
    std::lock_guard lock(g_cheat_mutex);
    if (std::none_of(g_cheat_cvars.begin(), g_cheat_cvars.end(),
                     [&](const CheatCvar& cheat) { return cheat.cvar == setting.cvar; })) {
      // A cheat with options (a multiplier) is off at its first one.
      g_cheat_cvars.push_back(
          {setting.cvar, setting.options.empty() ? std::string("false") : setting.options.front().value});
      added = true;
    }
  }
  if (added) {
    rex::cvar::RegisterChangeCallback(setting.cvar,
                                      [](std::string_view, std::string_view) { UpdateCheatHold(); });
    SwitchCheatsOffIfHidden();
    UpdateCheatHold();
  }
  return setting;
}

Setting CheatsPauseAchievementsSetting() {
  static bool watched = false;
  if (!watched) {
    watched = true;
    rex::cvar::RegisterChangeCallback("cheats_pause_achievements",
                                      [](std::string_view, std::string_view) { UpdateCheatHold(); });
  }
  Setting setting{"cheats_pause_achievements", "No achievements with cheats", "Keine Erfolge mit Cheats",
                  "On: while a cheat is on, achievements don't unlock.\n"
                  "Off: they unlock with cheats too.\n"
                  "An edited figure on the portal counts as a cheat too (hat and nickname don't).\n"
                  "\n"
                  "Your achievements are only on this PC either way.",
                  "An: Solange ein Cheat an ist, werden keine Erfolge freigeschaltet.\n"
                  "Aus: Sie werden auch mit Cheats freigeschaltet.\n"
                  "Eine bearbeitete Figur auf dem Portal z\xC3\xA4hlt als Cheat (Hut und Spitzname nicht).\n"
                  "\n"
                  "Deine Erfolge bleiben so oder so nur auf diesem PC."};
  setting.shown_by = "show_cheats";
  setting.enabled_by = "show_cheats";
  return setting;
}

Setting ShowCheatsSetting() {
  return {"show_cheats", "Show cheats", "Cheats anzeigen",
          "Off takes every cheat off this page and switches them off; achievements unlock as usual again.",
          "Aus nimmt alle Cheats von dieser Seite und schaltet sie ab; Erfolge werden wieder normal freigeschaltet."};
}

namespace {

// x1 (off) up to x10, the steps the request named (CoL #48).
std::vector<SettingOption> MultiplierOptions() {
  return {{"1", "Off", "Aus"}, {"2", "x2", "x2"}, {"3", "x3", "x3"}, {"5", "x5", "x5"},
          {"10", "x10", "x10"}};
}

int Multiplier(int value) { return value < 1 ? 1 : (value > 10 ? 10 : value); }

}  // namespace

Setting GoldMultiplierCheatSetting() {
  Setting s{"cheat_gold_multiplier", "Gold multiplier", "Gold-Multiplikator",
            "Gold your Skylanders pick up counts this many times. The game saves it to the figure "
            "like any gold it earns, up to its limit of 65000.",
            "Gold, das deine Skylander aufsammeln, z\xC3\xA4hlt so oft. Das Spiel speichert "
            "es auf der Figur wie verdientes Gold, bis zur Grenze von 65000."};
  s.options = MultiplierOptions();
  return CheatSetting(std::move(s));
}

Setting XpMultiplierCheatSetting() {
  Setting s{"cheat_xp_multiplier", "XP multiplier", "EP-Multiplikator",
            "XP your Skylanders pick up counts this many times, so they level up faster. The game "
            "saves the levels to the figure.",
            "EP, die deine Skylander aufsammeln, z\xC3\xA4hlen so oft, sie steigen also "
            "schneller auf. Das Spiel speichert die Stufen auf der Figur."};
  s.options = MultiplierOptions();
  return CheatSetting(std::move(s));
}

Setting GearbitMultiplierCheatSetting() {
  Setting s{"cheat_gearbit_multiplier", "Gearbit multiplier", "Gearbit-Multiplikator",
            "Gearbits you pick up count this many times. What you win, buy or get back stays as it is. The game "
            "keeps them in its save. In a Soul Gem or Nuzlocke run this stays off.",
            "Gearbits, die du aufsammelst, z\xC3\xA4hlen so oft. Was du gewinnst, kaufst oder "
            "zur\xC3\xBC" "ckbekommst, bleibt gleich. Das Spiel speichert sie im Spielstand. Im "
            "Seelenstein- oder Nuzlocke-Durchlauf bleibt das aus."};
  s.options = MultiplierOptions();
  return CheatSetting(std::move(s));
}

int CheatGoldMultiplier() {
  return REXCVAR_GET(show_cheats) ? Multiplier(REXCVAR_GET(cheat_gold_multiplier)) : 1;
}

int CheatXpMultiplier() {
  return REXCVAR_GET(show_cheats) ? Multiplier(REXCVAR_GET(cheat_xp_multiplier)) : 1;
}

int CheatGearbitMultiplier() {
  return REXCVAR_GET(show_cheats) && !run::Active() ? Multiplier(REXCVAR_GET(cheat_gearbit_multiplier)) : 1;
}

Setting FullGoldCheatSetting() {
  return CheatSetting(
      {"cheat_full_gold", "Max gold", "Maximales Gold",
       "Every Skylander you put on the portal comes with full gold (65000) and keeps it like gold "
       "it earned. Its backups (portal menu > details > Y) still have the old amount.",
       "Jeder Skylander, den du aufs Portal stellst, kommt mit vollem Gold (65000) und beh\xC3\xA4lt "
       "es wie verdientes Gold. Seine Sicherungen (Portal-Men\xC3\xBC > Details > Y) haben noch den "
       "alten Betrag."});
}

}  // namespace skylanders
