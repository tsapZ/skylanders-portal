#include "portal_rex/extra_player_hud.h"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <memory>
#include <mutex>
#include <string>

#include <imgui.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>

#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_info.h"
#include "portal/figure_stats.h"
#include "portal/software/software_portal.h"
#include "portal/texts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/portal_rex.h"

namespace skylanders {
namespace {

using namespace menu_draw;
using Clock = std::chrono::steady_clock;

// An update older than this hides the panel: the game hands the state over every frame while the player is in the
// world, so a pause this long means a level load, a cutscene's world change or the player gone.
constexpr auto kStale = std::chrono::milliseconds(500);
// How long the pot of gold stays in place of the picture after the gold went up (each rise starts it again), about as
// long as the game's own HUD keeps its pot up for a coin (Spyro's Adventure's potGold01/02 in hudmenu.lxb).
constexpr auto kPotGoldTime = std::chrono::milliseconds(1500);

struct Shared {
  ExtraPlayerHud hud;
  Clock::time_point updated{};
  bool present = false;
};
struct JoinLine {
  ExtraJoinLine line = ExtraJoinLine::kPressA;
  Clock::time_point updated{};
};
std::mutex g_mutex;
std::array<Shared, 2> g_shared;  // players 3 and 4
std::array<JoinLine, 2> g_join_lines;
// Spyro's Adventure's: its HUD's portraits are centred about 300 units from the sides and its blocks start about 790
// units down (gold counter included; the kit's picture of three players, 2026-12-04), so the panel sits right above,
// its picture over the game's portrait.
float g_left_bottom = 780.0f, g_right_bottom = 780.0f, g_side = 262.0f;

int Index(int player) { return player == 3 ? 0 : player == 4 ? 1 : -1; }

// The name the game's own HUD shows is the figure's nickname (CoL #183, Toadbros2000 2026-12-05: player 3's panel had
// the Skylander's name). It is read from the figure on the software portal with the panel's figure and variant, and,
// when the game said which toy it is (hud.serial), the one with that serial: with two of the same figure on the portal
// the first one was player 2's, and player 3 showed its nickname (CoL #183, Toadbros2000 2026-12-07). No figure with
// that serial (or none given): the first of that kind, as before. Decoded at most every 2 s per panel since the
// figure's save data only changes when the game writes it. Empty without a software portal (a real USB portal),
// without save data or without a nickname: then the catalog's name stays.
struct NicknameCache {
  uint16_t id = 0, variant = 0;
  uint32_t serial = 0;
  Clock::time_point read{};
  std::string nickname;
};
std::array<NicknameCache, 2> g_nicknames;  // the UI thread's only

uint32_t FigureSerial(const portal::FigureData& data) {
  return uint32_t(data[0]) | uint32_t(data[1]) << 8 | uint32_t(data[2]) << 16 | uint32_t(data[3]) << 24;
}

const std::string& Nickname(int index, uint16_t id, uint16_t variant, uint32_t serial, Clock::time_point now) {
  NicknameCache& cache = g_nicknames[index];
  if (cache.id == id && cache.variant == variant && cache.serial == serial &&
      now - cache.read < std::chrono::seconds(2)) {
    return cache.nickname;
  }
  cache.id = id;
  cache.variant = variant;
  cache.serial = serial;
  cache.read = now;
  cache.nickname.clear();
  if (portal::SoftwarePortal* portal = GetSoftwarePortal()) {
    std::optional<portal::FigureData> pick;
    for (int slot = 0; slot < portal::kMaxFigures; ++slot) {
      std::optional<portal::FigureData> data = portal->Figure(slot);
      if (!data || portal::ReadFigureId(*data) != id || portal::ReadFigureVariant(*data) != variant) continue;
      if (serial != 0 && FigureSerial(*data) == serial) {
        pick = std::move(data);
        break;
      }
      if (!pick) pick = std::move(data);
      if (serial == 0) break;
    }
    if (pick) {
      if (const auto stats = portal::ParseFigureStats(*pick)) cache.nickname = stats->nickname;
    }
  }
  return cache.nickname;
}

class ExtraPlayerHudOverlay final : public rex::ui::ImGuiDialog {
 public:
  explicit ExtraPlayerHudOverlay(rex::ui::ImGuiDrawer* drawer) : ImGuiDialog(drawer) {}

