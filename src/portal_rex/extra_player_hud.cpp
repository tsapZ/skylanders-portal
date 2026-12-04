#include "portal_rex/extra_player_hud.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <memory>
#include <mutex>
#include <string>

#include <imgui.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "portal_rex/menu_draw.h"

namespace skylanders {
namespace {

using namespace menu_draw;
using Clock = std::chrono::steady_clock;

// An update older than this hides the panel: the game hands the state over every frame while the player is in the
// world, so a pause this long means a level load, a cutscene's world change or the player gone.
constexpr auto kStale = std::chrono::milliseconds(500);

struct Shared {
  ExtraPlayerHud hud;
  Clock::time_point updated{};
  bool present = false;
};
std::mutex g_mutex;
std::array<Shared, 2> g_shared;  // players 3 and 4
// Spyro's Adventure's: its HUD's portraits are centred about 300 units from the sides and its blocks start about 790
// units down (gold counter included; the kit's picture of three players, 2026-12-04), so the panel sits right above,
// its picture over the game's portrait.
float g_left_bottom = 780.0f, g_right_bottom = 780.0f, g_side = 262.0f;

int Index(int player) { return player == 3 ? 0 : player == 4 ? 1 : -1; }

class ExtraPlayerHudOverlay final : public rex::ui::ImGuiDialog {
 public:
  explicit ExtraPlayerHudOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const auto now = Clock::now();
    const float dt = std::clamp(std::chrono::duration<float>(now - last_frame_).count(), 0.0f, 0.1f);
    last_frame_ = now;
    std::array<Shared, 2> shared;
    float left_bottom, right_bottom, side;
    {
      std::lock_guard lock(g_mutex);
      shared = g_shared;
      left_bottom = g_left_bottom;
      right_bottom = g_right_bottom;
      side = g_side;
    }
    bool any = false;
    for (int i = 0; i < 2; ++i) {
      const bool show = shared[i].present && now - shared[i].updated < kStale;
      alpha_[i] = std::clamp(alpha_[i] + (show ? dt / 0.2f : -dt / 0.3f), 0.0f, 1.0f);
      if (show) {
        shown_[i] = shared[i].hud;
        // The bar eases towards the health as the game's own does, instead of jumping.
        const float target = shown_[i].max_health > 0 ? std::clamp(shown_[i].health / shown_[i].max_health, 0.f, 1.f)
                                                       : 0.0f;
        ratio_[i] += (target - ratio_[i]) * std::min(1.0f, dt * 10.0f);
      }
      any = any || alpha_[i] > 0.0f;
    }
    if (!any) return;

    SetScale(io.DisplaySize.y / 1080.0f);
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##extra_player_hud", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav | ImGuiWindowFlags_NoInputs |
                     ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoBringToFrontOnFocus);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    for (int i = 0; i < 2; ++i) {
      if (alpha_[i] <= 0.0f) continue;
      const int first = dl->VtxBuffer.Size;
      DrawPanel(dl, io, i, i == 0 ? left_bottom : right_bottom, side);
      FadeVertices(dl, first, alpha_[i]);
    }
    ImGui::End();
  }

