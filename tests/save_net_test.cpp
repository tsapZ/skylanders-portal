// save_net: when the player hears that nothing is being saved (Core of Light #262), and above all when not.
#include <initializer_list>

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
  uint32_t kept = 0, failed = 0, incomplete = 0;
  int said = 0;
  Say what = Say::kNothing;

  void Run(double seconds, bool walks = true) {
    for (int i = 0; i < int(seconds * 50); ++i) {
      now += 0.02;
      if (walks) x += 0.05f;
      const Say say = net.Play(now, x, 1, 2, kept, failed, incomplete);
      if (say == Say::kNothing) continue;
      ++said;
      what = say;
    }
  }
};

}  // namespace

int main() {
  {  // #262: played on, no save at all. Once, after two and a half minutes, and never again.
    Session s;
    s.Run(2 * 60 + 25);
    CHECK(s.said == 0);
    s.Run(20);
    CHECK(s.said == 1 && s.what == Say::kNoSave);
    s.Run(3 * 60 * 60);
    CHECK(s.said == 1);
  }
  {  // The same, but the game tries and it doesn't work: known after half a minute.
    Session s;
    s.failed = 1;
    s.Run(29);
    CHECK(s.said == 0);
    s.Run(2);
    CHECK(s.said == 1 && s.what == Say::kSavesFailed);
    s.Run(3 * 60 * 60);  // no new one: nothing new to say
    CHECK(s.said == 1);
  }
  {  // The disk is full: the first save with a part missing is told at once, also when another slot worked in the same moment.
    Session s;
    s.kept = 4;
    s.Run(60);
    s.kept = 6;
    s.incomplete = 1;
    s.Run(0.1);
    CHECK(s.said == 1 && s.what == Say::kSavesFailed);
    s.incomplete = 2;
    s.failed = 1;
    s.Run(14 * 60);
    CHECK(s.said == 1);
    s.failed = 2;
    s.incomplete = 3;
    s.Run(2 * 60);  // still so a quarter of an hour later: once more
    CHECK(s.said == 2 && s.what == Say::kSavesFailed);
    s.failed = 0;  // room made, saved
    s.kept = 7;
    s.Run(60 * 60);
    CHECK(s.said == 2);
  }
  for (const bool counted : {false, true}) {  // A full disk and a save every minute: made, then not filled. Each one put the message off.
    Session s;
    for (int i = 0; i < 3; ++i) {
      ++s.kept;
      ++s.failed;
      if (counted) ++s.incomplete;
      s.Run(60);
    }
    CHECK(s.said == 1 && s.what == Say::kSavesFailed);
    CHECK(s.net.played() > 170);
  }
  {  // One of them before the first level.
    Session s;
    s.incomplete = 1;
    s.failed = 1;
    s.Run(0.1);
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
  {  // One that couldn't be made, tried again and kept within half a minute: fine, however often.
    Session s;
    s.kept = 5;
    for (int i = 0; i < 20; ++i) {
      s.failed = 2;
      s.Run(20);
      ++s.kept;
      s.failed = 0;
      s.Run(60);
    }
    CHECK(s.said == 0);
    s.failed = 1;  // and one that wasn't
    s.Run(31);
    CHECK(s.said == 1 && s.what == Say::kSavesFailed);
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