 protected:
  void OnDraw(ImGuiIO& io) override {
    const auto now = Clock::now();
    const float dt = std::clamp(std::chrono::duration<float>(now - last_frame_).count(), 0.0f, 0.1f);
    last_frame_ = now;
    std::array<Shared, 2> shared;
    std::array<JoinLine, 2> lines;
    float left_bottom, right_bottom, side;
    {
      std::lock_guard lock(g_mutex);
      shared = g_shared;
      lines = g_join_lines;
      left_bottom = g_left_bottom;
      right_bottom = g_right_bottom;
      side = g_side;
    }
    bool any = false;
    for (int i = 0; i < 2; ++i) {
      // Not over our own menus (portal, players, settings: the game keeps running and handing the state over beneath
      // them; code review 2026-12-05), as the achievements overlay keeps out of them.
      const bool show = shared[i].present && now - shared[i].updated < kStale && !menu_input::MenuOpen();
      alpha_[i] = std::clamp(alpha_[i] + (show ? dt / 0.2f : -dt / 0.3f), 0.0f, 1.0f);
      if (show) {
        shown_[i] = shared[i].hud;
        // The pot of gold for a rise, not for the first value after the panel came back (a level load, a new player).
        const int gold = shown_[i].gold;
        if (gold >= 0 && last_gold_[i] >= 0 && gold > last_gold_[i]) gold_rise_[i] = now;
        last_gold_[i] = gold;
        // The bar eases towards the health as the game's own does, instead of jumping.
        const float target = shown_[i].max_health > 0 ? std::clamp(shown_[i].health / shown_[i].max_health, 0.f, 1.f)
                                                       : 0.0f;
        ratio_[i] += (target - ratio_[i]) * std::min(1.0f, dt * 10.0f);
      } else {
        last_gold_[i] = -1;
      }
      const bool join = !show && lines[i].updated != Clock::time_point{} && now - lines[i].updated < kStale &&
                        !menu_input::MenuOpen();
      if (join) join_shown_[i] = lines[i].line;
      join_alpha_[i] = std::clamp(join_alpha_[i] + (join ? dt / 0.3f : -dt / 0.2f), 0.0f, 1.0f);
      any = any || alpha_[i] > 0.0f || join_alpha_[i] > 0.0f;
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
      if (join_alpha_[i] > 0.0f) {
        const int first = dl->VtxBuffer.Size;
        DrawJoinLine(dl, io, i, i == 0 ? left_bottom : right_bottom);
        FadeVertices(dl, first, join_alpha_[i]);
      }
      if (alpha_[i] <= 0.0f) continue;
      const int first = dl->VtxBuffer.Size;
      DrawRing(dl, io, i);
      if (shown_[i].panel) DrawPanel(dl, io, i, i == 0 ? left_bottom : right_bottom, side);
      FadeVertices(dl, first, alpha_[i]);
    }
    ImGui::End();
  }

 private:
  // The ring under the player (ExtraPlayerHud::ring): the ellipse through the projected centre and radius ends, a dark
  // edge and the player's colour as the game's band, his "P3" / "P4" at its front (the point lowest on the screen) as
  // the game writes P1 / P2 there. The band's width follows the ring's size on the screen, so it thins with distance.
  // With ring_badge_only the game draws the ring itself and only the badge comes from here, placed by the same
  // projection (the game projects it at its ring's height).
  void DrawRing(ImDrawList* dl, const ImGuiIO& io, int i) {
    const ExtraPlayerHud& hud = shown_[i];
    if (!hud.ring) return;
    // The game's 16:9 picture: bars left and right in a wider window, above and below in a taller one (code review
    // 2026-12-05: 16:10 and 4:3 windows).
    float x0 = 0.0f, y0 = 0.0f, w = io.DisplaySize.x, h = io.DisplaySize.y;
    if (hud.ring_in_middle_16_9 && w > h * 16.0f / 9.0f) {
      x0 = (w - h * 16.0f / 9.0f) / 2.0f;
      w = h * 16.0f / 9.0f;
    } else if (hud.ring_in_middle_16_9 && h > w * 9.0f / 16.0f) {
      y0 = (h - w * 9.0f / 16.0f) / 2.0f;
      h = w * 9.0f / 16.0f;
    }
    const ImVec2 c{x0 + hud.ring_centre[0] * w, y0 + hud.ring_centre[1] * h};
    const ImVec2 a{x0 + hud.ring_a[0] * w - c.x, y0 + hud.ring_a[1] * h - c.y};
    const ImVec2 b{x0 + hud.ring_b[0] * w - c.x, y0 + hud.ring_b[1] * h - c.y};
    const float size = std::min(std::hypot(a.x, a.y), std::hypot(b.x, b.y));
    if (!(size > 2.0f) || size > h) return;  // nothing to see, or a projection gone wrong
    constexpr int kPoints = 48;
    std::array<ImVec2, kPoints> points;
    int front = 0;
    for (int k = 0; k < kPoints; ++k) {
      const float t = 6.2831853f * float(k) / float(kPoints);
      points[k] = {c.x + a.x * std::cos(t) + b.x * std::sin(t), c.y + a.y * std::cos(t) + b.y * std::sin(t)};
      if (points[k].y > points[front].y) front = k;
    }
    const float band = std::clamp(size * 0.14f, 1.5f, S(9));
    const ImU32 colour = PlayerColor(uint32_t(i + 2));
    // Segment by segment: the back half (above the centre on the screen, behind the feet) at a third, a soft shadow.
    const ImU32 faint = (colour & ~IM_COL32_A_MASK) | (ImU32(((colour >> IM_COL32_A_SHIFT) & 0xFF) / 3) << IM_COL32_A_SHIFT);
    for (int k = 0; k < kPoints && !hud.ring_badge_only; ++k) {
      const ImVec2& p = points[k];
      const ImVec2& q = points[(k + 1) % kPoints];
      const bool back = (p.y + q.y) / 2.0f < c.y;
      if (!back) dl->AddLine(p, q, Rgba(0, 0, 0, 70), band + std::max(1.5f, band * 0.5f));
      dl->AddLine(p, q, back ? faint : colour, band);
    }
    const std::string badge = "P" + std::to_string(i + 3);
    const float bs = std::clamp(size * 0.42f, S(12), S(26));
    const ImVec2 ts = TextSize(BoldFont(), bs, badge);
    OutlinedLabel(dl, BoldFont(), bs, {points[front].x - ts.x / 2, points[front].y - ts.y * 0.15f}, colour, badge,
                  std::max(1.0f, bs / 12.0f));
  }

