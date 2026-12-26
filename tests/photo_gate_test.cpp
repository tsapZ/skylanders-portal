// photo_gate: when the photo mode's controls start to work, and when the game has stopped drawing.

#include "portal/photo_gate.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  // The press that opened it.
  PhotoRelease release;
  CHECK(release.Waits(true, 0.0f));
  CHECK(release.Waits(true, 0.5f));
  CHECK(!release.Waits(false, 0.6f));
  CHECK(!release.Waits(true, 0.7f));  // the next press counts
  // Opened with F1, nothing held.
  PhotoRelease key;
  CHECK(!key.Waits(false, 0.0f));
  // A button that is stuck.
  PhotoRelease stuck;
  CHECK(stuck.Waits(true, 0.99f));
  CHECK(!stuck.Waits(true, 1.0f));

  // Frames come: never.
  PhotoStall runs;
  for (int k = 0; k < 1000; ++k) CHECK(!runs.Stopped(k, 0.016f));
  // They stop: after three seconds.
  bool stopped = false;
  for (int k = 0; k < 150; ++k) stopped = runs.Stopped(999, 0.0166f);
  CHECK(!stopped);
  for (int k = 0; k < 60; ++k) stopped = runs.Stopped(999, 0.0166f);
  CHECK(stopped);
  // Not one since it opened is the same.
  PhotoStall none;
  for (int k = 0; k < 250; ++k) stopped = none.Stopped(0, 0.0166f);
  CHECK(stopped);
  // The display itself stood still for ten seconds.
  PhotoStall slow;
  CHECK(!slow.Stopped(5, 0.016f));
  CHECK(!slow.Stopped(5, 10.0f));
  CHECK(!slow.Stopped(6, 0.016f));
  return Finish("photo_gate");
}
