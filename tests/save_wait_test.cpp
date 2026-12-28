// save_wait: a figure's progress is written before our own hand takes it off the portal.

#include <vector>

#include "portal/save_wait.h"
#include "test_util.h"

using namespace skylanders::portal;
using namespace std::chrono_literals;
using Figure = SaveWait::Figure;
using End = SaveWait::End;
using Ms = std::chrono::milliseconds;

namespace {
const SaveWait::Time kStart = SaveWait::Time{} + 100h;

End Once(SaveWait& wait, Figure figure, Ms at) { return wait.Step(std::vector<Figure>{figure}, kStart + at); }
}  // namespace

int main() {
  // Whether any figure still has something: the bridge keeps a real toy back then.
  {
    FigureSaves saves;
    CHECK(!saves.AnyUnsaved());
    saves.Report(7, false);
    CHECK(!saves.AnyUnsaved());
    saves.Report(8, true);
    CHECK(saves.AnyUnsaved());
    saves.Report(8, false);
    CHECK(!saves.AnyUnsaved());
  }
  // Nothing waits and no block came just now: at once, at the first look.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {}, 0ms) == End::kNothing);
    SaveWait written_before(kStart);
    CHECK(Once(written_before, {false, false, kStart - 700ms}, 0ms) == End::kNothing);
    SaveWait empty(kStart);
    CHECK(empty.Step({}, kStart) == End::kNothing);
  }
  // Something waits; the game has nothing left before its first block, and writes two.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {true, false, {}}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, {}}, 30ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, {}}, 60ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 100ms}, 110ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 300ms}, 310ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 300ms}, 990ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 300ms}, 1000ms) == End::kSaved);
    CHECK(wait.Waited(kStart + 1000ms) == 1000ms);
  }
  // Blocks come in at the pick, nothing else waits: until they have stopped.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {false, false, kStart - 100ms}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart - 100ms}, 590ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart - 100ms}, 600ms) == End::kSaved);
  }
  // Half a second between two blocks (Swap Force) doesn't end it, and a long save may go past the limit.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {true, false, {}}, 0ms) == End::kNotYet);
    for (int at = 100; at < 6000; at += 100) CHECK(Once(wait, {true, true, kStart + Ms(at / 550 * 550)}, Ms(at)) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 6000ms}, 6010ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 6000ms}, 6700ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 6000ms}, 6710ms) == End::kSaved);
  }
  // But not for ever.
  {
    SaveWait wait(kStart);
    End end = End::kNotYet;
    int at = 0;
    while (at < 20000 && (end = Once(wait, {true, true, kStart + Ms(at)}, Ms(at))) == End::kNotYet) at += 50;
    CHECK(end == End::kLongest && at == 10000);
  }
  // The game doesn't write (a scene keeps it from it): the limit.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {true, false, {}}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, {}}, 1990ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, {}}, 2000ms) == End::kLimit);
  }
  // It had something for a figure it no longer looks at (a level loads).
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {true, false, {}}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, false, {}}, 490ms) == End::kNotYet);
    CHECK(Once(wait, {true, false, {}}, 500ms) == End::kNoAnswer);
  }
  // What the player hears about: only a wait that gave up.
  CHECK(MayHaveLost(End::kLimit) && MayHaveLost(End::kLongest) && MayHaveLost(End::kNoAnswer));
  CHECK(!MayHaveLost(End::kSaved) && !MayHaveLost(End::kNothing) && !MayHaveLost(End::kNoBlock) && !MayHaveLost(End::kGone));
  // It has nothing left, without a block.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {true, false, {}}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, {}}, 100ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, {}}, 800ms) == End::kNoBlock);
  }
  // Taken off by somebody else during the wait.
  {
    SaveWait wait(kStart);
    CHECK(Once(wait, {true, false, {}}, 0ms) == End::kNotYet);
    CHECK(wait.Step({}, kStart + 50ms) == End::kGone);
  }
  // A Swapper's halves: the later one counts.
  {
    SaveWait wait(kStart);
    CHECK(wait.Step(std::vector<Figure>{{true, false, {}}, {}}, kStart) == End::kNotYet);
    CHECK(wait.Step(std::vector<Figure>{{false, true, kStart + 100ms}, {true, true, {}}}, kStart + 200ms) == End::kNotYet);
    CHECK(wait.Step(std::vector<Figure>{{false, true, kStart + 100ms}, {false, true, kStart + 400ms}}, kStart + 500ms) == End::kNotYet);
    CHECK(wait.Step(std::vector<Figure>{{false, true, kStart + 100ms}, {false, true, kStart + 400ms}}, kStart + 1200ms) == End::kSaved);
  }
  // A game that reports its save to the last block (`whole`): off with that word, whatever the pauses between the blocks.
  {
    SaveWait wait(kStart);  // eleven blocks, half a second apart; until 2026-12-28 another 0.7 s followed
    CHECK(Once(wait, {true, false, {}, true}, 0ms) == End::kNotYet);
    for (int at = 100; at < 5600; at += 100) CHECK(Once(wait, {true, true, kStart + Ms(at / 510 * 510), true}, Ms(at)) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 5590ms, true}, 5600ms) == End::kSaved);
  }
  {
    SaveWait wait(kStart);  // a slow computer, over a second between two blocks: by the pause alone it went off in the middle
    CHECK(Once(wait, {true, false, {}, true}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, kStart + 1000ms, true}, 1100ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, kStart + 1000ms, true}, 2300ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, kStart + 2400ms, true}, 2410ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 2400ms, true}, 2450ms) == End::kSaved);
  }
  {
    SaveWait wait(kStart);  // gold while the save runs: the second save is waited for too
    CHECK(Once(wait, {true, false, {}, true}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, kStart + 900ms, true}, 910ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, kStart + 1400ms, true}, 1500ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 1900ms, true}, 1910ms) == End::kSaved);
  }
  {
    SaveWait wait(kStart);  // its word from before the wait doesn't count against a block that came after it
    CHECK(Once(wait, {false, false, kStart - 10ms, true}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, kStart - 10ms, true}, 30ms) == End::kNotYet);
    CHECK(Once(wait, {false, true, kStart + 400ms, true}, 410ms) == End::kSaved);
  }
  {
    SaveWait wait(kStart);  // a Swapper: one half written, the other not
    CHECK(wait.Step(std::vector<Figure>{{true, false, {}, true}, {true, false, {}, true}}, kStart) == End::kNotYet);
    CHECK(wait.Step(std::vector<Figure>{{false, true, kStart + 300ms, true}, {true, true, {}, true}}, kStart + 310ms) == End::kNotYet);
    CHECK(wait.Step(std::vector<Figure>{{false, true, kStart + 300ms, true}, {false, true, kStart + 600ms, true}}, kStart + 610ms) ==
          End::kSaved);
  }
  {
    SaveWait wait(kStart);  // it never writes, and it stops in the middle: the limits
    CHECK(Once(wait, {true, false, {}, true}, 0ms) == End::kNotYet);
    CHECK(Once(wait, {true, true, {}, true}, 2000ms) == End::kLimit);
    SaveWait stuck(kStart);
    CHECK(Once(stuck, {true, false, {}, true}, 0ms) == End::kNotYet);
    CHECK(Once(stuck, {true, true, kStart + 1000ms, true}, 2990ms) == End::kNotYet);
    CHECK(Once(stuck, {true, true, kStart + 1000ms, true}, 3000ms) == End::kLimit);
  }
  {
    FigureSaves saves;
    saves.Report(7, true, true);
    CHECK(saves.Of(7).whole && !saves.AnyAsked());
    saves.WriteNow(7, true);
    CHECK(saves.AnyAsked());
    saves.WriteNow(7, false);
    CHECK(!saves.AnyAsked());
    saves.Report(7, true);
    CHECK(!saves.Of(7).whole);
  }
  // Time stands still while a menu holds the game.
  {
    GameTime time;
    CHECK(time.At(kStart) == kStart);
    time.Hold(kStart);
    time.Hold(kStart + 1s);
    CHECK(time.At(kStart - 200ms) == kStart - 200ms);
    CHECK(time.At(kStart + 5s) == kStart);
    time.Go(kStart + 5s);
    CHECK(time.At(kStart + 5s) == kStart);
    CHECK(time.At(kStart + 6s) == kStart + 1s);
    CHECK(time.At(kStart - 200ms) == kStart - 200ms);  // a block written just before the menu came
    time.Go(kStart + 7s);
    CHECK(time.At(kStart + 7s) == kStart + 2s);
    time.Hold(kStart + 10s);
    time.Go(kStart + 11s);
    CHECK(time.At(kStart + 9s) == kStart + 4s);
    CHECK(time.At(kStart + 12s) == kStart + 6s);
  }
  // What the game reports, and what it is asked.
  {
    FigureSaves saves;
    CHECK(!saves.Of(7).known);
    saves.WriteNow(7, true);  // not a figure the game knows
    CHECK(!saves.Report(7, true));
    CHECK(saves.Of(7).known && saves.Of(7).unsaved);
    const uint64_t before = saves.Of(7).reports;
    saves.WriteNow(7, true);
    CHECK(saves.Report(7, true));
    CHECK(saves.Of(7).reports > before);
    CHECK(!saves.Report(8, true));  // only the one asked for
    CHECK(saves.Report(7, false));
    CHECK(!saves.Of(7).unsaved && saves.Of(8).unsaved);
    // Many figures later the one waited for is still there, one nobody asked for made room.
    for (uint32_t uid = 100; uid < 200; ++uid) saves.Report(uid, false);
    CHECK(saves.Of(7).known && !saves.Of(8).known && saves.Of(199).known);
    saves.WriteNow(7, false);
    CHECK(!saves.Report(7, false));
    CHECK(!saves.Report(0, true) && !saves.Of(0).known);
  }
  return Finish("save_wait");
}
