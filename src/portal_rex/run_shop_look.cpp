#include "portal_rex/run_shop_look.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>

#include "portal/figure_info.h"
#include "portal/run_way_text.h"
#include "portal/soul_gem_frame.h"
#include "portal/texts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/menu_parts.h"
#include "portal_rex/portal_look.h"
#include "portal_rex/portal_menu.h"

namespace skylanders::menu_draw {
namespace {

using portal::run::ShopPage;

// One line round `cx`, smaller when it is wider than `room`.
void Centred(ImDrawList* dl, ImFont* font, float size, float cx, float cy, ImU32 col, const std::string& text, float room,
             bool outlined = true) {
  const float w = TextSize(font, size, text).x;
  const float fit = w > room ? size * room / w : size;
  const ImVec2 at{cx - w * fit / size / 2, CapCentredY(cy, fit)};
  if (outlined) OutlinedLabel(dl, font, fit, at, col, text, S(1.5f));
  else Label(dl, font, fit, at, col, text);
}

// The Light Shards' picture and a number behind it; `x` is their middle (or, with `right`, their right end).
void Shards(ImDrawList* dl, float x, float cy, float size, uint32_t coins, ImU32 col, bool right = false) {
  const std::string number = std::to_string(coins);
  const float w = TextSize(BoldFont(), size, number).x, r = size * 0.62f, gap = size * 0.35f;
  const float left = right ? x - w - gap - 2 * r : x - (w + gap + 2 * r) / 2;
  DrawShards(dl, {left + r, cy}, r);
  OutlinedLabel(dl, BoldFont(), size, {left + 2 * r + gap, CapCentredY(cy, size)}, col, number, S(1.5f));
}

std::string With(const char* format, const std::string& name) {
  char text[200];
  std::snprintf(text, sizeof(text), format, name.c_str());
  return text;
}
std::string With(const char* format, uint32_t number) {
  char text[200];
  std::snprintf(text, sizeof(text), format, unsigned(number));
  return text;
}

// How far the game's frame is open, measured once when it is there; 0 when it can't be used.
float GemHole() {
  static float hole = -1;  // UI thread
  if (hole < 0) {
    const auto frame = GameArtImage("soulgem:frame");
    if (!frame) return 0;
    hole = portal::SoulGemHole(*frame);
  }
  return hole;
}

void DrawCard(ImDrawList* dl, ImVec2 c, float k, const std::string& name, bool sold, bool chosen, const ShopLook& look) {
  const auto U = [k](float v) { return S(v) * k; };
  const ImVec2 a{c.x - U(180), c.y - U(262)}, b{c.x + U(180), c.y + U(262)};
  const portal::SkylanderInfo* sky = FigureOfCharacter(name);
  if (chosen) {
    // The light behind the menus' chosen picture, round the card; only round it, the card is see-through.
    constexpr int kRings = 16;
    for (int i = 0; i < kRings; ++i) {
      const float out = U(11) + S(1.5f) * float(i), left = 1.0f - float(i) / kRings;
      dl->AddRect({a.x - out, a.y - out}, {b.x + out, b.y + out}, Rgba(255, 203, 61, int(150 * left * left)), U(50) + out, 0,
                  S(1.5f) + 0.5f);
    }
  }
  DrawPanel(dl, a, b, false);
  DrawSoulGem(dl, {c.x, c.y - U(92)}, U(138), sky, chosen && !sold);
  Centred(dl, BoldFont(), U(31), c.x, c.y + U(86), chosen ? kGold : kWhite, name, U(312));
  if (sky) {
    const portal::Element element = portal::FigureElement(*sky);
    const std::string word(ElementWord(element));
    const float size = U(21), r = U(16), w = TextSize(BoldFont(), size, word).x + U(9) + 2 * r;
    DrawElementMark(dl, {c.x - w / 2 + r, c.y + U(130)}, r, element);
    Label(dl, BoldFont(), size, {c.x + w / 2 - TextSize(BoldFont(), size, word).x, CapCentredY(c.y + U(130), size)}, kDim, word);
  }
  dl->AddLine({c.x - U(120), c.y + U(166)}, {c.x + U(120), c.y + U(166)}, Rgba(150, 180, 230, 70), S(2));
  if (sold) {
    dl->AddRectFilled({a.x + U(14), a.y + U(14)}, {b.x - U(14), b.y - U(14)}, Rgba(10, 17, 46, 165), U(38));
    Centred(dl, BoldFont(), U(30), c.x, c.y + U(206), kDim, look.german ? "Verkauft" : texts::T("Sold"), U(312));
    return;
  }
  const bool enough = look.page->enough();
  Shards(dl, c.x, c.y + U(206), U(34) * (chosen ? 1.0f + 0.25f * look.refused : 1.0f), look.page->price(),
        enough ? kWhite : kBackRed);
}

}  // namespace

void DrawSoulGem(ImDrawList* dl, ImVec2 c, float r, const portal::SkylanderInfo* sky, bool chosen) {
  const ImU32 violet = Rgba(94, 42, 138);  // the gems' own, behind the Skylander
  const ImTextureID frame = GameArtTexture("soulgem:frame");
  const float open = frame ? GemHole() : 0;
  if (open <= 0) {
    const float face = r * 0.86f;
    if (chosen) dl->AddCircleFilled(c, face + S(6), kGold, 64);
    dl->AddCircleFilled(c, face, violet, 64);
    DrawRoundPicture(dl, c, face, sky);
    return;
  }
  // The frame's rim lies over the edge of the picture.
  const float hole = r * (open + 0.03f);
  dl->AddCircleFilled(c, hole, violet, 64);
  const ImTextureID inside = sky ? GameArtTexture("soulgem:" + std::to_string(sky->id)) : ImTextureID{};
  if (inside) {
    dl->AddImageRounded(inside, {c.x - hole, c.y - hole}, {c.x + hole, c.y + hole}, {0, 0}, {1, 1}, IM_COL32_WHITE, hole);
  } else {
    DrawRoundPicture(dl, c, hole, sky);
  }
  dl->AddImage(frame, {c.x - r, c.y - r}, {c.x + r, c.y + r});
}

ShopHit DrawShopPage(ImDrawList* dl, ImVec2 display, const ShopLook& look) {
  const auto Tr = [&](const char* en, const char* de) { return texts::Pick(look.german, en, de); };
  const ShopPage& page = *look.page;
  ShopHit hit;
  // The menus' page is 1080 high. In a window narrower than 4:3 it gets smaller and stays in the middle.
  SetScale(std::min(display.y / 1080.0f, display.x / 1440.0f));
  const float height = S(1080), down = std::floor((display.y - height) / 2);
  if (down > 0) {
    const ImU32 dark = NewLook() ? kBackdrop : Rgba(6, 10, 30, 120);
    dl->AddRectFilled({0, 0}, {display.x, down}, dark);
    dl->AddRectFilled({0, down + height}, display, dark);
  }
  const int first = dl->VtxBuffer.Size;
  const MenuPage room = DrawMenuPage(dl, display.x, height, Tr("Soul Gem Run Shop", "Shop im Seelenstein-Durchlauf"), S(1500));
  const float cx = (room.a.x + room.b.x) / 2, width = room.b.x - room.a.x;

  // Right of the title: whose page it is and the run's Light Shards.
  const float top = room.classic ? room.a.y - S(56) : S(92);
  Shards(dl, room.b.x, top, S(34), page.coins(), kWhite, true);
  if (look.player >= 0) {
    const std::string who = With(Tr("Player %u", "Spieler %u"), uint32_t(look.player) + 1);
    const float x = room.b.x - S(190), w = TextSize(BoldFont(), S(25), who).x;
    dl->AddCircleFilled({x - w - S(18), top}, S(8), PlayerColor(uint32_t(look.player)));
    OutlinedLabel(dl, BoldFont(), S(25), {x - w, CapCentredY(top, S(25))}, kWhite, who, S(1.5f));
  }

  const ImGuiIO& io = ImGui::GetIO();
  const ImVec2 mouse{io.MousePos.x, io.MousePos.y - down};
  const bool moved = io.MouseDelta.x != 0.0f || io.MouseDelta.y != 0.0f, clicked = ImGui::IsMouseClicked(0);
  const auto over = [&](ImVec2 a, ImVec2 b) { return mouse.x >= a.x && mouse.x < b.x && mouse.y >= a.y && mouse.y < b.y; };

  // The cards, the chosen one a little larger and over the others.
  const std::vector<portal::run::ShopCard>& cards = page.cards();
  const float middle = room.classic ? room.a.y + S(270) : S(442), step = S(420);
  const float fit = room.classic ? 0.88f : 1.0f;
  const auto place = [&](size_t i) { return ImVec2{cx + (float(i) - float(cards.size() - 1) / 2) * step * fit, middle}; };
  for (int pass = 0; pass < 2; ++pass) {
    for (size_t i = 0; i < cards.size(); ++i) {
      const bool chosen = i == page.chosen();
      if (chosen != (pass == 1)) continue;
      DrawCard(dl, place(i), fit * (chosen ? 1.05f : 0.95f), cards[i].skylander, cards[i].sold, chosen, look);
    }
  }
  for (size_t i = 0; i < cards.size(); ++i) {
    const ImVec2 c = place(i);
    if (cards[i].sold || !over({c.x - S(180) * fit, c.y - S(262) * fit}, {c.x + S(180) * fit, c.y + S(262) * fit})) continue;
    if (moved || clicked) hit.over = i;
    hit.buy = clicked && i == page.chosen();
  }

  // What the button does now, below the cards.
  const float line = middle + S(262) * fit * 1.05f + S(66);
  std::string says;
  ImU32 says_col = kWhite;
  if (look.failed) {
    says = Tr("That didn't work, please try again.", "Das hat nicht geklappt, versuch es noch einmal.");
    says_col = kBackRed;
  } else if (!look.joined.empty()) {
    says = portal::run::IsPack(look.joined) ? run_way_text::With(run_way_text::kPackOpen, look.german, {look.joined})
                                            : With(Tr("%s joins your run.", "%s ist jetzt dabei."), look.joined);
    says_col = kGold;
  } else if (page.empty() && look.opens_in > 0) {
    says = run_way_text::ShopClosedText(look.opens_in, look.german);
  } else if (page.empty() && look.before_first) {
    says = run_way_text::kShopBeforeFirst.In(look.german);
  } else if (page.empty()) {
    says = Tr("Sold out until the next new level.", "Ausverkauft bis zum n\xC3\xA4" "chsten neuen Level.");
  } else if (!page.enough()) {
    says = page.missing() == 1
               ? Tr("Not enough Light Shards: one more needed.", "Zu wenig Lichtsplitter: Es fehlt noch einer.")
               : With(Tr("Not enough Light Shards: %u more needed.", "Zu wenig Lichtsplitter: Es fehlen noch %u."), page.missing());
    says_col = kBackRed;
  } else {
    says = With(Tr("Buy %s for your run.", "Hol %s in deinen Durchlauf."), page.chosen_name());
  }
  Centred(dl, BoldFont(), S(30), cx, cards.empty() ? middle : line, says_col, says, width);
  Centred(dl, BoldFont(), S(21), cx, (cards.empty() ? middle : line) + S(48), kDim,
          Tr("Light Shards and offers belong to this run. A new level brings other Skylanders.",
             "Lichtsplitter und Angebote geh\xC3\xB6ren zu diesem Durchlauf. Ein neues Level bringt andere Skylander."),
          width, false);

  // The buttons, which the mouse can press too.
  const size_t left = size_t(std::ranges::count_if(cards, [](const portal::run::ShopCard& card) { return !card.sold; }));
  float x = room.hints.x, buy0 = 0, buy1 = 0;
  const float y = room.hints.y;
  const int first_hint = dl->VtxBuffer.Size;
  if (left > 1) x += Hint(dl, {x, y}, "< / >", kHintGrey, Tr("Select", "Ausw\xC3\xA4hlen"), false);
  if (left > 0) {
    buy0 = x;
    const int buy_vertex = dl->VtxBuffer.Size;
    x += Hint(dl, {x, y}, "A", page.enough() ? kAcceptGreen : kHintGrey, Tr("Buy", "Kaufen"), true, "Enter");
    if (!page.enough()) FadeVertices(dl, buy_vertex, 0.55f);
    buy1 = x;
  }
  const float close0 = x;
  x += Hint(dl, {x, y}, "B", kBackRed, Tr("Close", "Schlie\xC3\x9F" "en"), true, "Esc");
  const float before = first_hint < dl->VtxBuffer.Size ? dl->VtxBuffer[first_hint].pos.x : 0;
  CentreHints(dl, room, first_hint, x);
  const float by = first_hint < dl->VtxBuffer.Size ? dl->VtxBuffer[first_hint].pos.x - before : 0;
  if (clicked && left > 0 && over({buy0 + by, y - S(8)}, {buy1 + by - S(14), y + S(38)})) hit.buy = true;
  if (clicked && over({close0 + by - S(6), y - S(8)}, {x + by, y + S(38)})) hit.close = true;

  if (down > 0) {
    for (int i = first; i < dl->VtxBuffer.Size; ++i) dl->VtxBuffer[i].pos.y += down;
  }
  return hit;
}

}  // namespace skylanders::menu_draw
