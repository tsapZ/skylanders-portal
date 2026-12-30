#include "portal_rex/movie_skip.h"

#include <algorithm>
#include <cctype>
#include <chrono>
#include <mutex>
#include <sstream>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal_rex/portal_menu_input.h"

// Start by default: it does nothing else while a movie plays, and A is easily pressed by accident
// on the way into one (a dialog's last line).
REXCVAR_DEFINE_STRING(movie_skip_buttons, "start", "Game",
                      "Controller buttons that skip the movie that is playing, comma-separated "
                      "(start, a, b, x, y, back); none for off");
// For test runs (2026-12-18): the dev kit's level sweeps sat through every level's intro movie, so their load times were
// the movies' lengths (Swap Force 35 to 105 s a level, the load itself about 4 s). Every movie then ends as early as a
// skip button ends it (kEarliestSkip). Not in the settings menu; off unless a test run sets it.
REXCVAR_DEFINE_BOOL(movie_skip_all, false, "Game",
                    "End every movie as soon as it starts, as if it had been skipped (for test runs)");

namespace skylanders {
namespace {

constexpr uint16_t kButtonB = 0x2000;  // X_INPUT_GAMEPAD_B

std::mutex g_mutex;
uint32_t g_movie = 0;       // the HBINK seen last
uint32_t g_last_frame = 0;  // its frame then
uint32_t g_last_frames = 0;  // and its length
uint32_t g_skipped = 0;     // the movie whose Frames was set, its own Frames, and the frame written there
uint32_t g_skipped_frames = 0;
uint32_t g_skipped_at = 0;
std::chrono::steady_clock::time_point g_last_check{};  // when a movie was asked about last
std::chrono::steady_clock::duration g_played{};        // how long this movie has really played
bool g_wanted = false;                                 // a skip button was pressed in this movie
bool g_loops = false;                                  // it started over by itself: a menu's background

// The games' scripts set things up behind a movie. Imaginators' Doomlander fights start a delay of 1.0 s with the movie
// and only then put Kaos into the arena (DoomlanderBattle_CreationPhase, disabledEntityToSpawnDuringMovie); a movie
// that was gone sooner left him out, and his talk in the fight never ended (ImaginatorsRecomp #38). Twice that, because
// the game's clock runs behind when it is slow.
constexpr std::chrono::milliseconds kEarliestSkip{2000};
// Longer between two frames: the game was held (our menus do that) or hung. That is no time the movie played, nor did
// the game's clock go on, and a button pressed in it was meant for the menu.
constexpr std::chrono::milliseconds kHeld{250};

uint32_t Load(const uint8_t* p) {
  return uint32_t(p[0]) << 24 | uint32_t(p[1]) << 16 | uint32_t(p[2]) << 8 | uint32_t(p[3]);
}

void Store(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v >> 24);
  p[1] = uint8_t(v >> 16);
  p[2] = uint8_t(v >> 8);
  p[3] = uint8_t(v);
}

// The setting's buttons as X_INPUT_GAMEPAD bits, parsed again only when it changes.
uint16_t SkipMask() {
  static std::string cached_value = "\x01";
  static uint16_t cached = 0;
  const std::string value = REXCVAR_GET(movie_skip_buttons);
  if (value == cached_value) return cached;
  uint16_t mask = 0;
  std::stringstream list(value);
  std::string name;
  while (std::getline(list, name, ',')) {
    name.erase(std::remove(name.begin(), name.end(), ' '), name.end());
    std::transform(name.begin(), name.end(), name.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    if (name.empty() || name == "none" || name == "off") continue;
    const uint16_t bit = menu_input::ButtonByName(name);
    if (bit) {
      mask |= bit;
    } else {
      REXLOG_WARN("Movie skip: ignoring unknown button '{}'", name);
    }
  }
  cached_value = value;
  cached = mask;
  return mask;
}

}  // namespace

void MovieEndCheck(uint8_t* membase, uint32_t hbink) {
  if (!membase || !hbink) return;
  uint8_t* movie = membase + hbink;
  const uint32_t frame = Load(movie + 12);
  const uint32_t frames = Load(movie + 8);
  // Pressed since the last frame of any movie; taken every frame so that a press from before
  // this movie (or from the game) doesn't skip it at its start.
  uint16_t pressed = menu_input::TakeNewPresses();
  std::lock_guard lock(g_mutex);
  const bool fresh = hbink != g_movie || frame < g_last_frame;
  // No movie for a while: the presses are from the game in between. The address and the frame alone don't say it: a
  // movie skipped at its frame 1 and the next one at the same address, at its frame 1, looked like one movie, and
  // so every movie after it ended at once by a button pressed long before (ImaginatorsRecomp #38).
  const auto now = std::chrono::steady_clock::now();
  const bool old_presses =
      now - g_last_check > std::chrono::milliseconds(500) && (g_skipped == hbink || frame <= 1);  // not a movie that stalled
  if (now - g_last_check > kHeld) {
    pressed = 0;
  } else {
    g_played += now - g_last_check;
  }
  g_last_check = now;
  // A movie the game loops (a menu background) started over: its own length again. Only while its Frames is still the
  // frame the skip wrote: a new movie opened at the same address has its own Frames from its header (2026-12-18,
  // SuperChargers: NAT2_Intro, 2177 frames, after a skipped Nat1_Intro got Nat1's 1693 and ended 16 s early; a movie
  // shorter than the skipped one would have played in a loop until skipped).
  // Such a movie takes no buttons from then on: Start belongs to the menu in front of it.
  if (hbink != g_movie || old_presses) {
    g_loops = false;
  } else if (frame < g_last_frame) {
    g_loops = frames == (g_skipped == hbink ? g_skipped_at : g_last_frames);
  }
  if (fresh && g_skipped == hbink && frame < g_last_frame && frames == g_skipped_at) {
    Store(movie + 8, g_skipped_frames);
  }
  if (fresh) g_skipped = 0;
  if (fresh || old_presses) {
    g_played = {};
    g_wanted = false;
  }
  g_movie = hbink;
  g_last_frame = frame;
  g_last_frames = Load(movie + 8);  // its own again after a skip
  // With the games' switch for dialogue on (skip_talks, the same name in all six) B ends a movie too: a player can't tell a
  // movie from a scene the game draws (SuperChargersRecomp #26, HUB10_Intro.bk2). Asked only after a press of B.
  const bool talks = (pressed & kButtonB) && rex::cvar::GetFlagByName("skip_talks") == "true";
  const bool skip = (pressed & SkipMask()) || talks || REXCVAR_GET(movie_skip_all);
  if (fresh || old_presses || g_loops || menu_input::MenuOpen() || frame >= frames) return;
  if (skip) {
    g_wanted = true;
    // The game took the same press for its own once the movie was gone: Start opened the pause menu.
    menu_input::HideUntilReleased(uint16_t(SkipMask() | kButtonB));
  }
  if (!g_wanted || g_played < kEarliestSkip) return;
  g_wanted = false;
  g_skipped = hbink;
  g_skipped_frames = frames;
  g_skipped_at = frame;
  Store(movie + 8, frame);
  REXLOG_INFO("Movie: skipped at frame {} of {}", frame, frames);
}

Setting MovieSkipSetting() {
  Setting s{"movie_skip_buttons", "Skip movies with a button", "Filme per Taste \xC3\xBC" "berspringen",
            "Ends the movie that is playing when you press this button, as if it had played out. "
            "Scenes the game draws itself are not movies and play as usual. "
            "B does it too while the setting for skipping dialogue with B is on.",
            "Beendet den laufenden Film, wenn du diese Taste dr\xC3\xBC" "ckst, als w\xC3\xA4re er zu Ende "
            "gelaufen. Szenen, die das Spiel selbst zeichnet, sind keine Filme und laufen wie immer. "
            "Mit der Einstellung zum Dialog mit B geht es auch mit B.",
            {{"none", "Off", "Aus"},
             {"start", "Start", "Start"},
             {"a", "A", "A"},
             {"start,a", "Start or A", "Start oder A"}}};
  return s;
}

}  // namespace skylanders
