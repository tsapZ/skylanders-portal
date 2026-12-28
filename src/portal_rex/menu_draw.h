#pragma once

// Drawing helpers shared by the Skylanders-style menus (portal menu, player menu): fonts, colours,
// a 1080p-based scale, outlined text, gradients, the gold-framed panel and button hints. Everything
// draws straight into an ImDrawList; UI thread only.

#include <cstddef>
#include <cstdint>
#include <memory>
#include <string>
#include <string_view>
#include <vector>

#include <imgui.h>

namespace skylanders {
struct FigureImage;  // portal_menu.h
}  // namespace skylanders

namespace skylanders::menu_draw {

// Adds the fonts the menus draw with (Segoe UI Black/Bold where available). Call from
// ReXApp::OnConfigureFonts; without it the menus fall back to the default font.
void AddFonts(ImFontAtlas* atlas);
ImFont* TitleFont();
ImFont* BoldFont();
// The usable UI font paths in preference order (bundled fonts/ first, then OS font dirs), so a
// caller whose first load fails can try the rest. Empty if none exists.
std::vector<std::string> FindDefaultUiFontPaths(bool bold = false);
// Returns the first of FindDefaultUiFontPaths, or empty if none. Kept for existing callers.
std::string FindDefaultUiFontPath(bool bold = false);

// Sizes are given in 1080p units; SetScale(display height / 1080) once per frame.
void SetScale(float pixels_per_unit);
float S(float v);

inline ImU32 Rgba(int r, int g, int b, int a = 255) { return IM_COL32(r, g, b, a); }
inline const ImU32 kGold = IM_COL32(244, 196, 84, 255);
inline const ImU32 kGoldDark = IM_COL32(150, 104, 30, 255);
inline const ImU32 kWhite = IM_COL32(255, 255, 255, 255);
inline const ImU32 kDim = IM_COL32(205, 214, 238, 255);
inline const ImU32 kInk = IM_COL32(22, 20, 32, 255);
inline const ImU32 kAcceptGreen = IM_COL32(76, 175, 80, 255);
inline const ImU32 kBackRed = IM_COL32(232, 73, 43, 255);
inline const ImU32 kDetailsBlue = IM_COL32(46, 134, 222, 255);
inline const ImU32 kYellow = IM_COL32(230, 180, 40, 255);
inline const ImU32 kHintGrey = IM_COL32(78, 86, 120, 255);

// Player 1 blue, 2 red, 3 green, 4 yellow (guest user index 0-3).
ImU32 PlayerColor(uint32_t user);

void Label(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col, std::string_view text,
           float wrap = 0.0f);
// Text with a dark outline, for titles over busy backgrounds.
void OutlinedLabel(ImDrawList* dl, ImFont* font, float size, ImVec2 pos, ImU32 col,
                   std::string_view text, float outline, float wrap = 0.0f);
ImVec2 TextSize(ImFont* font, float size, std::string_view text, float wrap = 0.0f);
// The top to draw a one-line label of `size` at so its capitals are centred on `centre_y`, for
// labels in a box (tabs, chips, buttons, hints): the menus' fonts have Segoe UI's proportions (the
// game fonts are fitted to them), so the capitals' middle is 0.548 of the size below the top.
float CapCentredY(float centre_y, float size);

// A rounded rectangle with a vertical gradient.
void GradientRect(ImDrawList* dl, ImVec2 a, ImVec2 b, ImU32 top, ImU32 bottom, float rounding,
                  ImDrawFlags flags = 0);

// The menus' panel: slightly see-through dark blue, a magic glow from the top, a gold frame. `glow` false: without the glow,
// for something as small as a card (it would shine out at the top).
void DrawPanel(ImDrawList* dl, ImVec2 p0, ImVec2 p1, bool glow = true);

// Which input the hints show (SwapForceRecomp #63): the keyboard's keys after a key, the
// controller's buttons after a pad button, cross-fading in a quarter second. The menus say what
// they read; `now` sets it without the fade (when a menu opens, from what opened it). UI thread.
void UseKeyboardHints(bool keyboard, bool now = false);

// A controller button or key hint: a coloured round glyph for face buttons, a pill otherwise.
// With a `key` (the keyboard's key for it) the glyph turns into that key, as a key cap, while the
// keyboard is in use. Returns the width it took, including the gap to the next hint.
float Hint(ImDrawList* dl, ImVec2 pos, std::string_view glyph, ImU32 glyph_col,
           std::string_view label, bool round, std::string_view key = {});
float HintWidth(std::string_view glyph, std::string_view label, bool round, std::string_view key = {});

// A row of tabs from `a` to `right`, 46 high (the portal menu's categories, the settings pages;
// portal/tab_row.h, SkylandersCoreOfLight #201): full size when all fit, else smaller type, else a
// window that holds the chosen tab with an arrow at each end that has more. `first` keeps the
// window from frame to frame. Returns the tab clicked this frame (on an arrow: the next hidden tab
// that way) when `clickable`, else -1.
int DrawTabRow(ImDrawList* dl, ImVec2 a, float right, const std::vector<std::string>& titles, size_t active,
               size_t& first, bool clickable);

// The game's picture for an art key (portal_menu.h SetArtImageProvider) as a texture, kept once
// made; a null id while there is none (yet). Lives in portal_menu.cpp, which owns the textures.
ImTextureID GameArtTexture(const std::string& key);
// The picture itself, to measure it; null while there is none (yet).
std::shared_ptr<const FigureImage> GameArtImage(const std::string& key);

// A figure's picture (portal_menu.h SetFigureImageProvider) by its id and variant as a texture, the same one the
// menus show; a null id while there is none (yet). Lives in portal_menu.cpp too.
ImTextureID FigurePictureTexture(uint16_t id, uint16_t variant);

// The menus' stone frame (morpheus284's card rim from Core of Light, CC BY 4.0, built into the program) as a texture,
// with its size in pixels; a null id when it couldn't be made (DrawPanel then keeps the gold rim alone). Lives in
// portal_menu.cpp, which owns the textures.
ImTextureID MenuFrameTexture(ImVec2& size);

// The settings' example of the resolution's steps (assets/setting_resolution.png: 1x to 4x, two by two) as a texture; a
// null id when it couldn't be made. Lives in portal_menu.cpp too.
ImTextureID ResolutionStepsTexture();

// A list's first shown row. The mouse wheel (when `wheel_on`) moves it a row per notch and leaves
// the chosen row where it is; it follows the chosen row only when that changes (the keys, the pad),
// so the choice stays in view (SwapForceRecomp #65, as Core of Light's settings). `followed` is the
// chosen row it last followed, `wheel` the part of a notch left over (a touchpad's small steps add
// up); both belong to the list. UI thread.
void ScrollList(size_t& first, size_t& followed, float& wheel, size_t chosen, size_t visible,
                size_t total, bool wheel_on);

// Multiplies the alpha of every vertex drawn into `dl` since `first_vertex` (a fade-in).
void FadeVertices(ImDrawList* dl, int first_vertex, float alpha);

// True when the menus should speak German, by TextLanguage(). The game itself may speak another language then (its disc has no
// German), so a text looked for on the disc in German may not be there.
bool GermanText();
// The language of our texts as the `language` setting names it ("french"): menu_language, else what the game
// runs in, or the PC's language where the disc lacks that (texts::LanguageOfMenus).
std::string TextLanguage();

}  // namespace skylanders::menu_draw
