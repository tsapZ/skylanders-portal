// save_net: when the player hears that nothing is being saved (Core of Light #262), and above all when not.
#include "portal/save_net.h"
#include "test_util.h"

using skylanders::portal::SaveNet;
using Say = SaveNet::Say;

namespace {

// A session at 50 reports a second, the player walking or standing.
struct Session {
  SaveNet net;
  double now = 1000;
  float x = 0;
  uint32_t kept = 0, failed = 0;
  int said = 0;
  Say what = Say::kNothing;

  void Run(double seconds, bool walks = true) {
    for (int i = 0; i < int(seconds * 50); ++i) {
      now += 0.02;
      if (walks) x += 0.05f;
      const Say say = net.Play(now, x, 1, 2, kept, failed);
      if (say == Say::kNothing) continue;
      ++said;
      what = say;
    }
  }
};

}  // namespace

int main() {
  {  // #262: played on, no save at all. Once, after five minutes, and never again.
    Session s;
    s.Run(4 * 60 + 50);
    CHECK(s.said == 0);
    s.Run(20);
    CHECK(s.said == 1 && s.what == Say::kNoSave);
    s.Run(3 * 60 * 60);
    CHECK(s.said == 1);
  }
  {  // The same, but the game tries and it doesn't work.
    Session s;
    s.failed = 1;
    s.Run(6 * 60);
    CHECK(s.said == 1 && s.what == Say::kSavesFailed);
  }
  {  // A save opened before the first level and none for hours: nothing to save.
    Session s;
    s.kept = 1;
    s.Run(2 * 60 * 60);
    CHECK(s.said == 0);
  }
  {  // Giants' new game: the first save a minute and a half into the first level.
    Session s;
    s.Run(97);
    s.kept = 3;
    s.Run(60 * 60);
    CHECK(s.said == 0);
  }
  {  // One failed save, tried again and kept: fine. Two in a row: not yet a row.
    Session s;
    s.kept = 5;
    s.failed = 1;
    s.Run(6 * 60);
    s.kept = 6;
    s.failed = 0;
    s.Run(6 * 60);
    s.failed = 2;
    s.Run(60 * 60);
    CHECK(s.said == 0);
    s.failed = 3;
    s.Run(1);
    CHECK(s.said == 1 && s.what == Say::kSavesFailed);
  }
  {  // Failed ones right after a good one wait their five minutes too.
    Session s;
    s.Run(4 * 60);
    s.kept = 1;
    s.Run(1);
    s.failed = 4;
    s.Run(4 * 60);
    CHECK(s.said == 0);
    s.Run(2 * 60);
    CHECK(s.said == 1);
  }
  {  // Away from the controller for an hour: only the first seconds count.
    Session s;
    s.Run(60);
    s.Run(60 * 60, false);
    CHECK(s.said == 0);
    CHECK(s.net.played() < 75);
  }
  {  // Loads and menus, where no player is reported, are no play.
    Session s;
    for (int i = 0; i < 100; ++i) {
      s.Run(1);
      s.now += 60;
    }
    CHECK(s.said == 0);
    CHECK(s.net.played() < 101);
  }
  return Finish("save_net");
}