  // One player's panel in the look of the game's own HUD (Spyro's Adventure's, from a kit picture): the round picture
  // in a dark ring (with the player's colour and a P3 / P4 badge), the element symbol low on its outer side, the level
  // in a yellow badge under it; beside it the gold with its coin, the name, and the green health bar with its number.
  // Mirrored on the right. About three quarters of the game's size: it sits above the game's own HUD.
  // "Player 3" in his colour and under it the button with what it does, on a dark plate: the scene behind can be bright.
  void DrawJoinLine(ImDrawList* dl, const ImGuiIO& io, int i, float bottom) {
    const bool german = GermanText();
    const std::string who = (german ? "Spieler " : texts::T("Player ")) + std::to_string(i + 3);
    // A opens the menu only when it opens by itself; otherwise the figure goes on by hand, on a real portal say.
    const bool button = join_shown_[i] == ExtraJoinLine::kPressA || PortalMenuOpensByItself();
    const char* what = join_shown_[i] == ExtraJoinLine::kPressA
                           ? (german ? "Dr\xC3\xBC" "cken, um beizutreten" : texts::T("Press to join"))
                       : button ? (german ? "Skylander w\xC3\xA4hlen" : texts::T("Choose a Skylander"))
                                : (german ? "Stell einen Skylander aufs Portal" : texts::T("Put a Skylander on the portal"));
    const float what_w = button ? HintWidth("A", what, true) - S(28) : TextSize(BoldFont(), S(20), what).x;
    const float w = std::max(what_w, TextSize(BoldFont(), S(24), who).x);
    const float h = S(70), pad = S(18);
    // At the edge of the middle 16:9, where the game keeps its HUD on a wider window too.
    const float area_w = std::min(io.DisplaySize.x, io.DisplaySize.y * 16.0f / 9.0f);
    const float edge = (io.DisplaySize.x - area_w) / 2.0f + area_w * 0.12f;
    const float x = i == 0 ? edge : io.DisplaySize.x - edge - w;
    const float y = S(bottom) - h;
    dl->AddRectFilled({x - pad, y - S(10)}, {x + w + pad, y + h + S(4)}, Rgba(12, 18, 40, 190), S(14));
    dl->AddRect({x - pad, y - S(10)}, {x + w + pad, y + h + S(4)}, PlayerColor(uint32_t(i + 2)), S(14), 0, S(2));
    Label(dl, BoldFont(), S(24), {x, y - S(4)}, PlayerColor(uint32_t(i + 2)), who);
    if (button) {
      Hint(dl, {x, y + S(32)}, "A", kAcceptGreen, what, true);
    } else {
      Label(dl, BoldFont(), S(20), {x, y + S(34)}, IM_COL32_WHITE, what);
    }
  }

