#pragma once

// How a row of the settings is shown, the same in the games' F4 menu and in the launcher: its small symbol and the
// heading it stands under. The settings are known by their cvar, rows without one (Preset, Quit the game) by their
// English name. No drawing library here: a symbol is strokes on a field of 24 x 24, handed to the caller.

#include <algorithm>
#include <cstddef>
#include <cstdlib>
#include <cstring>
#include <string_view>
#include <utility>
#include <vector>

namespace skylanders::setting_look {

struct Heading {
  const char* en;
  const char* de;
};
// texts: 0 with 1
inline constexpr Heading kHeadings[] = {
    {"", ""},
    {"Picture", "Bild"},
    {"Effects", "Effekte"},
    {"Window", "Fenster"},
    {"Speed", "Tempo"},
    {"Graphics card", "Grafikkarte"},
    {"Playing", "Spielen"},
    {"More players", "Mehr Spieler"},
    {"Sound", "Ton"},
    {"On the screen", "Auf dem Bildschirm"},
    {"Portal", "Portal"},
    {"Portal menu", "Portal-Men\xC3\xBC"},
    {"Swapping", "Tauschen"},
    {"Buttons", "Tasten"},
    {"Keyboard and mouse", "Tastatur und Maus"},
    {"Controller", "Controller"},
    {"Cheats", "Cheats"},
    {"Help", "Hilfe"},
};
enum HeadingId {
  kNoHeading, kPicture, kEffects, kWindow, kSpeed, kCard, kPlaying, kPlayers, kSound, kScreen, kPortal, kPortalMenu,
  kSwapping, kButtons, kKeyboard, kController, kCheats, kHelp
};

// The symbols: strokes divided by '|'. "x y x y ..." is a line through those points, "o x y r" a circle, "." before it
// a filled one.
inline constexpr const char* kSliders = "3 7 21 7|3 12 21 12|3 17 21 17|.o 9 7 2.6|.o 15 12 2.6|.o 8 17 2.6";
inline constexpr const char* kScreenShape = "3 5 21 5 21 17 3 17 3 5|8 21 16 21|12 17 12 21";
inline constexpr const char* kCube = "12 3 20 7.5 20 16.5 12 21 4 16.5 4 7.5 12 3|4 7.5 12 12 20 7.5|12 12 12 21";
inline constexpr const char* kStar = "12 2.5 14.8 9.2 21.5 12 14.8 14.8 12 21.5 9.2 14.8 2.5 12 9.2 9.2 12 2.5";
inline constexpr const char* kHills = "3 17 7 15 10 8 12 6 14 8 17 15 21 17|3 21 21 21";
inline constexpr const char* kGrid = "4 4 20 4 20 20 4 20 4 4|4 12 20 12|12 4 12 20";
inline constexpr const char* kSteps = "4 20 4 14 9 14 9 9 14 9 14 4 20 4";
inline constexpr const char* kSun =
    "o 12 12 4|12 2 12 5|12 19 12 22|2 12 5 12|19 12 22 12|5 5 7 7|17 17 19 19|19 5 17 7|7 17 5 19";
inline constexpr const char* kCorners = "4 9 4 4 9 4|15 4 20 4 20 9|20 15 20 20 15 20|9 20 4 20 4 15";
inline constexpr const char* kGauge = "4 17 3.2 13 5 8.5 8.5 5.4 12 4.5 15.5 5.4 19 8.5 20.8 13 20 17|12 15 16.5 9.5|.o 12 15 1.8";
inline constexpr const char* kChip = "7 7 17 7 17 17 7 17 7 7|10 3 10 7|14 3 14 7|10 17 10 21|14 17 14 21|3 10 7 10|3 14 7 14|17 10 21 10|17 14 21 14";
inline constexpr const char* kGlobe = "o 12 12 9|3 12 21 12|12 3 8.4 7 7.6 12 8.4 17 12 21 15.6 17 16.4 12 15.6 7 12 3";
inline constexpr const char* kSkip = "4 5 12 12 4 19 4 5|12 5 20 12 12 19 12 5";
inline constexpr const char* kSpeech = "4 5 20 5 20 16 11 16 7 20 7 16 4 16 4 5|8 10.5 16 10.5";
inline constexpr const char* kPeople = "o 8.5 8 3.2|o 16.5 9 2.6|2.5 19 3.5 15 6 13.4 11 13.4 13.5 15 14.5 19|16 14 19 14.6 21 16.5 21.5 19";
inline constexpr const char* kPerson = "o 12 8 4|4 20.5 5.5 16 9 14.4 15 14.4 18.5 16 20 20.5";
inline constexpr const char* kSpeaker = "4 9.5 8 9.5 13 5 13 19 8 14.5 4 14.5 4 9.5|16 9 17.4 12 16 15|18.6 6.4 21 12 18.6 17.6";
inline constexpr const char* kClock = "o 12 12 9|12 6.5 12 12 16 14.4";
inline constexpr const char* kRing = "o 12 14 3|3 14 5 10.5 9 8.8 15 8.8 19 10.5 21 14 19 17.5 15 19.2 9 19.2 5 17.5 3 14|12 2.5 12 6";
inline constexpr const char* kCards = "4 7 14 7 14 20 4 20 4 7|8 7 8 4 19 4 19 17 14 17";
inline constexpr const char* kSwap = "4 9 19 9 15 5|20 15 5 15 9 19";
inline constexpr const char* kWheelShape = "o 12 12 9|o 12 12 3|12 3 12 9|12 15 12 21|3 12 9 12|15 12 21 12";
inline constexpr const char* kPad = "7 7 17 7 20.5 10 22 17 19.5 18.5 16 15 8 15 4.500 18.500 2 17 3.500 10 7 7|7 11 10 11|8.500 9.500 8.500 12.500|.o 16.500 11 1.300";
inline constexpr const char* kKeys = "3 6 21 6 21 18 3 18 3 6|6.500 10 7.500 10|11.500 10 12.500 10|16.500 10 17.500 10|8 14.500 16 14.500";
inline constexpr const char* kMouse = "12 3 16 4.500 17.500 8 17.500 16 16 19.500 12 21 8 19.500 6.500 16 6.500 8 8 4.500 12 3|12 6.500 12 10";
inline constexpr const char* kCamera = "3 8 8 8 9.500 5 14.500 5 16 8 21 8 21 19 3 19 3 8|o 12 13 3.500";
inline constexpr const char* kHeart = "12 20 5 14 3 10.500 3.600 7 6.500 5 9.500 5.500 12 8.500 14.500 5.500 17.500 5 20.400 7 21 10.500 19 14 12 20";
inline constexpr const char* kCoin = "o 12 12 9|o 12 12 5.500";
inline constexpr const char* kBolt = "13 2.500 5 14 11 14 10 21.500 19 9.500 13 9.500 13 2.500";
inline constexpr const char* kCup = "7 4 17 4 16.500 10 14 13 10 13 7.500 10 7 4|7 6 3.500 6 4 9.500 7.500 10.500|17 6 20.500 6 20 9.500 16.500 10.500|12 13 12 18|8 20 16 20";
inline constexpr const char* kPaper = "6 3 14.500 3 19 7.500 19 21 6 21 6 3|9.500 12 15.500 12|9.500 16 15.500 16";
inline constexpr const char* kFolder = "3 6 9 6 11 8.500 21 8.500 21 19 3 19 3 6";
inline constexpr const char* kPower = "12 3 12 11|7 6.200 4.500 9 4 13 6 17.500 10 20 14 20 18 17.500 20 13 19.500 9 17 6.200";
inline constexpr const char* kEye = "2.500 12 6 7.500 12 5.500 18 7.500 21.500 12 18 16.500 12 18.500 6 16.500 2.500 12|o 12 12 3";
inline constexpr const char* kUpdate = "12 3 12 15|7 10.500 12 15.500 17 10.500|4 20 20 20";
inline constexpr const char* kNote = "9 18 9 5 19 3 19 16|o 6.500 18 2.500|o 16.500 16 2.500";
inline constexpr const char* kDot = "o 12 12 4";

struct Look {
  const char* symbol;
  HeadingId heading;
};

// `cvar` empty: a row without a setting, by its English name.
inline Look LookOf(std::string_view cvar, std::string_view english) {
  struct Row {
    std::string_view name;  // a '*' at the end: every name that begins so
    Look look;
  };
  static constexpr Row kRows[] = {
      {"Preset", {kSliders, kPicture}},
      {"resolution_scale", {kScreenShape, kPicture}},
      {"scene_size", {kCube, kPicture}},
      {"present_effect", {kStar, kPicture}},
      {"present_cas_additional_sharpness", {kSliders, kPicture}},
      {"present_dither", {kHills, kPicture}},
      {"anisotropic_override", {kGrid, kPicture}},
      {"fxaa_follow_resolution_scale", {kSteps, kEffects}},
      {"swap_post_effect", {kSteps, kEffects}},
      {"bloom_strength", {kSun, kEffects}},
      {"motion_blur_strength", {kHills, kEffects}},
      {"fullscreen", {kCorners, kWindow}},
      {"monitor", {kScreenShape, kWindow}},
      {"resolution", {kScreenShape, kWindow}},
      {"ultrawide_hud", {kCorners, kWindow}},
      {"frame_rate_limit", {kGauge, kSpeed}},
      {"vsync", {kClock, kSpeed}},
      {"render_target_path_d3d12", {kChip, kCard}},
      {"d3d12_adapter", {kChip, kCard}},
      {"gpu_backend", {kChip, kCard}},
      {"language", {kGlobe, kPlaying}},
      {"skip_*", {kSkip, kPlaying}},
      {"movie_skip_buttons", {kSkip, kPlaying}},
      {"figure_intro_seconds", {kSkip, kPlaying}},
      {"older_skylanders_full_strength", {kHeart, kPlaying}},
      {"nightmare_from_start", {kBolt, kPlaying}},
      {"extra_players*", {kPeople, kPlayers}},
      {"discord_presence", {kSpeech, kScreen}},
      {"game_volume", {kSpeaker, kSound}},
      {"audio_channels", {kSpeaker, kSound}},
      {"show_fps", {kClock, kScreen}},
      {"debug_overlay_compact_stats", {kClock, kScreen}},
      // Core of Light's own and the 3DS games' (no headings there).
      {"figures_only_mine", {kPerson, kNoHeading}},
      {"figures_marks", {kStar, kNoHeading}},
      {"figures_progress", {kSliders, kNoHeading}},
      {"title_music", {kNote, kNoHeading}},
      {"music_volume", {kSpeaker, kNoHeading}},
      {"animations", {kBolt, kNoHeading}},
      {"handheld", {kPad, kNoHeading}},
      {"choose_*", {kFolder, kNoHeading}},
      {"portable_data", {kFolder, kNoHeading}},
      {"export_*", {kUpdate, kNoHeading}},
      {"import_*", {kUpdate, kNoHeading}},
      {"check_updates", {kUpdate, kNoHeading}},
      {"check_game_files", {kEye, kNoHeading}},
      {"reset_shader_cache", {kPower, kNoHeading}},
      {"report_problem", {kPaper, kNoHeading}},
      {"im_language", {kGlobe, kNoHeading}},
      {"sc_language", {kGlobe, kNoHeading}},
      {"sc_wiiu", {kRing, kNoHeading}},
      {"im_wiiu", {kRing, kNoHeading}},
      {"scale", {kScreenShape, kNoHeading}},
      {"msaa", {kSteps, kNoHeading}},
      {"aniso", {kGrid, kNoHeading}},
      {"tex_filter", {kGrid, kNoHeading}},
      {"layout", {kScreenShape, kNoHeading}},
      {"split", {kCards, kNoHeading}},
      {"pip*", {kCorners, kNoHeading}},
      {"volume", {kSpeaker, kNoHeading}},
      {"speed", {kGauge, kNoHeading}},
      {"real_portal", {kRing, kNoHeading}},
      {"auto_backup", {kFolder, kNoHeading}},
      {"free_camera_mouse", {kMouse, kNoHeading}},
      {"free_camera*", {kCamera, kNoHeading}},
      {"portal_mode", {kRing, kPortal}},
      {"portal_audio", {kSpeaker, kPortal}},
      {"portal_speaker_*", {kSpeaker, kPortal}},
      {"portal_trap_light", {kSun, kPortal}},
      {"portal_shared_progress", {kPeople, kPortal}},
      {"portal_menu_open_buttons", {kCards, kButtons}},
      {"portal_menu_animations", {kStar, kPortalMenu}},
      {"portal_menu_owned_only", {kPerson, kPortalMenu}},
      {"portal_menu_owned_first", {kPerson, kPortalMenu}},
      {"portal_menu_take_off", {kPerson, kPortalMenu}},
      {"portal_menu*", {kCards, kPortalMenu}},
      {"portal_swap_wheel*", {kWheelShape, kSwapping}},
      {"portal_swap_*", {kEye, kSwapping}},
      {"portal_item_off_buttons", {kRing, kButtons}},
      {"portal_quick_swap_buttons", {kSwap, kButtons}},
      {"player_menu_buttons", {kPerson, kButtons}},
      {"gather_buttons", {kPeople, kButtons}},
      {"settings_menu_buttons", {kSliders, kButtons}},
      {"Button overview", {kPad, kButtons}},
      {"mnk_mode", {kKeys, kKeyboard}},
      {"keyboard_player", {kPerson, kKeyboard}},
      {"keybind_*", {kKeys, kNoHeading}},
      {"bind_*", {kKeys, kNoHeading}},
      {"button_prompts", {kPad, kController}},
      {"controller_in_background", {kPad, kController}},
      {"pad_*", {kPad, kNoHeading}},
      {"show_cheats", {kEye, kCheats}},
      {"cheats_pause_achievements", {kCup, kCheats}},
      {"cheat_no_health_loss", {kHeart, kCheats}},
      {"cheat_full_gold", {kCoin, kCheats}},
      {"cheat_gold_multiplier", {kCoin, kCheats}},
      {"cheat_xp_multiplier", {kStar, kCheats}},
      {"cheat_gearbit_multiplier", {kCoin, kCheats}},
      {"cheat_*", {kBolt, kCheats}},
      {"unused_voice_lines", {kSpeech, kNoHeading}},
      {"Achievements", {kCup, kNoHeading}},
      {"Report a problem", {kPaper, kHelp}},
      {"report_last_seconds", {kPaper, kHelp}},
      {"All settings (for developers)", {kSliders, kHelp}},
      {"Open the mods folder", {kFolder, kHelp}},
      {"Open the player menu", {kPerson, kNoHeading}},
      {"Restart the game", {kPower, kHelp}},
      {"Quit the game", {kPower, kHelp}},
  };
  const std::string_view name = cvar.empty() ? english : cvar;
  for (const Row& row : kRows) {
    const bool begins = !row.name.empty() && row.name.back() == '*';
    if (begins ? name.substr(0, row.name.size() - 1) == row.name.substr(0, row.name.size() - 1) : name == row.name) {
      return row.look;
    }
  }
  return {kDot, kNoHeading};
}

// Puts a page's rows together under their headings, which keep the order they first come in; a row without a heading
// stays behind the one before it. `heading(row)` gives a row's HeadingId.
template <typename Row, typename Heading>
void Arrange(std::vector<Row>& rows, const Heading& heading) {
  std::vector<HeadingId> seen, of;
  for (const Row& row : rows) {
    HeadingId id = heading(row);
    if (id == kNoHeading && !of.empty()) id = of.back();
    of.push_back(id);
    if (std::find(seen.begin(), seen.end(), id) == seen.end()) seen.push_back(id);
  }
  std::vector<Row> arranged;
  arranged.reserve(rows.size());
  for (const HeadingId id : seen) {
    for (size_t i = 0; i < rows.size(); ++i) {
      if (of[i] == id) arranged.push_back(std::move(rows[i]));
    }
  }
  rows = std::move(arranged);
}

// A list whose rows differ in height (a heading above some): how many rows fit into `room` from `first` on, at least one,
// and the first row from which the list shows up to row `to`.
inline size_t RowsFitting(const std::vector<float>& heights, size_t first, float room) {
  size_t rows = 0;
  for (float h = 0; first + rows < heights.size() && (h += heights[first + rows]) <= room;) ++rows;
  return std::max<size_t>(1, rows);
}
inline size_t FirstShowing(const std::vector<float>& heights, size_t to, float room) {
  if (heights.empty()) return 0;
  size_t first = std::min(to, heights.size() - 1);
  for (float h = heights[first]; first > 0 && (h += heights[first - 1]) <= room;) --first;
  return first;
}

// The heading above row `i` of an arranged page, or none: each at its first row, and none at all on a page that has
// only one. `look(i)` gives a row's Look, `count` is how many there are.
template <typename Looks>
HeadingId HeadingAbove(size_t i, size_t count, const Looks& look) {
  const HeadingId own = look(i).heading;
  if (own == kNoHeading) return kNoHeading;
  bool others = false;
  for (size_t k = 0; k < count; ++k) {
    if (k < i && look(k).heading == own) return kNoHeading;
    others = others || (look(k).heading != own && look(k).heading != kNoHeading);
  }
  return others ? own : kNoHeading;
}

// A symbol's strokes: `line(const float* xy, int points)` for a line, `circle(x, y, radius, filled)` for a circle, all
// in the 24 x 24 field.
template <typename Line, typename Circle>
void Strokes(const char* symbol, const Line& line, const Circle& circle) {
  constexpr int kMost = 32;
  const char* at = symbol;
  while (at && *at) {
    const bool filled = *at == '.';
    if (filled) ++at;
    const bool round = *at == 'o';
    if (round) ++at;
    float v[2 * kMost];
    int n = 0;
    while (*at && *at != '|' && n < 2 * kMost) {
      char* end = nullptr;
      v[n] = std::strtof(at, &end);
      if (end == at) break;
      ++n;
      at = end;
      while (*at == ' ') ++at;
    }
    if (round && n >= 3) circle(v[0], v[1], v[2], filled);
    if (!round && n >= 4) line(v, n / 2);
    at = std::strchr(at, '|');
    if (at) ++at;
  }
}

}  // namespace skylanders::setting_look
