// The clock of the games' own portal driver, all six games.
//
// The driver sends one command at a time and waits about 0.3 s for the answer; after three commands in a row without one it
// starts the portal over, and every toy counts as taken off (Core of Light #316: a Skylander that keeps jumping off at 8 FPS).
// In Giants and Trap Team the waiting time is counted with the time of a frame, but an answer is only looked at between two
// frames: when a frame takes longer than the wait, each command has timed out before its answer was read. The other four run
// the driver on a thread of its own, where only a stall is that long. So one step of this clock is 50 ms at most; a wait then
// always spans several steps. From 20 FPS on nothing changes.
//
// The emulated portal counts the steps here too: a toy that takes another one's place is reported only after the game has
// seen the place empty (SoftwarePortal::NoteGameLooked).
//
// The name is that of the [[midasm_hook]] in each game's config/default.toml.

#include <rex/logging.h>
#include <rex/ppc/context.h>

#include <atomic>

#include "portal/software/software_portal.h"
#include "portal_rex/portal_rex.h"

void PortalDriverClockHook(PPCRegister& f1) {
  if (skylanders::portal::SoftwarePortal* software = skylanders::GetSoftwarePortal()) software->NoteGameLooked();
  constexpr double kLongestStep = 0.05;  // seconds
  if (!(f1.f64 > kLongestStep)) return;
  static std::atomic<bool> logged{false};
  if (!logged.exchange(true)) {
    REXLOG_INFO("Portal: a frame of {:.2f} s, the game's portal clock goes {:.2f} s at most per frame", f1.f64, kLongestStep);
  }
  f1.f64 = kLongestStep;
}