  void DrawPanel(ImDrawList* dl, const ImGuiIO& io, int i, float bottom, float side) {
    const uint32_t user = uint32_t(i + 2);  // PlayerColor's player index (not a guest user): 2 = player 3, 3 = player 4
    const ImU32 colour = PlayerColor(user);
    const bool right = i == 1;
    const float dir = right ? -1.0f : 1.0f;  // towards the screen's middle
    const float r = S(48);
    const float cy = S(bottom) - r - S(18);  // room for the level badge under the picture
    // The game's HUD area: the window, or its middle 16:9 on a wider one when the game keeps its HUD there. Across it
    // the game's HUD is laid out in proportion (stretched on a narrower window), so the picture's centre is too.
    float area_x = 0.0f, area_w = io.DisplaySize.x;
    if (shown_[i].hud_in_middle_16_9 && io.DisplaySize.x > io.DisplaySize.y * 16.0f / 9.0f) {
      area_w = io.DisplaySize.y * 16.0f / 9.0f;
      area_x = (io.DisplaySize.x - area_w) / 2.0f;
    }
    const float from_side = (side + 38.0f) * area_w / 1920.0f;
    const float cx = right ? area_x + area_w - from_side : area_x + from_side;
    const ExtraPlayerHud& hud = shown_[i];
    const portal::SkylanderInfo* sky = hud.figure_id ? portal::FindSkylander(hud.figure_id, hud.variant) : nullptr;

    // The picture: a dark ring as the game's, the player's colour as a thin ring on it, the picture inside.
    dl->AddCircleFilled({cx, cy + S(3)}, r + S(8), Rgba(0, 0, 0, 90), 48);
    dl->AddCircleFilled({cx, cy}, r + S(7), Rgba(18, 22, 38, 240), 48);
    dl->AddCircle({cx, cy}, r + S(4), colour, 48, S(3));
    dl->AddCircleFilled({cx, cy}, r, Rgba(30, 40, 70, 255), 48);
    ImTextureID pot{};
    if (Clock::now() - gold_rise_[i] < kPotGoldTime) pot = GameArtTexture("ui:potgold");
    if (pot) {
      const float pr = r * 0.9f;
      dl->AddImage(pot, {cx - pr, cy - pr}, {cx + pr, cy + pr});
    } else if (hud.figure_id) {
      if (ImTextureID t = FigurePictureTexture(hud.figure_id, hud.variant)) {
        dl->AddImageRounded(t, {cx - r, cy - r}, {cx + r, cy + r}, {0, 0}, {1, 1}, IM_COL32_WHITE, r);
      }
    }
    // "P3" / "P4" high on the rim, on the inner side.
    const std::string badge = "P" + std::to_string(i + 3);
    const float bs = S(17);
    const ImVec2 ts = TextSize(BoldFont(), bs, badge);
    const ImVec2 bc{cx + dir * r * 0.78f, cy - r * 0.78f};
    const ImVec2 ba{bc.x - ts.x / 2 - S(6), bc.y - ts.y / 2 - S(1)}, bb{bc.x + ts.x / 2 + S(6), bc.y + ts.y / 2 + S(1)};
    dl->AddRectFilled(ba, bb, colour, S(9));
    Label(dl, BoldFont(), bs, {ba.x + S(6), CapCentredY(bc.y, bs)}, kWhite, badge);
    // The element symbol low on the outer side, as the game's skull or leaf.
    if (sky) {
      if (ImTextureID t = GameArtTexture(ElementArtKey(portal::FigureElement(*sky)))) {
        const float er = S(19);
        const ImVec2 ec{cx - dir * (r + S(4)), cy + r * 0.80f};
        dl->AddImage(t, {ec.x - er, ec.y - er}, {ec.x + er, ec.y + er});
      }
    }
    // The level in a yellow badge under the picture.
    if (hud.level > 0) {
      const std::string level = std::to_string(hud.level);
      const float ls = S(28);
      const ImVec2 lt = TextSize(TitleFont(), ls, level);
      const float lw = std::max(S(40), lt.x + S(20)), lh = S(29);
      const ImVec2 la{cx - lw / 2, cy + r - S(4)}, lb{cx + lw / 2, cy + r - S(4) + lh};
      dl->AddRectFilled({la.x - S(2), la.y - S(2)}, {lb.x + S(2), lb.y + S(2)}, Rgba(60, 44, 10, 230), S(8));
      GradientRect(dl, la, lb, Rgba(255, 228, 92), Rgba(222, 170, 30), S(7));
      Label(dl, TitleFont(), ls, {cx - lt.x / 2, CapCentredY(la.y + lh / 2, ls)}, kInk, level);
    }

    // The health bar beside the picture: a dark trough, the fill green (yellow, then red as it drops) with the health
    // in dark figures on it, as the game's.
    const float w = S(240), h = S(34);
    const float bx = right ? cx - r - S(12) - w : cx + r + S(12);
    const float by = cy + S(2);
    dl->AddRectFilled({bx - S(3), by - S(3)}, {bx + w + S(3), by + h + S(3)}, Rgba(10, 12, 30, 225), S(8));
    const float ratio = ratio_[i];
    const bool low = ratio <= 0.25f, mid = ratio <= 0.5f;
    if (ratio > 0.0f) {
      const float fw = std::max(S(10), w * ratio);
      const float fx = right ? bx + w - fw : bx;
      GradientRect(dl, {fx, by}, {fx + fw, by + h}, low ? Rgba(250, 96, 70) : mid ? Rgba(250, 222, 80) : Rgba(132, 255, 70),
                   low ? Rgba(200, 40, 30) : mid ? Rgba(214, 170, 30) : Rgba(40, 200, 30), S(6));
    }
    if (hud.max_health > 0.0f) {
      const std::string number = std::to_string(int(std::lround(std::max(0.0f, hud.health))));
      const float ns = S(33);
      const ImVec2 nt = TextSize(TitleFont(), ns, number);
      const float nx = right ? bx + w - S(10) - nt.x : bx + S(10);
      Label(dl, TitleFont(), ns, {nx, CapCentredY(by + h / 2, ns)}, kInk, number);
    }
    // The name above the bar, the gold above the name (its coin first), as the game's.
    float line = by - S(6);
    const std::string nickname =
        hud.figure_id ? Nickname(i, hud.figure_id, hud.variant, hud.serial, Clock::now()) : std::string();
    if (sky || !nickname.empty()) {
      // A nickname in quotation marks, as the game's own HUD shows one (CoL #183, Toadbros2000 2026-12-07).
      const std::string name = !nickname.empty() ? "\"" + nickname + "\"" : std::string(sky->name);
      const float ms = S(30);
      const ImVec2 mt = TextSize(BoldFont(), ms, name);
      line -= mt.y;
      OutlinedLabel(dl, BoldFont(), ms, {right ? bx + w - mt.x : bx + S(2), line}, kWhite, name, S(2));
    }
    if (hud.gold >= 0) {
      const std::string gold = std::to_string(hud.gold);
      const float gs = S(30), coin = S(28);
      const ImVec2 gt = TextSize(BoldFont(), gs, gold);
      line -= gt.y + S(2);
      const float total = coin + S(6) + gt.x;
      const float gx = right ? bx + w - total : bx + S(2);
      if (ImTextureID t = GameArtTexture("ui:gold")) {
        dl->AddImage(t, {gx, line + (gt.y - coin) / 2}, {gx + coin, line + (gt.y + coin) / 2});
      }
      OutlinedLabel(dl, BoldFont(), gs, {gx + coin + S(6), line}, Rgba(250, 214, 120), gold, S(2));
    }
  }

