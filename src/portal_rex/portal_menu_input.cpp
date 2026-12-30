#include "portal_rex/portal_menu_input.h"
#include "portal_rex/network_pad.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstring>
#include <mutex>
#include <sstream>
#include <string>
#include <thread>
#include <tuple>
#include <unordered_map>
#include <utility>
#include <vector>

#include <rex/input/device_assignment.h>
#include <rex/input/flags.h>
#include <rex/input/input_driver.h>
#include <rex/input/input_system.h>
#include <rex/input/mnk/mnk_input_driver.h>
#include <rex/input/nop/nop_input_driver.h>
#include <rex/input/sdl/sdl_input_driver.h>
#if REX_PLATFORM_WIN32
#include <rex/input/xinput/xinput_input_driver.h>
#endif
#include <rex/logging.h>

#include <SDL3/SDL_hints.h>

#include "dev/input_script.h"
#include "dev/where.h"
#include "portal/gone_pads.h"
#include "portal/player_columns.h"
#include "portal/twin_pads.h"
#include "portal_rex/input_pictures.h"
#include "portal_rex/player_menu.h"
#include "portal_rex/remapper_check.h"

REXCVAR_DEFINE_BOOL(controller_in_background, false, "Input",
                    "Controllers keep working while the game window is in the background (another window or "
                    "screen in front); the keyboard only works with the game in front");
REXCVAR_DEFINE_BOOL(controller_hide_remapped, true, "Input",
                    "Leave out the second entry of a controller that shows up twice, else every press counts for "
                    "two players: the real PlayStation controller while DS4Windows or DualSenseX runs, and of two "
                    "entries whose buttons always go down and up together the later one");
REXCVAR_DEFINE_STRING(portal_menu_open_buttons, "guide,back+start,hold_back", "Portal",
                      "Controller buttons that open the portal menu, comma-separated: a button "
                      "(guide, back, start, a, b, x, y, lb, rb, ls, rs, up, down, left, right), a "
                      "chord joined with + (back+start), or hold_<button> to hold it");
REXCVAR_DEFINE_STRING(portal_item_off_buttons, "back+y", "Portal",
                      "Controller buttons that take the item (magic item, adventure pack) off the "
                      "portal without opening the menu; same format as portal_menu_open_buttons, "
                      "empty for none");
REXCVAR_DEFINE_STRING(player_menu_buttons, "ls+rs", "Input",
                      "Controller buttons that open the player menu (which controller plays as "
                      "which player); same format as portal_menu_open_buttons, empty for none");
REXCVAR_DEFINE_STRING(settings_menu_buttons, "back+rb", "Input",
                      "Controller buttons that open the settings menu; same format as "
                      "portal_menu_open_buttons, empty for none");
// The Skylander played before back on the portal without the menu (an idea from a PC portal tool:
// quick swaps between two favourites).
REXCVAR_DEFINE_STRING(portal_quick_swap_buttons, "back+x", "Portal",
                      "Controller buttons that put the Skylander played before back on the portal "
                      "without opening the menu; same format as portal_menu_open_buttons, empty "
                      "for none");
// The wheel of eight Skylanders (SkylandersCoreOfLight #280): held, the right stick points, let go it swaps.
REXCVAR_DEFINE_STRING(portal_swap_wheel_buttons, "", "Portal",
                      "Controller buttons that open the swap wheel while they are held: point at a Skylander "
                      "with the right stick and let go; same format as portal_menu_open_buttons, empty for none");
REXCVAR_DEFINE_STRING(portal_swap_wheel_beside_buttons, "", "Portal",
                      "Controller buttons of a second swap wheel, only for magic items, traps, vehicles and sidekicks, which "
                      "the first one no longer has then; same format as portal_menu_open_buttons, empty for none");
REXCVAR_DEFINE_STRING(portal_swap_wheel_place, "skylander", "Portal",
                      "Where the swap wheel comes up: above the player's Skylander, or at the health bar")
    .allowed({"skylander", "bar"});
REXCVAR_DEFINE_BOOL(portal_swap_wheel_elements, true, "Portal",
                    "The swap wheel has a page for every element with up to eight of the player's Skylanders");
REXCVAR_DEFINE_BOOL(portal_swap_wheel_items, true, "Portal", "The swap wheel has pages with the player's magic items");
REXCVAR_DEFINE_BOOL(portal_swap_wheel_companions, true, "Portal",
                    "The swap wheel has pages with what else goes on the portal in this game: traps, vehicles or sidekicks");
// A controller button doing another button's job (F4 > Controller; SwapForceRecomp #71).
REXCVAR_DEFINE_STRING(pad_layout, "xbox", "Input",
                      "xbox: buttons by position (the bottom one is A, as on an Xbox pad); nintendo: on Nintendo "
                      "controllers by their labels (the right one is A), in the game and in the menus")
    .allowed({"xbox", "nintendo"});