 private:
  // One player's panel: the round picture, the badge on its rim, the health bar beside it (mirrored on the right).
  void DrawPanel(ImDrawList* dl, const ImGuiIO& io, int i, float bottom, float side) {
    const uint32_t user = uint32_t(i + 2);  // PlayerColor's guest user: 2 = player 3, 3 = player 4
    const ImU32 colour = PlayerColor(user);
    const bool right = i == 1;
    const float r = S(38);
    const float cy = S(bottom) - r - S(6);
    // The game's HUD area: the window, or its middle 16:9 on a wider one when the game keeps its HUD there. Across it
    // the game's HUD is laid out in proportion (stretched on a narrower window), so the picture's centre is too.
    float area_x = 0.0f, area_w = io.DisplaySize.x;
    if (shown_[i].hud_in_middle_16_9 && io.DisplaySize.x > io.DisplaySize.y * 16.0f / 9.0f) {
      area_w = io.DisplaySize.y * 16.0f / 9.0f;
      area_x = (io.DisplaySize.x - area_w) / 2.0f;
    }
    const float from_side = (side + 38.0f) * area_w / 1920.0f;
    const float cx = right ? area_x + area_w - from_side : area_x + from_side;
    // The ring in the player's colour, the picture inside it (a dark disc while there is none yet).
    dl->AddCircleFilled({cx, cy}, r + S(5), colour, 48);
    dl->AddCircleFilled({cx, cy}, r, Rgba(16, 22, 60, 235), 48);
    const ExtraPlayerHud& hud = shown_[i];
    if (hud.figure_id) {
      if (ImTextureID t = FigurePictureTexture(hud.figure_id, hud.variant)) {
        dl->AddImageRounded(t, {cx - r, cy - r}, {cx + r, cy + r}, {0, 0}, {1, 1}, IM_COL32_WHITE, r);
      }
    }
    // "P3" / "P4" on the rim, low on the inner side.
    const std::string badge = "P" + std::to_string(i + 3);
    const float bs = S(18);
    const ImVec2 ts = TextSize(BoldFont(), bs, badge);
    const ImVec2 bc{cx + (right ? -1.0f : 1.0f) * r * 0.75f, cy + r * 0.75f};
    const ImVec2 ba{bc.x - ts.x / 2 - S(7), bc.y - ts.y / 2 - S(2)}, bb{bc.x + ts.x / 2 + S(7), bc.y + ts.y / 2 + S(2)};
    dl->AddRectFilled(ba, bb, colour, S(10));
    Label(dl, BoldFont(), bs, {ba.x + S(7), CapCentredY(bc.y, bs)}, kWhite, badge);
    // The health bar: a dark trough, the fill green to yellow to red as it drops.
    const float w = S(200), h = S(16);
    const float bx = right ? cx - r - S(14) - w : cx + r + S(14);
    const float by = cy - h / 2;
    dl->AddRectFilled({bx - S(3), by - S(3)}, {bx + w + S(3), by + h + S(3)}, Rgba(10, 12, 30, 220), S(9));
    const float ratio = ratio_[i];
    const ImU32 fill = ratio > 0.5f ? Rgba(92, 200, 70) : ratio > 0.25f ? Rgba(236, 196, 50) : Rgba(226, 64, 44);
    if (ratio > 0.0f) {
      const float fw = std::max(h, w * ratio);
      const float fx = right ? bx + w - fw : bx;
      dl->AddRectFilled({fx, by}, {fx + fw, by + h}, fill, S(8));
      dl->AddRectFilled({fx + S(3), by + S(2)}, {fx + fw - S(3), by + h * 0.45f}, Rgba(255, 255, 255, 60), S(6));
    }
  }

  Clock::time_point last_frame_ = Clock::now();
  std::array<float, 2> alpha_{}, ratio_{};
  std::array<ExtraPlayerHud, 2> shown_{};
};

std::unique_ptr<ExtraPlayerHudOverlay> g_overlay;  // UI thread only

}  // namespace

void SetExtraPlayerHud(int player, const ExtraPlayerHud& hud) {
  const int i = Index(player);
  if (i < 0) return;
  std::lock_guard lock(g_mutex);
  g_shared[i].hud = hud;
  g_shared[i].updated = Clock::now();
  g_shared[i].present = true;
}

void ClearExtraPlayerHud(int player) {
  const int i = Index(player);
  if (i < 0) return;
  std::lock_guard lock(g_mutex);
  g_shared[i].present = false;
}

void SetExtraPlayerHudLayout(float left_bottom, float right_bottom, float side) {
  std::lock_guard lock(g_mutex);
  g_left_bottom = left_bottom;
  g_right_bottom = right_bottom;
  g_side = side;
}

void RegisterExtraPlayerHud(rex::ui::ImGuiDrawer* drawer) {
  if (!g_overlay && drawer) g_overlay = std::make_unique<ExtraPlayerHudOverlay>(drawer);
}

void ShutdownExtraPlayerHud() { g_overlay.reset(); }

}  // namespace skylanders
