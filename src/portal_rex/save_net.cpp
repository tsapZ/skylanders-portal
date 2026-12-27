#include "portal_rex/save_net.h"

#include <atomic>
#include <chrono>

#include <rex/logging.h>
#if __has_include(<rex/system/xam/save_counts.h>)  // an SDK from before it: no net
#include <rex/system/xam/save_counts.h>
#define SKYLANDERS_SAVE_COUNTS 1
#endif

#include "dev/where.h"
#include "portal/save_net.h"
#include "portal_rex/portal_menu.h"

namespace skylanders {
namespace {

std::atomic<bool> g_off{false};

#ifdef SKYLANDERS_SAVE_COUNTS
// The saves closed with a part missing; an SDK from before that count (0): then only the row of failed ones.
uint32_t Incomplete(const auto& saves) {
  if constexpr (requires { saves.incomplete; }) {
    return saves.incomplete;
  } else {
    return 0;
  }
}

// On the game's thread, once a frame with a player in a level (dev::ReportPlace).
void OnPlay(float x, float y, float z) {
  using Say = portal::SaveNet::Say;
  static portal::SaveNet net;
  if (g_off.load(std::memory_order_relaxed)) return;
  const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
  const auto saves = rex::system::xam::save_counts();
  const Say say = net.Play(now, x, y, z, saves.kept, saves.failed_in_row, Incomplete(saves));
  if (say == Say::kNothing) return;
  REXLOG_WARN("Save check: {} s of play without a save; since the start {} made or opened, the last {} tries failed ({:08X}), {} not "
              "written completely. The player is told now. At {}",
              int(net.played()), saves.kept, saves.failed_in_row, saves.last_error, Incomplete(saves), dev::PlaceText());
  if (say == Say::kNoSave) {
    PostPortalToast(
        "The game hasn't saved anything since you started it.\n"
        "Close it and start it again before you play on, or this progress may be lost.\n"
        "Still the same? F4, Game, Report a problem.",
        "Das Spiel hat seit dem Start noch nichts gespeichert.\n"
        "Beende es und starte es neu, bevor du weiterspielst, sonst geht dieser Fortschritt vielleicht verloren.\n"
        "Immer noch so? F4, Spiel, Problem melden.",
        15.0f, true);
  } else {
    PostPortalToast(
        "The game can't save right now.\n"
        "Is the drive full, or does an antivirus block the folder with your saves?\n"
        "Still the same after a restart? F4, Game, Report a problem.",
        "Das Spiel kann gerade nicht speichern.\n"
        "Ist das Laufwerk voll, oder sperrt ein Virenschutz den Ordner mit deinen Spielst\xC3\xA4nden?\n"
        "Nach einem Neustart immer noch so? F4, Spiel, Problem melden.",
        15.0f, true);
  }
}
#endif

}  // namespace

void RegisterSaveNet() {
#ifdef SKYLANDERS_SAVE_COUNTS
  dev::SetPlayWatcher(&OnPlay);
#endif
}

void SaveNetOff(const char* why) {
  if (!g_off.exchange(true)) REXLOG_INFO("Save check: off, {}", why);
}

}  // namespace skylanders