REXCVAR_DEFINE_STRING(pad_map_a, "", "Input",
                      "What the A button does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_b, "", "Input",
                      "What the B button does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_x, "", "Input",
                      "What the X button does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_y, "", "Input",
                      "What the Y button does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_lb, "", "Input",
                      "What the left shoulder button does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_rb, "", "Input",
                      "What the right shoulder button does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_lt, "", "Input",
                      "What the left trigger does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_rt, "", "Input",
                      "What the right trigger does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_ls, "", "Input",
                      "What the left stick press does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
REXCVAR_DEFINE_STRING(pad_map_rs, "", "Input",
                      "What the right stick press does in the game: a, b, x, y, lb, rb, lt, rt, ls, rs, or off; empty: what it says on it");
// How strongly each player's controller vibrates (F4 > Controller; SwapForceRecomp #73).
REXCVAR_DEFINE_INT32(pad_rumble_p1, 100, "Input", "How strongly player 1's controller vibrates, 0-100 %")
    .range(0, 100);
REXCVAR_DEFINE_INT32(pad_rumble_p2, 100, "Input", "How strongly player 2's controller vibrates, 0-100 %")
    .range(0, 100);
REXCVAR_DEFINE_INT32(portal_menu_hold_ms, 600, "Portal",
                     "How long a hold_<button> entry of the *_buttons settings must be held")
    .range(100, 5000);
REXCVAR_DEFINE_INT32(portal_menu_chord_ms, 150, "Portal",
                     "How long the first button of an open chord is kept from the game while "
                     "waiting for the others")
    .range(0, 1000);
REXCVAR_DEFINE_INT32(keyboard_player, 1, "Input",
                     "Which player the keyboard plays as (1-2, the games have two); 2 tries co-op "
                     "with one controller")
    .range(1, 2);

namespace skylanders {
namespace {

using rex::X_RESULT;
using rex::X_STATUS;
using rex::input::DeviceId;
using rex::input::DeviceInfo;
using rex::input::InputDriver;
using rex::input::X_INPUT_GAMEPAD;
using rex::input::X_INPUT_STATE;
using skylanders::menu_input::ButtonAction;
using Clock = std::chrono::steady_clock;

constexpr size_t kActionCount = 10;
constexpr size_t kBuiltInActions = 7;  // the ones with a setting of their own here; the rest come from the game

class MenuInputDriver;

// A controller as it last moved. A change counts as input, not what is down: one that is switched off behind its receiver
// stands as it was last.
struct PadMoves {
  bool known = false;
  uint16_t buttons = 0;
  std::array<int, 6> axes{};
  // Whether it moved since the last call; the first one is a move only with `first`.
  bool Moved(const X_INPUT_GAMEPAD& pad, bool first) {
    const std::array<int, 6> at{int(int16_t(pad.thumb_lx)), int(int16_t(pad.thumb_ly)), int(int16_t(pad.thumb_rx)),
                                int(int16_t(pad.thumb_ry)), int(uint8_t(pad.left_trigger)) * 128,
                                int(uint8_t(pad.right_trigger)) * 128};
    bool change = !known || buttons != uint16_t(pad.buttons);
    for (size_t i = 0; i < at.size(); ++i) change = change || std::abs(at[i] - axes[i]) > 6000;
    if (!change) return false;
    const bool counts = known || first;
    known = true;
    buttons = uint16_t(pad.buttons);
    axes = at;
    return counts;
  }
};

struct DeviceRecord {
  MenuInputDriver* driver = nullptr;
  uint32_t ordinal = 0;
  bool synthetic = false;
  bool keyboard = false;  // the keyboard/mouse emulation, plays as keyboard_player
  bool remapped_twin = false;  // a real controller a remapper also shows as a virtual one: left out
  // The controller this one is a second entry of (portal/twin_pads.h), 0 for none. The game still sees it connected, but
  // untouched, so nobody's controller goes missing in the middle of a level.
  uint64_t copy_of = 0;
  std::string name;
  std::string guid;    // SDL's: bus, vendor and product
  uint32_t order = 0;  // connection order; `ordinal` is the slot it plays from (portal::PlacePads)
  bool in_play = false;  // has pressed something while the game had a player in a level: it keeps its slot
  std::optional<uint32_t> forced_user;  // set by SetDevicePlayer
  bool by_hand = false;  // forced_user is somebody's choice, not FirstPadIsPlayerOne's or a reconnect's
  bool by_first_press = false;  // FirstPadIsPlayerOne made it player 1
  bool not_playing = false;  // put into "Not playing" by hand (SetDevicePlayer, NotPlayingLocked)
  bool motors_on = false;  // the last vibration it got wasn't zero
  bool pressed = false;  // has pressed a button since the game started (FirstPadIsPlayerOne)
  bool in_hand = false;  // has given any input since the game started (NoteInputLocked)
  PadMoves moves;
  uint32_t inputs = 0;  // how often it moved, for WatchMenu
  // FirstPadIsPlayerOne moved this pad off player 1 for the pad that pressed first (its id): it plays as that pad's
  // own player, also after SetSlotUsers changes the order.
  std::optional<uint64_t> swapped_for;
  bool guest = false;    // the co-op add-on's network pad (SetDeviceGuest): mute until the game first has a player
  // A guest's own guest user (SetDeviceGuest): 1 (player 2) for the first guest, 3 and 2 (players 3 and 4) for the others.
  uint32_t guest_home = 1;
  bool was_muted = false;  // a guest muted at its last read (GetDeviceState: held buttons stay hidden when it gets live)
  // Open-button tracking.
  uint16_t last_buttons = 0;
  bool chord_fired = false;  // an open chord fired and its buttons are still down
  Clock::time_point hold_since{};
  uint16_t hold_buttons = 0;
  // Buttons that may start an open entry are kept from the game for a moment (see GuardTimes).
  uint16_t withheld = 0;   // down, not shown to the game yet
  uint16_t swallowed = 0;  // part of an entry that fired; hidden until released
  uint16_t replay = 0;     // released while withheld; shown to the game as a short tap
  Clock::time_point replay_until{};
  std::array<Clock::time_point, 16> pressed_at{};
  // After the menu closes, the device stays hidden until all its buttons are up.
  bool hidden_until_release = false;
  // A press the menu makes on the game's behalf (TapButton).
  uint16_t tap = 0;
  Clock::time_point tap_from{}, tap_until{};
  Clock::time_point tap_again_until{};  // TapButtonUntilEnd: pressed again until then
  uint16_t menu_tap = 0;  // TapButtonThroughMenu: reaches the game while a menu is open
  uint16_t pad_seen = 0;  // the buttons NoteLastPadLocked saw last
  uint16_t last_shown = 0;  // the buttons shown to the game last (TakeUserPresses)
  Clock::time_point menu_tap_from{}, menu_tap_until{};
};

std::mutex g_mutex;
std::unordered_map<uint64_t, DeviceRecord> g_devices;  // by DeviceId
std::array<std::function<void(DeviceId, uint32_t)>, kActionCount> g_handlers;
// Buttons newly pressed on any device since TakeNewPresses last took them (the movie skip).
std::atomic<uint16_t> g_new_presses{0};
// The same for the games' Skip talks option (TakeNewSkipPresses): its own copy, so that neither takes the other's
// presses (the Vicarious Visions games ask it every frame, also while a movie plays).
std::atomic<uint16_t> g_new_skip_presses{0};
// Buttons newly shown to the game per player (TakeUserPresses): none from a press made in a menu.
std::array<std::atomic<uint16_t>, 4> g_user_presses{};
std::array<std::atomic<bool>, 4> g_user_leaves{};  // NoteUserLeaves
std::atomic<bool> g_menu_open{false};
std::atomic<uint32_t> g_menu_users{~0u};  // whose controllers the open menu keeps from the game (SetMenuOwner): bit n, guest user n
std::atomic<bool> g_game_stopped{false};  // SetGameStopped
std::atomic<uint32_t> g_hidden_users{0};  // SetUserHidden: bit n, guest user n
std::atomic<uint32_t> g_stick_users{0};   // SetRightStickHidden, the same way
std::atomic<uint32_t> g_page_users{0};    // SetPageButtonsHidden, the same way
// The controller that pressed a button last (a DeviceId), for the hints' button pictures.
std::atomic<uint64_t> g_last_pad{0};
bool g_player_one_pressed = false;  // a real pad of player 1 pressed something (guarded by g_mutex)
// A co-op guest's network pad is mute for the game while the game has no player in a level (the title, its
// menus, a load: dev/where.h HasPlayer): the game makes whoever presses at the title player 1, and the guest is
// connected before the host's game is up (2026-11-29: the guest's A at the title took player 1, the host's own pad
// was left for "press A to join"; muting it only until the host's first press wasn't enough, that press often
// just skips the intro). Latched: once the game had a player in a level the guest stays live, so player 1 lifting
// their figure mid-level doesn't freeze player 2 (and SF/SC/IM, whose HasPlayer never falls back, behave the same;
// review 2026-11-29). A return to the title isn't covered.
std::atomic<bool> g_guest_live{false};
bool GuestMuted() {
  if (g_guest_live.load(std::memory_order_relaxed)) return false;
  if (!skylanders::dev::HasPlayer()) return true;
  g_guest_live.store(true, std::memory_order_relaxed);
  return false;
}
// SetGuestHomesLive: bit n, a guest playing as guest user n may reach the game.
std::atomic<uint32_t> g_guest_homes_live{0xFu};
uint32_t UserOfLocked(const DeviceRecord& record);
// Hidden from the game for its player alone (SetUserHidden). Called with g_mutex held.
bool UserHiddenLocked(const DeviceRecord& record) {
  const uint32_t users = g_hidden_users.load(std::memory_order_relaxed);
  if (!users) return false;
  const uint32_t user = UserOfLocked(record);
  return user < 32 && ((users >> user) & 1u);
}
// Kept from the game by the open menu: everybody's, or only its owner's (SetMenuOwner). Called with g_mutex held.
bool MenuHidesLocked(const DeviceRecord& record) {
  if (!g_menu_open.load()) return false;
  const uint32_t users = g_menu_users.load(std::memory_order_relaxed);
  if (users == ~0u) return true;
  const uint32_t user = UserOfLocked(record);
  return user >= 32 || ((users >> user) & 1u);
}
// A guest device mute for the game now: outside play, or its player may not join yet (SetGuestHomesLive). By the
// player it plays as now: the player menu may have moved it from its home (code review 2026-12-14).
bool GuestMutedLocked(const DeviceRecord& record) {
  if (!record.guest) return false;
  if (GuestMuted()) return true;
  // On a user nobody plays (a third guest in a game with two players, "Not playing" in the player menu) always: the
  // game's join of player 2 takes A from any controller (code review 2026-12-17).
  const uint32_t user = UserOfLocked(record);
  return user >= 32 || !UserPlays(user) || !((g_guest_homes_live.load(std::memory_order_relaxed) >> user) & 1u);
}
// What the game, the menus' buttons and the entries see of a guest's pad: nothing while it is mute. What it holds
// when it gets live stays hidden until let go, as on the keystroke path: a held A came out as a fresh press on the
// frame it got live, maybe at player 2's join (code review 2026-12-14). Every read of a pad goes through here.
void MuteGuestLocked(DeviceRecord& record, X_INPUT_GAMEPAD& pad) {
  const bool muted = GuestMutedLocked(record);
  if (record.guest && record.was_muted && !muted) record.swallowed |= uint16_t(pad.buttons);
  record.was_muted = muted;
  if (muted) std::memset(&pad, 0, sizeof(pad));
}
std::function<void()> g_menu_closer;  // UI thread only
std::atomic<bool> g_menu_closable{false};
std::optional<DeviceId> g_keyboard;
std::vector<DeviceId> g_connected;  // the devices the input system has now, without the ones left out
std::vector<DeviceInfo> g_devices_now;  // all of them, as the game or Look found them last
portal::TwinPads g_twins;  // which controllers are one that shows up twice; guarded by g_mutex
// Another connected controller plays for somebody. Not the keyboard and no guest's pad: whoever holds this one may have
// neither. A script's pad only counts beside another script's.
bool OtherPadPlaysLocked(const DeviceRecord& record) {
  for (const DeviceId id : g_connected) {
    const auto it = g_devices.find(uint64_t(id));
    if (it == g_devices.end() || &it->second == &record) continue;
    const DeviceRecord& other = it->second;
    if (!other.driver || other.keyboard || other.guest || (other.synthetic && !record.synthetic)) continue;
    if (UserPlays(UserOfLocked(other))) return true;
  }
  return false;
}
// In "Not playing" by hand: the game sees it untouched, its button entries still open the menus. Never the only one.
bool NotPlayingLocked(const DeviceRecord& record) {
  return record.not_playing && SilentForGame(UserOfLocked(record), true, OtherPadPlaysLocked(record));
}
portal::GonePads g_gone_pads;  // what was chosen for the ones that are gone; guarded by g_mutex

// Somebody has it in hand: a button, a trigger or a stick well off its middle. A second controller that lies there and a
// virtual one nobody uses never get here.
void NoteInputLocked(DeviceRecord& record, const X_INPUT_GAMEPAD& pad) {
  if (record.moves.Moved(pad, false)) ++record.inputs;
  if (record.in_hand) return;
  const auto off = [](int axis) { return std::abs(axis) > 12000; };
  record.in_hand = uint16_t(pad.buttons) != 0 || uint8_t(pad.left_trigger) > 60 || uint8_t(pad.right_trigger) > 60 ||
                   off(int16_t(pad.thumb_lx)) || off(int16_t(pad.thumb_ly)) || off(int16_t(pad.thumb_rx)) ||
                   off(int16_t(pad.thumb_ry));
}

// Plays for somebody: not in "Not playing", and not a fifth controller, which counts as player 1's only by its number.
bool PlaysLocked(const DeviceRecord& record) {
  if (record.synthetic || record.keyboard || record.guest) return true;
  return (record.forced_user || record.ordinal < rex::input::kMaxGuestUsers) && !NotPlayingLocked(record);
}

// Who steers the open menu (SetMenuSteeredBy); guarded by g_mutex.
struct MenuSteering {
  uint32_t user = 0;
  DeviceId opener{};
  bool keyboard = false;
  // WatchMenu's.
  std::unordered_map<uint64_t, PadMoves> pads;  // its player's
  std::unordered_map<uint64_t, uint32_t> inputs;  // the others' DeviceRecord::inputs, the keyboard's while it plays on
  std::optional<Clock::time_point> others_used;   // when one of them did something last
  std::unordered_map<uint64_t, Clock::time_point> closing;  // since when somebody else's holds B
  std::optional<Clock::time_point> used, alone;  // the player did something last; the controller is gone since
  bool may_close = false;
};
constexpr auto kMenuLeft = std::chrono::seconds(5), kMenuIdle = std::chrono::seconds(10), kMenuHold = std::chrono::seconds(2),
               kMenuQuiet = std::chrono::seconds(30);
std::optional<MenuSteering> g_menu_steering;
std::vector<DeviceId> PadsOfUserLocked(uint32_t user);
std::vector<DeviceId> MenuPadsLocked(uint32_t user, DeviceId opener);

struct OpenEntry {
  uint16_t buttons = 0;
  bool hold = false;
  ButtonAction action = ButtonAction::kPortalMenu;
};

uint16_t ButtonBit(const std::string& name) {
  static const std::pair<const char*, uint16_t> kButtons[] = {
      {"guide", rex::input::X_INPUT_GAMEPAD_GUIDE},
      {"back", rex::input::X_INPUT_GAMEPAD_BACK},
      {"start", rex::input::X_INPUT_GAMEPAD_START},
      {"a", rex::input::X_INPUT_GAMEPAD_A},
      {"b", rex::input::X_INPUT_GAMEPAD_B},
      {"x", rex::input::X_INPUT_GAMEPAD_X},
      {"y", rex::input::X_INPUT_GAMEPAD_Y},
      {"lb", rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER},
      {"rb", rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER},
      {"ls", rex::input::X_INPUT_GAMEPAD_LEFT_THUMB},
      {"rs", rex::input::X_INPUT_GAMEPAD_RIGHT_THUMB},
      {"up", rex::input::X_INPUT_GAMEPAD_DPAD_UP},
      {"down", rex::input::X_INPUT_GAMEPAD_DPAD_DOWN},
      {"left", rex::input::X_INPUT_GAMEPAD_DPAD_LEFT},
      {"right", rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT},
  };
  for (const auto& [n, bit] : kButtons) {
    if (name == n) {
      return bit;
    }
  }
  return 0;
}

// The controller that pressed a button last (g_last_pad): only a new press counts, so two players holding buttons
// don't take turns at every poll (code review 2026-12-06: the automatic prompts flipped four times a second), and
// never the co-op guest's network pad (its real controller is unknown here). Called with g_mutex held.
void NoteLastPadLocked(uint64_t id, DeviceRecord& record, uint16_t buttons) {
  const uint16_t fresh = uint16_t(buttons & ~record.pad_seen);
  record.pad_seen = buttons;
  if (fresh && !record.keyboard && !record.guest) g_last_pad.store(id, std::memory_order_relaxed);
}

// Parses one *_buttons setting into `entries`. Unknown names are skipped with a warning.
void ParseEntries(const std::string& value, ButtonAction action, std::vector<OpenEntry>& entries) {
  std::stringstream list(value);
  std::string token;
  while (std::getline(list, token, ',')) {
    token.erase(std::remove(token.begin(), token.end(), ' '), token.end());
    std::transform(token.begin(), token.end(), token.begin(),
                   [](unsigned char c) { return char(std::tolower(c)); });
    if (token.empty()) {
      continue;
    }
    OpenEntry entry;
    entry.action = action;
    if (token.rfind("hold_", 0) == 0) {
      entry.hold = true;
      token = token.substr(5);
    }
    std::stringstream chord(token);
    std::string part;
    bool valid = true;
    while (std::getline(chord, part, '+')) {
      uint16_t bit = ButtonBit(part);
      valid = valid && bit != 0;
      entry.buttons |= bit;
    }
    if (valid && entry.buttons) {
      entries.push_back(entry);
    } else {
      REXLOG_WARN("Portal menu: ignoring unknown button entry '{}'", token);
    }
  }
}

// The game's own settings for the actions after the built-in ones (SetButtonEntries), and OpenEntries' cache. Its
// own mutex: OpenEntries runs with g_mutex held on the input threads and without it on the UI thread
// (IsActionChord); this one is taken last, never the other way round.
std::mutex g_entries_mutex;
std::array<std::function<std::string()>, kActionCount> g_entry_sources;

// Every button entry: portal_menu_open_buttons, portal_item_off_buttons, player_menu_buttons,
// settings_menu_buttons, portal_quick_swap_buttons, portal_swap_wheel_buttons, and the game's own (SetButtonEntries). Parsed
// again only when one of them changes, so the warnings come once per value.
std::vector<OpenEntry> OpenEntries() {
  const std::string open = REXCVAR_GET(portal_menu_open_buttons);
  const std::string item_off = REXCVAR_GET(portal_item_off_buttons);
  const std::string players = REXCVAR_GET(player_menu_buttons);
  const std::string settings = REXCVAR_GET(settings_menu_buttons);
  const std::string quick_swap = REXCVAR_GET(portal_quick_swap_buttons);
  const std::string wheel = REXCVAR_GET(portal_swap_wheel_buttons);
  const std::string beside = menu_input::BesideWheelButtons();
  std::lock_guard lock(g_entries_mutex);
  static std::optional<std::string> cached_value;
  static std::vector<OpenEntry> cached;
  std::array<std::string, kActionCount> own;
  std::string value = open + "|" + item_off + "|" + players + "|" + settings + "|" + quick_swap + "|" + wheel + "|" + beside;
  for (size_t a = kBuiltInActions; a < kActionCount; ++a) {
    if (g_entry_sources[a]) own[a] = g_entry_sources[a]();
    value += "|" + own[a];
  }
  if (value == cached_value) {
    return cached;
  }
  std::vector<OpenEntry> entries;
  ParseEntries(open, ButtonAction::kPortalMenu, entries);
  ParseEntries(item_off, ButtonAction::kItemOff, entries);
  ParseEntries(players, ButtonAction::kPlayerMenu, entries);
  ParseEntries(settings, ButtonAction::kSettingsMenu, entries);
  ParseEntries(quick_swap, ButtonAction::kQuickSwap, entries);
  ParseEntries(wheel, ButtonAction::kSwapWheel, entries);
  ParseEntries(beside, ButtonAction::kBesideWheel, entries);
  for (size_t a = kBuiltInActions; a < kActionCount; ++a) {
    ParseEntries(own[a], ButtonAction(a), entries);
  }
  cached_value = value;
  cached = entries;
  return entries;
}

bool AnyButtonDown(const X_INPUT_GAMEPAD& pad) {
  return uint16_t(pad.buttons) != 0 || pad.left_trigger > 30 || pad.right_trigger > 30;
}

// Buttons the game plays with (A, B, X, Y, the shoulders, the d-pad). They are never kept back,
// so they never lag: a chord with one of them (back+y) fires when its other buttons are already
// down, and the gameplay button is hidden from that moment.
constexpr uint16_t kGameplayButtons =
    rex::input::X_INPUT_GAMEPAD_A | rex::input::X_INPUT_GAMEPAD_B | rex::input::X_INPUT_GAMEPAD_X |
    rex::input::X_INPUT_GAMEPAD_Y | rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER |
    rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER | rex::input::X_INPUT_GAMEPAD_DPAD_UP |
    rex::input::X_INPUT_GAMEPAD_DPAD_DOWN | rex::input::X_INPUT_GAMEPAD_DPAD_LEFT |
    rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT;

// How long each button is kept from the game after it goes down, because it may be the start of
// an entry: a chord's buttons for portal_menu_chord_ms, a hold entry's for the hold time. That way
// pressing Back to open the menu doesn't also open the game's pause menu. Released sooner, the
// game gets a short tap instead; still down afterwards, it sees the button from then on. Zero for
// buttons that start no such entry and for gameplay buttons.
std::array<Clock::duration, 16> GuardTimes() {
  std::array<Clock::duration, 16> times{};
  for (const OpenEntry& entry : OpenEntries()) {
    const bool chord = (entry.buttons & (entry.buttons - 1)) != 0;
    if (!entry.hold && !chord) {
      continue;
    }
    const Clock::duration time = std::chrono::milliseconds(
        entry.hold ? REXCVAR_GET(portal_menu_hold_ms) : REXCVAR_GET(portal_menu_chord_ms));
    for (int bit = 0; bit < 16; ++bit) {
      if ((entry.buttons & (1u << bit)) && !(kGameplayButtons & (1u << bit))) {
        times[bit] = std::max(times[bit], time);
      }
    }
  }
  return times;
}

// The buttons the game gets to see, given the raw ones and the previous raw ones. Called with
// g_mutex held, after ObserveLocked.
uint16_t VisibleButtonsLocked(DeviceRecord& record, uint16_t buttons, uint16_t previous,
                              Clock::time_point now) {
  const auto guard = GuardTimes();
  record.swallowed &= buttons;
  for (int bit = 0; bit < 16; ++bit) {
    const uint16_t mask = uint16_t(1u << bit);
    const bool down = buttons & mask;
    if (record.swallowed & mask) {
      // Part of an entry that fired: hidden until released, and never kept back for a tap on release. A chord whose
      // buttons all went down in one poll (a script, or a quick press) fired in that poll, came in here as newly
      // pressed and was kept back again; let go within the guard time, Back came out as a tap and opened Spyro's
      // Adventure's stats screen (Core of Light #183's gather button, kit run 2026-12-06).
      record.withheld &= uint16_t(~mask);
    } else if (guard[bit] == Clock::duration::zero()) {
      record.withheld &= uint16_t(~mask);
    } else if (down && !(previous & mask)) {
      record.withheld |= mask;
      record.pressed_at[bit] = now;
    } else if (!down && (record.withheld & mask)) {
      record.withheld &= uint16_t(~mask);
      record.replay |= mask;
      record.replay_until = now + std::chrono::milliseconds(100);
    } else if (down && (record.withheld & mask) && now - record.pressed_at[bit] >= guard[bit]) {
      record.withheld &= uint16_t(~mask);
    }
  }
  if (now >= record.replay_until) {
    record.replay = 0;
  }
  return uint16_t((buttons & ~record.withheld & ~record.swallowed) | record.replay);
}

// Updates the button-entry state of one device from its latest raw state. Returns the action whose
// entry fired, with the entry's buttons in `fired_buttons`. Called with g_mutex held.
std::optional<ButtonAction> ObserveLocked(DeviceRecord& record, const X_INPUT_GAMEPAD& pad,
                                          uint16_t* fired_buttons) {
  const uint16_t buttons = pad.buttons;
  const auto now = Clock::now();
  std::optional<ButtonAction> fired;
  bool any_chord_down = false;
  for (const OpenEntry& entry : OpenEntries()) {
    // The co-op guest's pad opens nothing of the host's: not the settings menu (quit, restart, cheats, the host's
    // settings), not the player menu (who plays as player 1) and not item off (back+y: the portal overview, every
    // figure on the host's portal, which skips the guest's pad, so the guest could open it but not close it; code
    // review 2026-12-14). Its buttons go to the game as plain presses. The portal menu and quick swap stay: they are
    // his own Skylander's (co-op security review 2026-12-13).
    if (record.guest && (entry.action == ButtonAction::kSettingsMenu || entry.action == ButtonAction::kPlayerMenu ||
                         entry.action == ButtonAction::kItemOff || entry.action == ButtonAction::kCoopLobby ||
                         entry.action == ButtonAction::kPhotoMode ||  // it stops the game for everyone
                         entry.action == ButtonAction::kBesideWheel)) {  // the files on this PC are the host's
      continue;
    }
    // The swap wheel needs a stick the menu can read (ReadPad): on the keyboard the button stays the game's.
    if (record.keyboard && (entry.action == ButtonAction::kSwapWheel || entry.action == ButtonAction::kBesideWheel)) continue;
    const bool down = (buttons & entry.buttons) == entry.buttons;
    if (!down) {
      continue;
    }
    any_chord_down = true;
    if (record.chord_fired) {
      continue;
    }
    bool entry_fired = false;
    if (!entry.hold) {
      const bool was_down = (record.last_buttons & entry.buttons) == entry.buttons;
      entry_fired = !was_down;
    } else {
      if (record.hold_buttons != entry.buttons) {
        record.hold_buttons = entry.buttons;
        record.hold_since = now;
      } else if (now - record.hold_since >=
                 std::chrono::milliseconds(REXCVAR_GET(portal_menu_hold_ms))) {
        entry_fired = true;
      }
    }
    if (entry_fired && !fired) {
      fired = entry.action;
      *fired_buttons |= entry.buttons;
    }
  }
  if (!any_chord_down) {
    record.chord_fired = false;
    record.hold_buttons = 0;
  }
  if (fired) {
    record.chord_fired = true;
  }
  if (!NotPlayingLocked(record)) {
    g_new_presses.fetch_or(uint16_t(buttons & ~record.last_buttons), std::memory_order_relaxed);
    g_new_skip_presses.fetch_or(uint16_t(buttons & ~record.last_buttons), std::memory_order_relaxed);
  }
  record.last_buttons = buttons;
  return fired;
}

// The buttons pad_map_* can give another job, and what each one stands for.
struct PadSource {
  const char* name;
  uint16_t bit;  // 0 for a trigger
  int trigger;   // 1 left, 2 right
};
constexpr PadSource kPadSources[] = {
    {"a", rex::input::X_INPUT_GAMEPAD_A, 0},
    {"b", rex::input::X_INPUT_GAMEPAD_B, 0},
    {"x", rex::input::X_INPUT_GAMEPAD_X, 0},
    {"y", rex::input::X_INPUT_GAMEPAD_Y, 0},
    {"lb", rex::input::X_INPUT_GAMEPAD_LEFT_SHOULDER, 0},
    {"rb", rex::input::X_INPUT_GAMEPAD_RIGHT_SHOULDER, 0},
    {"lt", 0, 1},
    {"rt", 0, 2},
    {"ls", rex::input::X_INPUT_GAMEPAD_LEFT_THUMB, 0},
    {"rs", rex::input::X_INPUT_GAMEPAD_RIGHT_THUMB, 0},
};

const PadSource* FindPadSource(const std::string& name) {
  for (const PadSource& s : kPadSources) {
    if (name == s.name) return &s;
  }
  return nullptr;
}

// Gives the buttons the jobs pad_map_* says, in the state the game gets: each pressed button
// sends its mapped button instead of its own (so two can do one job, and "off" none). Untouched
// when nothing is mapped, so the triggers keep their exact values.
// pad_layout = nintendo: a Nintendo controller's buttons by their labels (Core of Light #95). They come by
// position (the bottom button is Xbox A, labelled B), so A/B and X/Y swap. Only for a device the name says is a
// Nintendo pad (input_pictures::PadKindOf), never the keyboard or scripted input.
void NintendoLayout(const DeviceRecord& record, X_INPUT_GAMEPAD& pad) {
  if (record.keyboard || record.synthetic || REXCVAR_GET(pad_layout) != "nintendo") return;
  if (input_pictures::PadKindOf(record.name) != input_pictures::PadKind::kNintendo) return;
  const uint16_t b = uint16_t(pad.buttons);
  constexpr uint16_t kA = rex::input::X_INPUT_GAMEPAD_A, kB = rex::input::X_INPUT_GAMEPAD_B;
  constexpr uint16_t kX = rex::input::X_INPUT_GAMEPAD_X, kY = rex::input::X_INPUT_GAMEPAD_Y;
  uint16_t out = uint16_t(b & ~(kA | kB | kX | kY));
  if (b & kA) out |= kB;
  if (b & kB) out |= kA;
  if (b & kX) out |= kY;
  if (b & kY) out |= kX;
  pad.buttons = out;
}

void RemapPad(X_INPUT_GAMEPAD& pad) {
  const PadSource* target[std::size(kPadSources)] = {};
  bool any = false;
  for (size_t i = 0; i < std::size(kPadSources); ++i) {
    std::string value = rex::cvar::GetFlagByName(std::string("pad_map_") + kPadSources[i].name);
    std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    target[i] = &kPadSources[i];
    if (value.empty() || value == kPadSources[i].name) continue;
    any = true;
    target[i] = value == "off" ? nullptr : FindPadSource(value);
  }
  if (!any) return;
  uint16_t buttons = uint16_t(pad.buttons);
  uint8_t left = 0, right = 0;
  for (const PadSource& s : kPadSources) buttons = uint16_t(buttons & ~s.bit);
  for (size_t i = 0; i < std::size(kPadSources); ++i) {
    const PadSource& s = kPadSources[i];
    const uint8_t analog = s.trigger == 1 ? pad.left_trigger : s.trigger == 2 ? pad.right_trigger : 0;
    const bool down = s.trigger ? analog > 30 : (uint16_t(pad.buttons) & s.bit) != 0;
    if (!down || !target[i]) continue;
    const uint8_t strength = s.trigger ? analog : 255;  // a button on a trigger pulls it fully
    if (target[i]->trigger == 1) left = std::max(left, strength);
    else if (target[i]->trigger == 2) right = std::max(right, strength);
    else buttons = uint16_t(buttons | target[i]->bit);
  }
  pad.buttons = buttons;
  pad.left_trigger = left;
  pad.right_trigger = right;
}

// The guest user of each connection slot (SetSlotUsers). Guarded by g_mutex.
std::array<uint32_t, rex::input::kMaxGuestUsers> g_slot_users{0, 1, 2, 3};

uint32_t UserOfLocked(const DeviceRecord& record) {
  if (record.forced_user) {
    return *record.forced_user;
  }
  // A co-op guest unmoved plays as its home player, as SetDevicePlayer's "back to its slot" puts it: the player
  // menu's natural_user (ConnectedDevices) must agree, or moving guest 2 to player 2 came out as "back to its slot"
  // and left it at player 3 (2026-12-14, more than one guest).
  if (record.guest) {
    return record.guest_home;
  }
  if (record.keyboard) {
    // The keyboard plays as player 1 or 2 (keyboard_player), also in a game with extra players.
    return uint32_t(std::clamp(REXCVAR_GET(keyboard_player), 1, 2) - 1);
  }
  if (record.synthetic) {
    return 0;
  }
  return record.ordinal < rex::input::kMaxGuestUsers ? g_slot_users[record.ordinal] : 0;
}

// The first real controller that presses anything plays as player 1 while player 1's controller hasn't
// pressed anything (Core of Light #110): the game signs in a profile for player 1 only, so a pad that
// another (virtual, second) controller pushed to player 2 got "not signed in, progress won't be saved".
// The two swap places; once player 1 has pressed something nothing moves (co-op as it is). Not for the
// keyboard or scripted input. Called with g_mutex held, on each poll that has buttons down.
void FirstPadIsPlayerOne(uint64_t id, DeviceRecord& record) {
  if (record.keyboard || record.synthetic) return;
  const bool first = !record.pressed;
  record.pressed = true;
  if (g_player_one_pressed) return;
  const uint32_t user = UserOfLocked(record);
  if (user == 0) {
    g_player_one_pressed = true;
    return;
  }
  if (!first) return;  // it pressed before without taking player 1: someone chose this order
  // Placed on purpose (the player menu, or the co-op guest's network pad as player 2): it stays there.
  if (record.forced_user || record.not_playing) return;
  for (auto& [other_id, other] : g_devices) {
    if (other_id == id || other.keyboard || other.synthetic || !other.driver) continue;
    if (UserOfLocked(other) == 0) {
      other.forced_user = user;
      other.by_hand = false;
      other.swapped_for = id;
    }
  }
  record.forced_user = 0;
  record.by_first_press = true;
  g_player_one_pressed = true;
  REXLOG_INFO("Input: {} pressed first while player 1's controller was idle: it plays as player 1 now", record.name);
}

// The game's own looks at the devices (InputSystem::RefreshDevices), counted, and when the last one was.
std::atomic<uint32_t> g_game_looks{0};
std::atomic<Clock::time_point> g_game_looked{Clock::time_point{}};
std::vector<MenuInputDriver*> g_drivers;  // guarded by g_mutex

// A real controller of this PC, one that can be there twice.
bool RealPadLocked(const DeviceRecord& record) {
  return !record.synthetic && !record.keyboard && !record.guest && !record.remapped_twin;
}

// The controllers for the log and a problem report's summary: name, USB id, how it is connected (never a serial number),
// and which are left out.
void LogControllersLocked() {
  std::string text;
  for (const DeviceInfo& info : g_devices_now) {
    const DeviceRecord& record = g_devices[uint64_t(info.id)];
    if (info.synthetic || record.keyboard || record.guest) continue;
    text += (text.empty() ? "" : "; ") + std::to_string(info.ordinal + 1) + ". " +
            (info.name.empty() ? "controller" : info.name) + " (" + portal::PadIdText(info.guid) + ")";
    if (record.remapped_twin) {
      text += ", left out: a remapper also shows it as a virtual controller";
    } else if (record.copy_of) {
      text += ", left out: the same controller as " + std::to_string(g_devices[record.copy_of].order + 1);
    }
  }
  REXLOG_INFO("Input: controllers: {}", text.empty() ? "none" : text);
}

// Settles which controllers are left out as a second entry of another, which slots the rest play from, and the list the
// menus see. The ones newly left out go to `left_out`: their motors have to be stopped, without g_mutex.
void PlaceDevicesLocked(std::vector<DeviceId>* left_out = nullptr) {
  std::vector<uint64_t> pads;
  for (const DeviceInfo& info : g_devices_now) {
    if (RealPadLocked(g_devices[uint64_t(info.id)])) pads.push_back(uint64_t(info.id));
  }
  // Kept: the one that was kept, plays, plays as the first player, came first. `pads` is in connection order.
  std::vector<uint64_t> ranked = pads;
  const auto rank = [](uint64_t id) {
    const DeviceRecord& record = g_devices[id];
    return std::tuple(record.copy_of != 0, record.not_playing, UserOfLocked(record));
  };
  std::stable_sort(ranked.begin(), ranked.end(), [&](uint64_t a, uint64_t b) { return rank(a) < rank(b); });
  g_twins.Settle(ranked);
  for (const uint64_t id : pads) {
    DeviceRecord& record = g_devices[id];
    const uint64_t copy_of = g_twins.CopyOf(id);
    if (copy_of && !record.copy_of) {
      record.in_play = false;
      if (left_out) left_out->push_back(DeviceId(id));
      REXLOG_INFO("Input: controllers {} and {} always press the same buttons at the same time: one controller that shows "
                  "up twice, the second one is left out",
                  g_devices[copy_of].order + 1, record.order + 1);
    } else if (!copy_of && record.copy_of) {
      REXLOG_INFO("Input: controller {} is no longer left out", record.order + 1);
    }
    record.copy_of = copy_of;
  }
  std::vector<portal::PadPlace> places;
  std::vector<DeviceRecord*> records;
  g_connected.clear();
  for (const DeviceInfo& info : g_devices_now) {
    DeviceRecord& record = g_devices[uint64_t(info.id)];
    const bool out = record.remapped_twin || record.copy_of;
    if (!out) g_connected.push_back(info.id);
    if (info.synthetic) {
      record.ordinal = info.ordinal;  // parked behind every slot
      continue;
    }
    places.push_back({record.order, record.ordinal, out, record.in_play});
    records.push_back(&record);
  }
  portal::PlacePads(places);
  for (size_t i = 0; i < places.size(); ++i) records[i]->ordinal = places[i].slot;
}

// The guest user of a controller's own slot.
uint32_t SlotUserOfLocked(const DeviceRecord& record) {
  DeviceRecord unmoved = record;
  unmoved.forced_user.reset();
  return UserOfLocked(unmoved);
}

int64_t NowMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch()).count();
}

// A controller that just connected: it gets back what was chosen for it, else its slot decides (portal/gone_pads.h).
void PlaceNewPadLocked(const DeviceInfo& info) {
  DeviceRecord& record = g_devices[uint64_t(info.id)];
  std::vector<uint32_t> taken;
  std::vector<portal::PlayingPad> others;
  std::optional<uint64_t> presser;
  for (const DeviceId id : g_connected) {
    const DeviceRecord& other = g_devices[uint64_t(id)];
    if (&other == &record || !RealPadLocked(other) || other.not_playing) continue;
    if (!other.forced_user && other.ordinal >= rex::input::kMaxGuestUsers) continue;  // a fifth one plays for nobody
    if (other.by_first_press) presser = uint64_t(id);
    const uint32_t user = UserOfLocked(other);
    taken.push_back(user);
    others.push_back({user, SlotUserOfLocked(other), other.by_first_press});
  }
  if (const auto choice = g_gone_pads.Back(info.guid, info.ordinal, NowMs(), taken)) {
    record.forced_user = choice->user;
    record.by_hand = choice->user.has_value();
    record.not_playing = choice->not_playing;
    REXLOG_INFO("Input: {} is back, {}", info.name,
                record.not_playing ? "still not playing"
                                   : "it plays as guest user " + std::to_string(UserOfLocked(record)) + " again");
  } else if (const auto user = portal::UserForNewPad(UserOfLocked(record), others)) {
    record.forced_user = user;
    if (*user == 0) {
      // The one that pressed first is back, or another in its place: whoever made room for it goes by this one now.
      record.by_first_press = true;
      for (const DeviceId id : g_connected) {
        DeviceRecord& other = g_devices[uint64_t(id)];
        if (other.swapped_for && std::none_of(g_connected.begin(), g_connected.end(), [&](DeviceId connected) {
              return uint64_t(connected) == *other.swapped_for;
            })) {
          other.swapped_for = uint64_t(info.id);
        }
      }
    } else {
      record.swapped_for = presser;
    }
    REXLOG_INFO("Input: {} plays as guest user {}, its slot's player has a controller", info.name, *user);
  }
}

class MenuInputDriver final : public InputDriver {
 public:
  // `keyboard`: the inner driver is the keyboard/mouse emulation, whose device plays as player 0.
  MenuInputDriver(std::unique_ptr<InputDriver> inner, bool pollable, bool keyboard = false)
      : InputDriver(nullptr, 0), inner_(std::move(inner)), pollable_(pollable), keyboard_(keyboard) {
    std::lock_guard lock(g_mutex);
    g_drivers.push_back(this);
  }
  ~MenuInputDriver() override {
    std::lock_guard lock(g_mutex);
    std::erase(g_drivers, this);
  }

  // The inner driver was set up by whoever created it.
  X_STATUS Setup() override { return X_STATUS_SUCCESS; }

  void OnWindowAvailable(rex::ui::Window* window) override { inner_->OnWindowAvailable(window); }

  void EnumerateDevices(std::vector<DeviceInfo>& out) override {
    g_game_looks.fetch_add(1);
    g_game_looked.store(Clock::now());
    List(out);
  }

  // The same for the menu while the game doesn't ask. The inner drivers lock themselves.
  void List(std::vector<DeviceInfo>& out) {
    const size_t first = out.size();
    inner_->EnumerateDevices(out);
    std::lock_guard lock(g_mutex);
    devices_.clear();
    for (size_t i = first; i < out.size(); ++i) {
      DeviceRecord& record = g_devices[uint64_t(out[i].id)];
      record.driver = this;
      record.synthetic = out[i].synthetic;
      record.keyboard = keyboard_;
      devices_.push_back(out[i].id);
      if (keyboard_) {
        g_keyboard = out[i].id;
      }
    }
  }

  X_RESULT GetDeviceState(DeviceId id, X_INPUT_STATE* out_state) override {
    X_INPUT_STATE state{};
    X_RESULT result = inner_->GetDeviceState(id, &state);
    if (result != X_ERROR_SUCCESS) {
      return result;
    }
    WatchTwins(id, state.gamepad);
    {
      std::unique_lock lock(g_mutex);
      DeviceRecord& record = g_devices[uint64_t(id)];
      if (record.copy_of) {
        // The second entry of a controller that shows up twice: connected, but untouched. The other one is read too, so a
        // press of its own brings it back.
        lock.unlock();
        WatchOtherDevices(id);
        std::memset(&state.gamepad, 0, sizeof(state.gamepad));
        if (out_state) *out_state = state;
        return result;
      }
      NintendoLayout(record, state.gamepad);
      // A co-op guest is mute for the game outside play (GuestMuted) and until its player may join.
      MuteGuestLocked(record, state.gamepad);
    }
    // --input_record: the raw state of a real pad, before the menu and the remapping see it (a replay
    // goes through both again).
    {
      bool synthetic;
      {
        std::lock_guard lock(g_mutex);
        synthetic = g_devices[uint64_t(id)].synthetic;
      }
      if (!synthetic) skylanders::dev::RecordPad(uint64_t(id), state.gamepad);
    }
    // A guest who is gone: what its pad presses (network_pad.cpp) is for the game alone. No menu opens by it, and the
    // host's button settings don't make another button of it (code review 2026-12-17).
    uint16_t leaving = 0;
    if (GuestPadGone(uint32_t(id))) {
      leaving = uint16_t(state.gamepad.buttons);
      state.gamepad.buttons = 0;
    }
    bool hide = !is_active();
    {
      std::lock_guard lock(g_mutex);
      hide = hide || MenuHidesLocked(g_devices[uint64_t(id)]);
    }
    if (!keyboard_) {
      std::lock_guard lock(g_mutex);
      DeviceRecord& record = g_devices[uint64_t(id)];
      if (!NotPlayingLocked(record)) NoteLastPadLocked(uint64_t(id), record, state.gamepad.buttons);
      if (state.gamepad.buttons) {
        FirstPadIsPlayerOne(uint64_t(id), record);
        if (!record.in_play && !record.not_playing && skylanders::dev::HasPlayer()) record.in_play = true;
      }
    }
    uint16_t visible = state.gamepad.buttons;
    if (Observe(id, state.gamepad, &hide, &visible)) {
      hide = true;
    }
    // The game only polls the players it knows about; a second player who hasn't joined yet
    // must still be able to open the menu (and join by placing a figure). So every game poll
    // also checks the open button on this driver's other controllers.
    WatchOtherDevices(id);
    state.gamepad.buttons =
        uint16_t(visible & uint16_t(~uint16_t(rex::input::X_INPUT_GAMEPAD_GUIDE)));
    // The jobs F4 > Controller gave the buttons; the keyboard has its own keys page.
    if (!keyboard_) RemapPad(state.gamepad);
    if (leaving) state.gamepad.buttons = leaving;
    if (hide) {
      std::memset(&state.gamepad, 0, sizeof(state.gamepad));
    }
    if (const uint32_t users = g_stick_users.load(std::memory_order_relaxed)) {
      std::lock_guard lock(g_mutex);
      const uint32_t user = UserOfLocked(g_devices[uint64_t(id)]);
      if (user < 32 && ((users >> user) & 1u)) state.gamepad.thumb_rx = state.gamepad.thumb_ry = int16_t(0);
    }
    {
      std::lock_guard lock(g_mutex);
      DeviceRecord& record = g_devices[uint64_t(id)];
      const auto now = Clock::now();
      if (!MenuHidesLocked(record)) {
        // A press of the player's own ends the repeated ones: they do something else by now.
        if (record.tap && state.gamepad.buttons) record.tap_again_until = {};
        if (record.tap && now >= record.tap_until) {
          if (now < record.tap_again_until) {
            record.tap_from = now + std::chrono::milliseconds(1350);
            record.tap_until = record.tap_from + std::chrono::milliseconds(150);
          } else {
            record.tap = 0;
          }
        } else if (record.tap && now >= record.tap_from) {
          state.gamepad.buttons = uint16_t(uint16_t(state.gamepad.buttons) | record.tap);
        }
      }
      if (record.menu_tap && now >= record.menu_tap_until) {
        record.menu_tap = 0;
      } else if (record.menu_tap && now >= record.menu_tap_from) {
        state.gamepad.buttons = uint16_t(uint16_t(state.gamepad.buttons) | record.menu_tap);
      }
      // After everything else, so nothing gets past it.
      if (NotPlayingLocked(record)) std::memset(&state.gamepad, 0, sizeof(state.gamepad));
    }
    if (out_state) {
      *out_state = state;
    }
    return result;
  }

  X_RESULT GetDeviceCapabilities(DeviceId id, uint32_t flags,
                                 rex::input::X_INPUT_CAPABILITIES* out_caps) override {
    return inner_->GetDeviceCapabilities(id, flags, out_caps);
  }

  // The game's vibration, at the strength the player chose (pad_rumble_p*).
  X_RESULT SetDeviceVibration(DeviceId id, rex::input::X_INPUT_VIBRATION* vibration) override {
    if (!vibration) return inner_->SetDeviceVibration(id, vibration);
    uint32_t user = 0;
    bool silent = false, shaking = false;
    {
      std::lock_guard lock(g_mutex);
      DeviceRecord& record = g_devices[uint64_t(id)];
      silent = record.copy_of || NotPlayingLocked(record);
      shaking = std::exchange(record.motors_on,
                              !silent && (uint16_t(vibration->left_motor_speed) || uint16_t(vibration->right_motor_speed)));
      user = UserOfLocked(record);
    }
    if (silent) {
      // It plays for nobody. It may have become silent mid-rumble (another pad was plugged in): off then, but only then,
      // because it can be a second entry of the pad that plays, with the same motors.
      rex::input::X_INPUT_VIBRATION off{};
      return shaking ? inner_->SetDeviceVibration(id, &off) : X_RESULT(X_ERROR_SUCCESS);
    }
    const int percent = std::clamp(user == 0 ? REXCVAR_GET(pad_rumble_p1) : REXCVAR_GET(pad_rumble_p2), 0, 100);
    rex::input::X_INPUT_VIBRATION scaled = *vibration;
    if (g_game_stopped.load()) {
      scaled.left_motor_speed = scaled.right_motor_speed = uint16_t(0);
      return inner_->SetDeviceVibration(id, &scaled);
    }
    scaled.left_motor_speed = uint16_t(uint32_t(vibration->left_motor_speed) * uint32_t(percent) / 100);
    scaled.right_motor_speed = uint16_t(uint32_t(vibration->right_motor_speed) * uint32_t(percent) / 100);
    return inner_->SetDeviceVibration(id, &scaled);
  }

  // A vibration as given, without the player's strength (RumbleTest).
  X_RESULT SetVibrationAsIs(DeviceId id, rex::input::X_INPUT_VIBRATION* vibration) {
    return inner_->SetDeviceVibration(id, vibration);
  }

  bool keyboard() const { return keyboard_; }

  X_RESULT GetDeviceKeystroke(DeviceId id, uint32_t flags,
                              rex::input::X_INPUT_KEYSTROKE* out_keystroke) override {
    if (!is_active()) {
      return X_ERROR_EMPTY;
    }
    bool muted = false, silent = false, until_release = false;
    {
      std::lock_guard lock(g_mutex);
      const DeviceRecord& record = g_devices[uint64_t(id)];
      if (MenuHidesLocked(record)) return X_ERROR_EMPTY;
      muted = GuestMutedLocked(record) || UserHiddenLocked(record);  // see GuestMuted, SetGuestHomesLive
      silent = record.copy_of || NotPlayingLocked(record);
      until_release = record.hidden_until_release;
    }
    if (until_release && !silent && !muted) {
      // The press that closed a menu isn't the game's (as in Observe): it came out as a key here.
      X_INPUT_STATE state{};
      until_release = inner_->GetDeviceState(id, &state) == X_ERROR_SUCCESS && AnyButtonDown(state.gamepad);
      if (!until_release) {
        std::lock_guard lock(g_mutex);
        g_devices[uint64_t(id)].hidden_until_release = false;
      }
    }
    if (muted) {
      // Read and thrown away, so the pad's own key state follows the buttons: a button held while muted would
      // otherwise come out as a fresh press once the guest is live (review 2026-11-29).
      inner_->GetDeviceKeystroke(id, flags, out_keystroke);
      return X_ERROR_EMPTY;
    }
    const X_RESULT result = inner_->GetDeviceKeystroke(id, flags, out_keystroke);
    if (result == X_ERROR_SUCCESS &&
        !portal::KeystrokeReachesGame(
            silent, until_release,
            (uint16_t(out_keystroke->flags) & rex::input::X_INPUT_KEYSTROKE_KEYUP) != 0)) {
      *out_keystroke = {};
      return X_ERROR_EMPTY;
    }
    return result;
  }

 private:
  // Every read of a real controller, as it came: is it the second entry of another one (portal/twin_pads.h)?
  void WatchTwins(DeviceId id, const X_INPUT_GAMEPAD& pad) {
    if (keyboard_) return;
    std::vector<DeviceId> left_out;
    {
      std::lock_guard lock(g_mutex);
      if (!RealPadLocked(g_devices[uint64_t(id)])) return;
      if (!REXCVAR_GET(controller_hide_remapped)) {
        const bool any = g_twins.AnyLeftOut();
        g_twins.Clear();
        if (!any) return;
        PlaceDevicesLocked();
        LogControllersLocked();
        return;
      }
      const portal::TwinPads::State state{uint16_t(pad.buttons),  int16_t(pad.thumb_lx), int16_t(pad.thumb_ly),
                                          int16_t(pad.thumb_rx),  int16_t(pad.thumb_ry), uint8_t(pad.left_trigger),
                                          uint8_t(pad.right_trigger)};
      if (!g_twins.Read(uint64_t(id), state, NowMs())) return;
      PlaceDevicesLocked(&left_out);
      LogControllersLocked();
    }
    for (const DeviceId pad_out : left_out) {
      rex::input::X_INPUT_VIBRATION off{};
      inner_->SetDeviceVibration(pad_out, &off);
    }
  }

  // Updates the button-entry state of a device; calls the action's handler and returns true when
  // an entry fired. `hide` is set while the device must stay hidden after the menu closed,
  // `visible` to the buttons the game may see.
  bool Observe(DeviceId id, const X_INPUT_GAMEPAD& pad, bool* hide, uint16_t* visible) {
    bool fire = false;
    uint32_t user = 0;
    std::function<void(DeviceId, uint32_t)> handler;
    {
      std::lock_guard lock(g_mutex);
      DeviceRecord& record = g_devices[uint64_t(id)];
      record.driver = this;
      if (record.remapped_twin || record.copy_of) {
        return false;
      }
      NoteInputLocked(record, pad);
      const uint16_t previous = record.last_buttons;
      uint16_t fired_buttons = 0;
      const std::optional<ButtonAction> action = ObserveLocked(record, pad, &fired_buttons);
      // With a menu open only the settings menu's entry fires, and only over a menu that can
      // make way for it (SetMenuCloser).
      fire = action && (!g_menu_open.load() ||
                        (*action == ButtonAction::kSettingsMenu && g_menu_closable.load()));
      if (fire && g_menu_open.load() && g_menu_steering) {
        const auto pads = MenuPadsLocked(g_menu_steering->user, g_menu_steering->opener);
        fire = std::find(pads.begin(), pads.end(), id) != pads.end();
      }
      // One that plays for nobody opens and swaps nothing for a player who has a controller.
      if (fire && !PlaysLocked(record) && !PadsOfUserLocked(UserOfLocked(record)).empty()) {
        fire = *action != ButtonAction::kPortalMenu && *action != ButtonAction::kItemOff &&
               *action != ButtonAction::kQuickSwap && *action != ButtonAction::kSwapWheel &&
               *action != ButtonAction::kBesideWheel;
      }
      record.swallowed |= fired_buttons;
      if (const uint32_t pages = g_page_users.load(std::memory_order_relaxed); pages && !record.keyboard) {
        const uint32_t player = UserOfLocked(record);
        if (player < 32 && ((pages >> player) & 1u)) {
          record.swallowed |= uint16_t(uint16_t(pad.buttons) & ~previous &
                                       (rex::input::X_INPUT_GAMEPAD_DPAD_LEFT | rex::input::X_INPUT_GAMEPAD_DPAD_RIGHT));
        }
      }
      record.withheld &= uint16_t(~fired_buttons);
      uint16_t shown = VisibleButtonsLocked(record, pad.buttons, previous, Clock::now());
      // A press made in a menu stays there. A short Enter that picks a figure is also the
      // keyboard's Start; kept back as a possible chord, it came back as a tap on release, just
      // after the menu closed, and opened the game's pause menu.
      const bool user_hidden = UserHiddenLocked(record);
      if (user_hidden && hide) *hide = true;
      const bool menu_hides =
          MenuHidesLocked(record) || user_hidden || record.hidden_until_release || NotPlayingLocked(record);
      if (menu_hides) {
        record.withheld = 0;
        record.replay = 0;
        shown = 0;
      }
      if (visible) *visible = shown;
      {
        const uint32_t player = UserOfLocked(record);
        const uint16_t pressed = uint16_t(shown & ~record.last_shown);
        if (pressed && player < g_user_presses.size()) {
          g_user_presses[player].fetch_or(pressed, std::memory_order_relaxed);
        }
        // While hidden, what is held counts as seen: a button held through the menu isn't a new press once it closes
        // (code review 2026-12-08).
        record.last_shown = menu_hides ? uint16_t(pad.buttons) : shown;  // pad.buttons is big-endian storage
      }
      if (record.hidden_until_release && hide && !user_hidden) {
        if (AnyButtonDown(pad)) {
          *hide = true;
        } else {
          record.hidden_until_release = false;
        }
      }
      user = UserOfLocked(record);
      if (fire) handler = g_handlers[size_t(*action)];
    }
    if (fire && handler) {
      handler(id, user);
    }
    return fire;
  }

  void WatchOtherDevices(DeviceId polled) {
    if (!pollable_) {
      return;
    }
    const auto now = Clock::now();
    std::vector<DeviceId> others;
    {
      std::lock_guard lock(g_mutex);
      if (now - last_watch_ < std::chrono::milliseconds(15)) {
        return;
      }
      last_watch_ = now;
      for (DeviceId other : devices_) {
        if (other != polled) others.push_back(other);
      }
    }
    for (DeviceId other : others) {
      X_INPUT_STATE state{};
      if (inner_->GetDeviceState(other, &state) == X_ERROR_SUCCESS) {
        WatchTwins(other, state.gamepad);
        // As Poll and GetDeviceState see it: else a Nintendo pad's record gets the label-wise and the
        // position-wise buttons in turn, and a held button makes new presses (code review 2026-11-18).
        {
          std::lock_guard lock(g_mutex);
          DeviceRecord& record = g_devices[uint64_t(other)];
          NintendoLayout(record, state.gamepad);
          // Several guests' pads share one driver, so one's read gets here for the others: a mute one's buttons
          // skipped the host's movie or opened a menu (code review 2026-12-17).
          MuteGuestLocked(record, state.gamepad);
        }
        Observe(other, state.gamepad, nullptr, nullptr);
      }
    }
  }

 public:
  bool pollable() const { return pollable_; }

  // `look`: only what is down now, for WatchMenu: no button entry fires and no button picture follows it.
  std::optional<X_INPUT_GAMEPAD> Poll(DeviceId id, bool look = false) {
    if (!pollable_) {
      return std::nullopt;
    }
    X_INPUT_STATE state{};
    if (inner_->GetDeviceState(id, &state) != X_ERROR_SUCCESS) {
      return std::nullopt;
    }
    WatchTwins(id, state.gamepad);
    // The menus don't read the ones left out: read along with the one they are a copy of, so one that does something of
    // its own comes back while the game stands still too.
    std::vector<DeviceId> copies;
    {
      std::lock_guard lock(g_mutex);
      for (const DeviceId other : devices_) {
        if (g_devices[uint64_t(other)].copy_of == uint64_t(id)) copies.push_back(other);
      }
    }
    for (const DeviceId other : copies) {
      X_INPUT_STATE copy{};
      if (inner_->GetDeviceState(other, &copy) == X_ERROR_SUCCESS) WatchTwins(other, copy.gamepad);
    }
    {
      std::lock_guard lock(g_mutex);
      DeviceRecord& record = g_devices[uint64_t(id)];
      NintendoLayout(record, state.gamepad);
      NoteInputLocked(record, state.gamepad);
      if (look) return state.gamepad;
      if (!keyboard_) NoteLastPadLocked(uint64_t(id), record, state.gamepad.buttons);
    }
    // The device's record keeps what was pressed, so a press seen here and by a game that asks all the same fires once.
    if (g_game_stopped.load()) Observe(id, state.gamepad, nullptr, nullptr);
    return state.gamepad;
  }

 private:
  std::unique_ptr<InputDriver> inner_;
  bool pollable_;
  bool keyboard_;
  std::vector<DeviceId> devices_;  // guarded by g_mutex
  Clock::time_point last_watch_{};  // guarded by g_mutex
};

bool NameHas(const std::string& name, const char* part) {
  return name.find(part) != std::string::npos;
}

// SDL's guid text has the USB vendor id at characters 8-11, low byte first.
bool GuidVendorIs(const std::string& guid, const char* vendor) {
  return guid.size() >= 12 && guid.compare(8, 4, vendor) == 0;
}

bool IsPlayStationPad(const DeviceInfo& info) {
  return !info.synthetic &&
         (GuidVendorIs(info.guid, "4c05") || NameHas(info.name, "DualSense") ||
          NameHas(info.name, "DualShock") || NameHas(info.name, "PS4 ") ||
          NameHas(info.name, "PS5 "));
}

// A virtual pad looks like a real Xbox 360 one; "xinput" as text starts the guid of SDL's XInput
// devices.
bool IsXboxPad(const DeviceInfo& info) {
  return !info.synthetic &&
         (GuidVendorIs(info.guid, "5e04") || info.guid.rfind("78696e707574", 0) == 0 ||
          NameHas(info.name, "Xbox") || NameHas(info.name, "XInput"));
}

// Like the SDK's SlotAssignment (a controller in connection slot N plays as player N, synthetic
// devices as player 1), except that the keyboard plays as keyboard_player. Keeps each device's
// slot for the menu.
class TrackingAssignment;
TrackingAssignment* g_assignment = nullptr;  // the input system's; guarded by g_mutex

class TrackingAssignment final : public rex::input::DeviceAssignment {
 public:
  ~TrackingAssignment() override {
    std::lock_guard lock(g_mutex);
    if (g_assignment == this) g_assignment = nullptr;
  }

  void OnDevicesChanged(const std::vector<DeviceInfo>& devices) override {
    const bool leave_out = LeavesOutPlayStation(devices);
    std::lock_guard lock(g_mutex);
    g_assignment = this;
    from_game_ = devices;
    from_game_leave_out_ = leave_out;
    own_look_ = false;
    TakeLocked(devices, leave_out);
  }

  // Which controllers are there while the game stands still behind a menu: it doesn't ask then, so one that was pulled out
  // stayed in the list and the same one plugged in again never came into it. As InputSystem::RefreshDevices gives out the
  // numbers, so the game comes to the same list when it goes on. Not from there: it is the game's threads', without a lock.
  void Look() {
    const uint32_t looks = g_game_looks.load();
    if (Clock::now() - g_game_looked.load() < std::chrono::milliseconds(300)) return;
    std::vector<MenuInputDriver*> drivers;
    std::vector<DeviceInfo> known;
    {
      std::lock_guard lock(g_mutex);
      if (Clock::now() - looked_ < std::chrono::milliseconds(200)) return;
      looked_ = Clock::now();
      drivers = g_drivers;
      known = g_devices_now;
    }
    std::vector<DeviceInfo> seen;
    for (MenuInputDriver* driver : drivers) {
      if (driver->pollable()) driver->List(seen);
    }
    {
      // The keyboard and what isn't wrapped can't come or go.
      std::lock_guard lock(g_mutex);
      for (const DeviceInfo& info : known) {
        const MenuInputDriver* const driver = g_devices[uint64_t(info.id)].driver;
        if (!driver || !driver->pollable()) seen.push_back(info);
      }
    }
    const auto find = [](const std::vector<DeviceInfo>& list, DeviceId id) {
      return std::find_if(list.begin(), list.end(), [id](const DeviceInfo& info) { return info.id == id; });
    };
    std::vector<DeviceInfo> fresh;
    std::vector<uint32_t> taken;
    for (DeviceInfo& info : seen) {
      if (const auto old = find(known, info.id); old != known.end()) {
        info.ordinal = old->ordinal;
        if (!info.synthetic) taken.push_back(info.ordinal);
      } else if (!info.synthetic) {
        fresh.push_back(info);
      } else {
        info.ordinal = UINT32_MAX;
      }
    }
    const bool gone = std::any_of(known.begin(), known.end(), [&](const DeviceInfo& old) { return find(seen, old.id) == seen.end(); });
    if (!gone && seen.size() == known.size()) return;
    for (const DeviceInfo& one : fresh) {
      uint32_t free = 0;
      while (std::find(taken.begin(), taken.end(), free) != taken.end()) ++free;
      taken.push_back(free);
      for (DeviceInfo& info : seen) {
        if (info.id == one.id) info.ordinal = free;
      }
    }
    std::stable_sort(seen.begin(), seen.end(), [](const DeviceInfo& a, const DeviceInfo& b) { return a.ordinal < b.ordinal; });
    const bool leave_out = LeavesOutPlayStation(seen);
    {
      // Under one lock: the game's thread, which looks again when the game goes on, comes in between otherwise.
      std::lock_guard lock(g_mutex);
      if (g_game_looks.load() != looks) return;  // the game asks again: its list counts
      own_look_ = true;
      TakeLocked(seen, leave_out);
    }
    REXLOG_INFO("Input: the controllers changed while the game stands still, {} device(s) now", seen.size());
  }

 private:
  // DS4Windows and the like show a PlayStation controller twice: the real one and a virtual Xbox
  // one, so every press would count for two players (SkylandersCoreOfLight #54). The program is
  // only looked for when both kinds of controller are there. Not under g_mutex: that takes a moment.
  static bool LeavesOutPlayStation(const std::vector<DeviceInfo>& devices) {
    return REXCVAR_GET(controller_hide_remapped) &&
           std::any_of(devices.begin(), devices.end(), IsPlayStationPad) &&
           std::any_of(devices.begin(), devices.end(), IsXboxPad) && skylanders::ControllerRemapperRunning();
  }

  // The list from here on, the game's or Look's: a second entry of the same controller and one that comes back are
  // settled for both. Called with g_mutex held.
  void TakeLocked(const std::vector<DeviceInfo>& devices, bool leave_out_playstation) {
    const std::vector<DeviceInfo> before = std::exchange(g_devices_now, devices);
    const auto has = [](const std::vector<DeviceInfo>& list, uint64_t id) {
      return std::any_of(list.begin(), list.end(), [id](const DeviceInfo& info) { return uint64_t(info.id) == id; });
    };
    devices_.clear();
    std::vector<uint64_t> ids;
    for (const DeviceInfo& info : devices) {
      ids.push_back(uint64_t(info.id));
      DeviceRecord& record = g_devices[uint64_t(info.id)];
      const bool twin = leave_out_playstation && IsPlayStationPad(info);
      if (twin && !record.remapped_twin) {
        REXLOG_INFO("Input: {} left out, a remapper also shows it as a virtual controller", info.name);
      }
      record.remapped_twin = twin;
      record.synthetic = info.synthetic;
      record.name = info.name;
      record.guid = info.guid;
      record.order = info.ordinal;
      if (!twin) devices_.push_back(info.id);
    }
    // A controller that went away: a second entry of it takes its place, with what the player chose for it (the cable
    // pulled out, Bluetooth goes on). Else its choice waits for it to come back.
    std::vector<uint64_t> heirs;
    for (const DeviceInfo& info : before) {
      const uint64_t id = uint64_t(info.id);
      if (has(devices, id)) continue;
      const DeviceRecord& gone = g_devices[id];
      if (!RealPadLocked(gone) || gone.copy_of) continue;
      const auto heir = std::find_if(ids.begin(), ids.end(), [id](uint64_t other) { return g_devices[other].copy_of == id; });
      if (heir != ids.end()) {
        DeviceRecord& record = g_devices[*heir];
        record.forced_user = UserOfLocked(gone);
        record.by_hand = gone.by_hand;
        record.by_first_press = gone.by_first_press;
        record.swapped_for = gone.swapped_for;
        record.not_playing = gone.not_playing;
        record.in_play = gone.in_play;
        record.pressed = gone.pressed;
        record.in_hand = gone.in_hand;
        for (auto& [other_id, other] : g_devices) {
          if (other.swapped_for == id) other.swapped_for = *heir;
        }
        heirs.push_back(*heir);
      } else {
        g_gone_pads.Gone(info.guid, info.ordinal, {gone.by_hand ? gone.forced_user : std::nullopt, gone.not_playing}, NowMs());
      }
    }
    g_twins.Connected(ids);
    PlaceDevicesLocked();
    for (const uint64_t id : heirs) {
      // Its own slot's user anyway: nothing to force.
      if (g_devices[id].forced_user == SlotUserOfLocked(g_devices[id])) g_devices[id].forced_user.reset();
    }
    for (const DeviceInfo& info : devices) {
      const DeviceRecord& record = g_devices[uint64_t(info.id)];
      if (!has(before, uint64_t(info.id)) && RealPadLocked(record) && !record.forced_user) PlaceNewPadLocked(info);
    }
    LogControllersLocked();
  }

 public:
  void DevicesForUser(uint32_t user_index, std::vector<DeviceId>& out) const override {
    out.clear();
    std::lock_guard lock(g_mutex);
    // The game has just looked itself and found its own list unchanged (else OnDevicesChanged): one that was gone only
    // while it stood still.
    if (own_look_) {
      own_look_ = false;
      const_cast<TrackingAssignment*>(this)->TakeLocked(from_game_, from_game_leave_out_);
    }
    for (DeviceId id : devices_) {
      auto it = g_devices.find(uint64_t(id));
      if (it == g_devices.end()) {
        continue;
      }
      const DeviceRecord& record = it->second;
      const bool in_slot = record.synthetic || record.forced_user ||
                           record.ordinal < rex::input::kMaxGuestUsers;
      if (in_slot && UserOfLocked(record) == user_index) {
        out.push_back(id);
      }
    }
  }

 private:
  std::vector<DeviceId> devices_;  // guarded by g_mutex, as all here
  std::vector<DeviceInfo> from_game_;  // the game's last list; the one in use is g_devices_now
  bool from_game_leave_out_ = false;   // LeavesOutPlayStation of the game's last one
  mutable bool own_look_ = false;  // the one in use is Look's
  Clock::time_point looked_{};
};

void AddWrappedDriver(rex::input::InputSystem& input, std::unique_ptr<InputDriver> driver, bool pollable,
                      bool keyboard = false) {
  if (!driver || driver->Setup() != X_STATUS_SUCCESS) {
    return;
  }
  input.AddDriver(std::make_unique<MenuInputDriver>(std::move(driver), pollable, keyboard));
}

template <typename Driver>
void AddWrapped(rex::input::InputSystem& input, bool pollable, bool keyboard = false) {
  AddWrappedDriver(input, std::make_unique<Driver>(nullptr, 0), pollable, keyboard);
}

std::vector<DeviceId> PadsOfUserLocked(uint32_t user) {
  std::vector<DeviceId> pads;
  for (DeviceId id : g_connected) {
    const auto it = g_devices.find(uint64_t(id));
    if (it != g_devices.end() && it->second.driver && !it->second.keyboard && it->second.driver->pollable() &&
        UserOfLocked(it->second) == user && PlaysLocked(it->second)) {
      pads.push_back(id);
    }
  }
  return pads;
}

std::vector<DeviceId> MenuPadsLocked(uint32_t user, DeviceId opener) {
  std::vector<DeviceId> pads = PadsOfUserLocked(user);
  const auto it = g_devices.find(uint64_t(opener));
  if (pads.empty() && opener != g_keyboard && it != g_devices.end() && UserOfLocked(it->second) == user &&
      std::find(g_connected.begin(), g_connected.end(), opener) != g_connected.end()) {
    pads.push_back(opener);
  }
  return pads;
}

}  // namespace