  // The art key of an element's symbol (portal_menu.h SetArtImageProvider), empty for none.
  static std::string ElementArtKey(portal::Element element) {
    switch (element) {
      case portal::Element::kMagic: return "element:magic";
      case portal::Element::kEarth: return "element:earth";
      case portal::Element::kWater: return "element:water";
      case portal::Element::kFire: return "element:fire";
      case portal::Element::kTech: return "element:tech";
      case portal::Element::kUndead: return "element:undead";
      case portal::Element::kLife: return "element:life";
      case portal::Element::kAir: return "element:air";
      case portal::Element::kLight: return "element:light";
      case portal::Element::kDark: return "element:dark";
      case portal::Element::kKaos: return "element:kaos";
      default: return {};
    }
  }

  Clock::time_point last_frame_ = Clock::now();
  std::array<float, 2> alpha_{}, ratio_{}, join_alpha_{};
  std::array<ExtraJoinLine, 2> join_shown_{};
  std::array<ExtraPlayerHud, 2> shown_{};
  std::array<int, 2> last_gold_{-1, -1};
  std::array<Clock::time_point, 2> gold_rise_{};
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

void ShowExtraPlayerJoinLine(int player, ExtraJoinLine line) {
  const int i = Index(player);
  if (i < 0) return;
  std::lock_guard lock(g_mutex);
  g_join_lines[i] = {line, Clock::now()};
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