std::unique_ptr<rex::system::IInputSystem> CreatePortalMenuInputSystem(bool tool_mode) {
  auto input = std::make_unique<rex::input::InputSystem>(nullptr);
  menu_input::ApplyControllerBackground();
  if (!tool_mode) {
#if REX_PLATFORM_WIN32
    if (REXCVAR_GET(input_backend) == "xinput") {
      AddWrapped<rex::input::xinput::XinputInputDriver>(*input, true);
    }
#endif
    if (REXCVAR_GET(input_backend) == "sdl") {
      AddWrapped<rex::input::sdl::SDLInputDriver>(*input, true);
    }
    // Keyboard/mouse emulation: not pollable from the UI thread (it consumes mouse deltas); the
    // menu reads the keyboard through ImGui instead.
    AddWrapped<rex::input::mnk::MnkInputDriver>(*input, false, true);
    // A co-op guest's controller from the co-op add-on (network_pad.h), wrapped like the others so
    // the guest can open the portal menu as player 2 once the game is in play (GuestMuted). Nothing
    // shows without the add-on.
    AddWrappedDriver(*input, CreateNetworkPadDriver(), true);
    // The launcher's button for the co-op lobby: kept from the game while there is an add-on, else Back would come
    // out as a tap (VisibleButtonsLocked) and open the game's pause menu behind the lobby.
    menu_input::SetButtonEntries(menu_input::ButtonAction::kCoopLobby,
                                 [] { return std::string(NetworkPadAddonSeen() ? "back+lb" : ""); });
  }
  uint8_t nop_index = tool_mode ? 0 : 1;
  input->AddDriver(std::make_unique<rex::input::nop::NopInputDriver>(nullptr, nop_index));
  input->SetDeviceAssignment(std::make_unique<TrackingAssignment>());
  return input;
}

std::unique_ptr<InputDriver> WrapForPortalMenu(std::unique_ptr<InputDriver> driver,
                                               bool pollable, bool keyboard) {
  return std::make_unique<MenuInputDriver>(std::move(driver), pollable, keyboard);
}

namespace menu_input {

void SetButtonHandler(ButtonAction action, std::function<void(DeviceId, uint32_t)> handler) {
  std::lock_guard lock(g_mutex);
  g_handlers[size_t(action)] = std::move(handler);
}

void SetButtonEntries(ButtonAction action, std::function<std::string()> value) {
  if (size_t(action) < kBuiltInActions) return;  // those have their settings here
  std::lock_guard lock(g_entries_mutex);
  g_entry_sources[size_t(action)] = std::move(value);
}

void SetOpenHandler(std::function<void(DeviceId, uint32_t)> handler) {
  SetButtonHandler(ButtonAction::kPortalMenu, std::move(handler));
}

void SetMenuOpen(bool open) {
  if (!open) {
    std::lock_guard lock(g_mutex);
    for (auto& [id, record] : g_devices) {
      if (g_menu_open.load() && !MenuHidesLocked(record)) continue;  // another player's, in the middle of the game
      record.hidden_until_release = true;
      // The closing press must not count as a new open press.
      record.chord_fired = true;
    }
    g_menu_closer = nullptr;
    g_menu_closable.store(false);
  }
  // Closed first: a poll in between would find the others' controllers hidden for a moment.
  if (!open) g_menu_open.store(false);
  g_menu_users.store(~0u);
  {
    std::lock_guard lock(g_mutex);
    g_menu_steering.reset();
  }
  if (open) g_menu_open.store(true);
}

void SetMenuOwner(uint32_t user) {
  if (user < 32) g_menu_users.store(1u << user, std::memory_order_relaxed);
}

void SetMenuSteeredBy(uint32_t user, DeviceId opener, bool keyboard) {
  std::lock_guard lock(g_mutex);
  g_menu_steering = MenuSteering{user, opener, keyboard};
}

std::vector<DeviceId> MenuPads(uint32_t user, DeviceId opener) {
  std::lock_guard lock(g_mutex);
  return MenuPadsLocked(user, opener);
}

bool MenuLeftAlone(uint32_t user, DeviceId opener) {
  std::lock_guard lock(g_mutex);
  if (!MenuPadsLocked(user, opener).empty()) return false;
  bool others = false;
  for (const DeviceId id : g_connected) {
    const auto it = g_devices.find(uint64_t(id));
    if (it == g_devices.end() || !it->second.driver || it->second.guest) continue;
    if (!it->second.keyboard && !it->second.driver->pollable()) continue;
    if (it->second.keyboard && UserOfLocked(it->second) == user) return false;
    // The keyboard only while it plays on behind a menu that is this player's alone (SetMenuOwner).
    others = others || (it->second.keyboard ? g_menu_open.load() && !MenuHidesLocked(it->second) : PlaysLocked(it->second));
  }
  return others;
}

MenuWatch WatchMenu(bool used, Clock::time_point now) {
  TrackingAssignment* assignment = nullptr;
  MenuSteering menu;
  {
    std::lock_guard lock(g_mutex);
    if (!g_menu_steering) return {};
    assignment = g_assignment;
    menu = *g_menu_steering;
  }
  ReadPad(menu.opener);  // also with nobody else to read: the controllers' events have to come in
  if (assignment) assignment->Look();
  const bool keys = used && KeyboardSteersMenu();
  const bool alone = MenuLeftAlone(menu.user, menu.opener);
  std::vector<std::pair<MenuInputDriver*, DeviceId>> own, others;
  bool all_stand = true, in_hand = false;
  {
    std::lock_guard lock(g_mutex);
    const auto note = [&](DeviceId id, const DeviceRecord& record) {
      const auto [it, first] = menu.inputs.try_emplace(uint64_t(id), record.inputs);
      if (!first && std::exchange(it->second, record.inputs) != record.inputs) menu.others_used = now;
    };
    const auto pads = MenuPadsLocked(menu.user, menu.opener);
    for (const DeviceId id : pads) own.emplace_back(g_devices[uint64_t(id)].driver, id);
    for (const DeviceId id : g_connected) {
      const DeviceRecord& record = g_devices[uint64_t(id)];
      if (record.keyboard && !MenuHidesLocked(record)) note(id, record);
      if (!record.driver || record.keyboard || !record.driver->pollable() || GuestMutedLocked(record)) continue;
      if (std::find(pads.begin(), pads.end(), id) != pads.end() || GuestPadGone(uint32_t(id))) continue;
      note(id, record);
      others.emplace_back(record.driver, id);
    }
    // The others play on behind a menu that is only this player's (SetMenuOwner), so B is a move of theirs there.
    all_stand = g_menu_users.load(std::memory_order_relaxed) == ~0u;
  }
  bool moved = keys || !menu.used;
  for (const auto& [driver, id] : own) {
    const auto pad = driver->Poll(id, true);
    if (pad && menu.pads[uint64_t(id)].Moved(*pad, true)) moved = true;
  }
  if (moved) {
    menu.used = now;
    menu.closing.clear();
  }
  if (!alone) {
    menu.alone.reset();
  } else if (!menu.alone || keys) {
    menu.alone = now;  // somebody goes on with the keyboard or the mouse: not under their hands
  }
  MenuWatch watch;
  watch.left = menu.alone && now - *menu.alone >= kMenuLeft;
  watch.may_close = now - *menu.used >= kMenuIdle;
  // Only for somebody who really plays: one person who reads for a while keeps it, also with a second controller there.
  watch.quiet = !all_stand && now - *menu.used >= kMenuQuiet && menu.others_used && now - *menu.others_used < kMenuQuiet;
  for (const auto& [driver, id] : others) {
    const auto pad = watch.may_close && all_stand ? driver->Poll(id, true) : std::nullopt;
    if (!pad || !(uint16_t(pad->buttons) & rex::input::X_INPUT_GAMEPAD_B)) {
      menu.closing.erase(uint64_t(id));
      continue;
    }
    const auto since = menu.closing.try_emplace(uint64_t(id), now).first->second;
    watch.pad_closes = watch.pad_closes || now - since >= kMenuHold;
  }
  menu.may_close = watch.may_close;
  std::lock_guard lock(g_mutex);
  for (const auto& [driver, id] : others) in_hand = in_hand || g_devices[uint64_t(id)].in_hand;
  watch.pad_may = watch.may_close && all_stand && in_hand;
  if (g_menu_steering) *g_menu_steering = std::move(menu);
  return watch;
}

bool KeyboardMayCloseMenu() {
  std::lock_guard lock(g_mutex);
  return g_menu_open.load() && g_menu_steering && g_menu_steering->may_close;
}

bool KeyboardSteersMenu() {
  std::lock_guard lock(g_mutex);
  if (!g_menu_open.load() || !g_menu_steering || g_menu_steering->keyboard) return true;
  if (!PadsOfUserLocked(g_menu_steering->user).empty()) return false;
  const auto it = g_keyboard ? g_devices.find(uint64_t(*g_keyboard)) : g_devices.end();
  return it == g_devices.end() || MenuHidesLocked(it->second);
}

uint32_t KeyboardUser() {
  std::lock_guard lock(g_mutex);
  const auto it = g_keyboard ? g_devices.find(uint64_t(*g_keyboard)) : g_devices.end();
  return it != g_devices.end() ? UserOfLocked(it->second) : uint32_t(std::clamp(REXCVAR_GET(keyboard_player), 1, 2) - 1);
}

bool MenuOpen() { return g_menu_open.load(); }

void SetRightStickHidden(uint32_t user, bool hidden) {
  if (user >= 32) return;
  if (hidden) {
    g_stick_users.fetch_or(1u << user, std::memory_order_relaxed);
  } else {
    g_stick_users.fetch_and(~(1u << user), std::memory_order_relaxed);
  }
}

void SetPageButtonsHidden(uint32_t user, bool hidden) {
  if (user >= 32) return;
  if (hidden) {
    g_page_users.fetch_or(1u << user, std::memory_order_relaxed);
  } else {
    g_page_users.fetch_and(~(1u << user), std::memory_order_relaxed);
  }
}

void SetUserHidden(uint32_t user, bool hidden) {
  if (user >= 32) return;
  std::lock_guard lock(g_mutex);
  if (hidden) {
    g_hidden_users.fetch_or(1u << user, std::memory_order_relaxed);
    return;
  }
  if (!((g_hidden_users.fetch_and(~(1u << user), std::memory_order_relaxed) >> user) & 1u)) return;
  for (auto& [id, record] : g_devices) {
    // What is still held stays hidden until let go, as after a menu.
    if (UserOfLocked(record) == user) record.hidden_until_release = true;
  }
}

void SetMenuCloser(std::function<void()> closer) {
  g_menu_closer = std::move(closer);
  g_menu_closable.store(bool(g_menu_closer));
}

bool CloseOpenMenu() {
  if (!g_menu_open.load() || !g_menu_closer) return false;
  const std::function<void()> closer = g_menu_closer;
  closer();
  return true;
}

std::optional<X_INPUT_GAMEPAD> ReadPad(DeviceId device) {
  MenuInputDriver* driver = nullptr;
  {
    std::lock_guard lock(g_mutex);
    auto it = g_devices.find(uint64_t(device));
    if (it == g_devices.end()) {
      return std::nullopt;
    }
    driver = it->second.driver;
  }
  return driver ? driver->Poll(device) : std::nullopt;
}

uint32_t UserOf(DeviceId device) {
  std::lock_guard lock(g_mutex);
  auto it = g_devices.find(uint64_t(device));
  return it == g_devices.end() ? 0 : UserOfLocked(it->second);
}

std::optional<DeviceId> KeyboardDevice() {
  std::lock_guard lock(g_mutex);
  return g_keyboard;
}

std::optional<PlayerDevice> DeviceForUser(uint32_t user) {
  std::lock_guard lock(g_mutex);
  std::optional<PlayerDevice> keyboard;
  if (const auto pads = PadsOfUserLocked(user); !pads.empty()) return PlayerDevice{pads.front(), false};
  for (DeviceId id : g_connected) {
    auto it = g_devices.find(uint64_t(id));
    if (it == g_devices.end() || !it->second.driver || UserOfLocked(it->second) != user) {
      continue;
    }
    if (it->second.keyboard) {
      keyboard = PlayerDevice{id, true};
    } else if (it->second.driver->pollable()) {
      return PlayerDevice{id, false};
    }
  }
  return keyboard;
}

void SetGameStopped(bool stopped) {
  if (g_game_stopped.exchange(stopped) == stopped || !stopped) return;
  std::vector<std::pair<MenuInputDriver*, DeviceId>> targets;
  {
    std::lock_guard lock(g_mutex);
    for (auto& [key, record] : g_devices) {
      if (record.driver && !record.driver->keyboard()) targets.emplace_back(record.driver, DeviceId(key));
    }
  }
  for (auto& [driver, id] : targets) {
    rex::input::X_INPUT_VIBRATION off{};
    driver->SetVibrationAsIs(id, &off);
  }
}

void RumbleTest(uint32_t user, int percent) {
  // A short buzz at the strength just chosen, on that player's controllers.
  std::vector<std::pair<MenuInputDriver*, DeviceId>> targets;
  {
    std::lock_guard lock(g_mutex);
    for (auto& [key, record] : g_devices) {
      if (!record.driver || record.driver->keyboard() || record.copy_of || UserOfLocked(record) != user) continue;
      targets.emplace_back(record.driver, DeviceId(key));
    }
  }
  if (targets.empty()) return;
  const uint16_t speed = uint16_t(65535u * uint32_t(std::clamp(percent, 0, 100)) / 100u);
  for (auto& [driver, id] : targets) {
    rex::input::X_INPUT_VIBRATION v{};
    v.left_motor_speed = speed;
    v.right_motor_speed = speed;
    driver->SetVibrationAsIs(id, &v);
  }
  std::thread([targets] {
    std::this_thread::sleep_for(std::chrono::milliseconds(250));
    for (auto& [driver, id] : targets) {
      rex::input::X_INPUT_VIBRATION off{};
      driver->SetVibrationAsIs(id, &off);
    }
  }).detach();
}

std::vector<DeviceId> PadsOfUser(uint32_t user) {
  std::lock_guard lock(g_mutex);
  return PadsOfUserLocked(user);
}

bool LocalDeviceOfUser(uint32_t user) {
  std::lock_guard lock(g_mutex);
  return std::any_of(g_connected.begin(), g_connected.end(), [user](DeviceId id) {
    const auto it = g_devices.find(uint64_t(id));
    return it != g_devices.end() && it->second.driver && !it->second.guest &&
           (it->second.keyboard || it->second.driver->pollable()) && UserOfLocked(it->second) == user;
  });
}

bool LocalDevicePlaysAs(uint32_t user) {
  std::lock_guard lock(g_mutex);
  return std::any_of(g_connected.begin(), g_connected.end(), [user](DeviceId id) {
    const auto it = g_devices.find(uint64_t(id));
    return it != g_devices.end() && it->second.driver && !it->second.guest && !it->second.copy_of &&
           (it->second.keyboard || it->second.driver->pollable()) && UserOfLocked(it->second) == user &&
           !NotPlayingLocked(it->second);
  });
}

void SetDeviceGuest(DeviceId device, uint32_t home_user) {
  std::lock_guard lock(g_mutex);
  DeviceRecord& record = g_devices[uint64_t(device)];
  record.guest = true;
  record.guest_home = home_user < rex::input::kMaxGuestUsers ? home_user : 1;
  // Counted as muted until its first read: the game may not read it while it is mute (only the users it knows), so a
  // button held then would come out as a fresh press on its first live read (code review 2026-12-14).
  record.was_muted = true;
}

void SetGuestHomesLive(uint32_t users) {
  const uint32_t before = g_guest_homes_live.exchange(users, std::memory_order_relaxed);
  if (before != users) {
    REXLOG_INFO("Input: co-op guests the game sees, by home user: {:04b} (user 3..0)", users & 0xFu);
  }
}

bool IsDeviceGuest(DeviceId device) {
  std::lock_guard lock(g_mutex);
  auto it = g_devices.find(uint64_t(device));
  return it != g_devices.end() && it->second.guest;
}

void SetSlotUsers(const std::array<uint32_t, rex::input::kMaxGuestUsers>& users) {
  uint32_t seen = 0;
  for (uint32_t user : users) seen |= user < rex::input::kMaxGuestUsers ? 1u << user : 0u;
  if (seen != (1u << rex::input::kMaxGuestUsers) - 1) {
    REXLOG_WARN("Input: controller order {} {} {} {} is not the four players once each; left as it was", users[0],
                users[1], users[2], users[3]);
    return;
  }
  std::lock_guard lock(g_mutex);
  if (g_slot_users == users) return;
  g_slot_users = users;
  REXLOG_INFO("Input: controllers in connection order play as guest users {} {} {} {}", users[0], users[1], users[2],
              users[3]);
  // A pad the first press moved off player 1 took the presser's player of the old order; it takes the one of the new
  // order, or two pads played one player (code review 2026-12-14).
  for (auto& [id, record] : g_devices) {
    if (!record.swapped_for || !record.forced_user) continue;
    const auto presser = g_devices.find(*record.swapped_for);
    if (presser == g_devices.end() || presser->second.forced_user != 0u) continue;
    const uint32_t ordinal = presser->second.ordinal;
    const uint32_t user = ordinal < rex::input::kMaxGuestUsers ? g_slot_users[ordinal] : 0;
    if (user == 0) {
      record.forced_user.reset();  // the presser is player 1 by the order now: back to its own
      record.swapped_for.reset();
    } else {
      record.forced_user = user;
    }
    REXLOG_INFO("Input: {} plays as guest user {} after the order change", record.name, UserOfLocked(record));
  }
}

uint32_t GuestHomeUser(DeviceId device) {
  std::lock_guard lock(g_mutex);
  auto it = g_devices.find(uint64_t(device));
  return it != g_devices.end() && it->second.guest ? it->second.guest_home : 0;
}

void SetDevicePlayer(DeviceId device, std::optional<uint32_t> user, bool not_playing) {
  std::unique_lock lock(g_mutex);
  if (user && *user >= rex::input::kMaxGuestUsers) {
    return;
  }
  DeviceRecord& record = g_devices[uint64_t(device)];
  // A co-op guest's "back to its slot" is its home player (player 2 for the first guest), not the slot of its order
  // (with the host on keyboard only it would be player 1; lib review 2026-11-29).
  if (!user && record.guest) user = record.guest_home;
  record.forced_user = user;
  record.by_hand = user.has_value();
  record.by_first_press = false;
  record.swapped_for.reset();  // placed by hand now
  record.not_playing = not_playing && !record.guest;  // a guest there is mute already (GuestMutedLocked)
  MenuInputDriver* const driver = record.not_playing && record.motors_on ? record.driver : nullptr;
  if (driver) record.motors_on = false;
  lock.unlock();
  if (driver) {  // the game's "stop" may never come: its motors off now
    rex::input::X_INPUT_VIBRATION off{};
    driver->SetVibrationAsIs(device, &off);
  }
}

void TapButton(uint32_t user, uint16_t button) {
  std::lock_guard lock(g_mutex);
  const auto now = Clock::now();
  for (DeviceId id : g_connected) {
    auto it = g_devices.find(uint64_t(id));
    if (it == g_devices.end() || UserOfLocked(it->second) != user) {
      continue;
    }
    it->second.tap = button;
    it->second.tap_from = now + std::chrono::milliseconds(100);
    it->second.tap_until = now + std::chrono::milliseconds(260);
    it->second.tap_again_until = {};
  }
}

void TapButtonUntilEnd(uint32_t user, uint16_t button) {
  TapButton(user, button);
  std::lock_guard lock(g_mutex);
  for (auto& [id, record] : g_devices) {
    if (record.tap && UserOfLocked(record) == user) record.tap_again_until = Clock::now() + std::chrono::seconds(12);
  }
}

void EndTaps() {
  std::lock_guard lock(g_mutex);
  for (auto& [id, record] : g_devices) {
    if (record.tap_again_until == Clock::time_point{}) continue;
    record.tap = 0;
    record.tap_again_until = {};
  }
}

void TapButtonThroughMenu(uint32_t user, uint16_t button) {
  std::lock_guard lock(g_mutex);
  const auto now = Clock::now();
  for (DeviceId id : g_connected) {
    auto it = g_devices.find(uint64_t(id));
    if (it == g_devices.end() || UserOfLocked(it->second) != user) {
      continue;
    }
    it->second.menu_tap = button;
    it->second.menu_tap_from = now + std::chrono::milliseconds(100);
    it->second.menu_tap_until = now + std::chrono::milliseconds(260);
  }
}

uint16_t ButtonByName(const std::string& name) { return ButtonBit(name); }

void ApplyControllerBackground() {
  SDL_SetHint(SDL_HINT_JOYSTICK_ALLOW_BACKGROUND_EVENTS, REXCVAR_GET(controller_in_background) ? "1" : "0");
}

uint16_t TakeNewPresses() { return g_new_presses.exchange(0, std::memory_order_relaxed); }

void HideUntilReleased(uint16_t buttons) {
  std::lock_guard lock(g_mutex);
  for (auto& [id, record] : g_devices) {
    record.swallowed |= uint16_t(buttons & record.last_buttons);
    record.withheld &= uint16_t(~buttons);
    record.replay &= uint16_t(~buttons);  // kept back for a chord and let go already: no tap afterwards either
  }
}

uint16_t TakeUserPresses(uint32_t user) {
  return user < g_user_presses.size() ? g_user_presses[user].exchange(0, std::memory_order_relaxed) : 0;
}
void NoteUserLeaves(uint32_t user) {
  if (user < g_user_leaves.size()) g_user_leaves[user].store(true, std::memory_order_relaxed);
}
bool TakeUserLeaves(uint32_t user) {
  return user < g_user_leaves.size() && g_user_leaves[user].exchange(false, std::memory_order_relaxed);
}
uint16_t TakeNewSkipPresses() { return g_new_skip_presses.exchange(0, std::memory_order_relaxed); }

bool IsActionChord(ButtonAction action, uint16_t buttons) {
  for (const OpenEntry& entry : OpenEntries()) {
    if (entry.action == action && (buttons & entry.buttons) == entry.buttons) {
      return true;
    }
  }
  return false;
}

bool IsOpenChord(uint16_t buttons) { return IsActionChord(ButtonAction::kPortalMenu, buttons); }

std::string BesideWheelButtons() {
  std::string buttons = REXCVAR_GET(portal_swap_wheel_beside_buttons);
  if (buttons == REXCVAR_GET(portal_swap_wheel_buttons)) buttons.clear();
  return buttons;
}

std::string LastPadName() {
  const uint64_t id = g_last_pad.load();
  if (!id) return {};
  std::lock_guard lock(g_mutex);
  auto it = g_devices.find(id);
  return it == g_devices.end() ? std::string() : it->second.name;
}

std::vector<ConnectedDevice> ConnectedDevices() {
  std::lock_guard lock(g_mutex);
  std::vector<ConnectedDevice> devices;
  for (DeviceId id : g_connected) {
    auto it = g_devices.find(uint64_t(id));
    if (it == g_devices.end() || !it->second.driver) {
      continue;
    }
    const DeviceRecord& record = it->second;
    DeviceRecord unmoved = record;
    unmoved.forced_user.reset();
    ConnectedDevice device;
    device.id = id;
    device.name = record.name;
    device.slot = record.ordinal;
    device.user = UserOfLocked(record);
    device.natural_user = UserOfLocked(unmoved);
    device.keyboard = record.keyboard;
    device.pollable = !record.keyboard && record.driver->pollable();
    device.reassigned = record.forced_user.has_value() || record.not_playing;
    device.guest = record.guest;
    devices.push_back(std::move(device));
  }
  return devices;
}

}  // namespace menu_input
}  // namespace skylanders
