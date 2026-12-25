// twin_pads: one controller that shows up twice is left out once, and two people never lose a player by it.

#include "portal/twin_pads.h"
#include "test_util.h"

#include <cstdint>
#include <random>
#include <vector>

using namespace skylanders::portal;

namespace {

constexpr uint16_t kA = 0x1000, kB = 0x2000, kX = 0x4000, kStart = 0x0010, kGuide = 0x0400;
constexpr uint64_t kOne = 1, kTwo = 2, kThree = 3;

struct Press {
  int64_t down, up;
  uint16_t buttons;
};

uint16_t ButtonsAt(const std::vector<Press>& presses, int64_t t) {
  uint16_t buttons = 0;
  for (const Press& p : presses) {
    if (t >= p.down && t < p.up) buttons |= p.buttons;
  }
  return buttons;
}

std::vector<Press> Later(std::vector<Press> presses, int64_t ms) {
  for (Press& p : presses) p.down += ms, p.up += ms;
  return presses;
}

// Reads pads 1 and 2 every `frame` ms as the game does, pad 1 first; settles with pad 1 ranked first.
struct Run {
  TwinPads twins;
  int64_t frame = 16;
  int64_t now = 0;
  int64_t left_out_at = -1, back_at = -1;

  void Step(const TwinPads::State& one, const TwinPads::State& two) {
    const bool changed = twins.Read(kOne, one, now) | twins.Read(kTwo, two, now);
    if (changed) {
      const bool before = twins.CopyOf(kTwo) != 0;
      const uint64_t ranked[] = {kOne, kTwo};
      twins.Settle(ranked);
      const bool after = twins.CopyOf(kTwo) != 0;
      if (after && !before) left_out_at = now;
      if (before && !after) back_at = now;
    }
    now += frame;
  }
  void Play(const std::vector<Press>& one, const std::vector<Press>& two, int64_t until) {
    while (now < until) Step({ButtonsAt(one, now)}, {ButtonsAt(two, now)});
  }
  bool LeftOut() const { return twins.CopyOf(kTwo) == kOne; }
};

// Start, X, X, B, X: 90 ms each, half a second apart.
std::vector<Press> Menu(int64_t from) {
  std::vector<Press> presses;
  for (const uint16_t button : {kStart, kX, kX, kB, kX}) {
    presses.push_back({from, from + 90, button});
    from += 500;
  }
  return presses;
}

}  // namespace

int main() {
  // The same controller twice, the second entry 12 ms late, at 60, 30 and 144 FPS: left out after the fourth press.
  for (const int64_t frame : {16, 33, 7}) {
    Run run;
    run.frame = frame;
    const std::vector<Press> presses = Menu(300);
    run.Play(presses, Later(presses, 12), 1700);
    CHECK(!run.LeftOut());  // three presses so far
    run.Play(presses, Later(presses, 12), 3000);
    CHECK(run.LeftOut());
    CHECK(run.left_out_at >= 1890 && run.left_out_at < 2000);
    CHECK(run.twins.CopyOf(kOne) == 0 && run.twins.AnyLeftOut());
  }
  // The other way round (the first entry is the late one).
  {
    Run run;
    const std::vector<Press> presses = Menu(300);
    run.Play(Later(presses, 12), presses, 3000);
    CHECK(run.LeftOut());
  }
  // One button only: seven presses.
  {
    Run run;
    std::vector<Press> presses;
    for (int i = 0; i < 7; ++i) presses.push_back({300 + i * 300, 390 + i * 300, kX});
    run.Play(presses, presses, 2150);
    CHECK(!run.LeftOut());
    run.Play(presses, presses, 3000);
    CHECK(run.LeftOut());
  }
  // Left out, it stays so through play: presses, both sticks, a lag of 250 ms, a gap in the reading.
  {
    Run run;
    std::vector<Press> presses = Menu(300);
    for (int i = 0; i < 40; ++i) presses.push_back({4000 + i * 250, 4100 + i * 250, uint16_t(i % 3 ? kX : kA)});
    run.Play(presses, Later(presses, 12), 14500);
    CHECK(run.LeftOut() && run.back_at < 0);
    const std::vector<Press> lag{{15000, 15100, kB}};
    run.Play(lag, Later(lag, 250), 16000);
    CHECK(run.LeftOut());
    for (int i = 0; i < 60; ++i) run.Step({0, 30000, 0}, {0, int16_t(i < 10 ? 0 : 30000), 0});
    CHECK(run.LeftOut());
    run.now += 5000;  // the game loaded; the button went down meanwhile
    for (int i = 0; i < 30; ++i) run.Step({kX}, {kX});
    CHECK(run.LeftOut() && run.back_at < 0);
  }
  // Something of its own brings it back within a moment, and the press is still held then: player 2 joins with it.
  {
    Run run;
    const std::vector<Press> presses = Menu(300);
    run.Play(presses, presses, 3000);
    CHECK(run.LeftOut());
    const std::vector<Press> own{{4000, 4300, kX}};
    run.Play({}, own, 5000);
    CHECK(!run.LeftOut());
    CHECK(run.back_at >= 4100 && run.back_at <= 4180);
  }
  // A short tap of its own as well.
  {
    Run run;
    const std::vector<Press> presses = Menu(300);
    run.Play(presses, presses, 3000);
    run.Play({}, {{4000, 4050, kX}}, 5000);
    CHECK(!run.LeftOut());
  }
  // And a stick of its own, or a trigger.
  for (const bool trigger : {false, true}) {
    Run run;
    const std::vector<Press> presses = Menu(300);
    run.Play(presses, presses, 3000);
    CHECK(run.LeftOut());
    for (int i = 0; i < 30; ++i) {
      TwinPads::State two;
      if (trigger) two.rt = 255;
      else two.ly = -32000;
      run.Step({}, two);
    }
    CHECK(!run.LeftOut());
  }
  // After it came back four presses are not enough any more, ten with three buttons are.
  {
    Run run;
    std::vector<Press> presses = Menu(300);
    run.Play(presses, presses, 3000);
    run.Play({}, {{4000, 4300, kX}}, 5000);
    CHECK(!run.LeftOut());
    presses = Menu(5300);
    run.Play(presses, presses, 8000);
    CHECK(!run.LeftOut());
    presses = Menu(8300);
    run.Play(presses, presses, 11000);
    CHECK(run.LeftOut());
  }

  // Long frames (15 FPS): two people pressing the same up to 45 ms apart look like one controller there, and nothing is
  // concluded, for a real copy neither.
  {
    Run run;
    run.frame = 66;
    std::vector<Press> one, two;
    for (int i = 0; i < 40; ++i) {
      const uint16_t button = i % 3 ? kX : kA;
      one.push_back({300 + i * 500, 400 + i * 500, button});
      two.push_back({340 + i * 500, 445 + i * 500, button});
    }
    run.Play(one, two, 21000);
    CHECK(!run.LeftOut() && run.left_out_at < 0);
  }
  // A single long frame takes only its own press out of the count.
  {
    Run run;
    const std::vector<Press> presses = Menu(300);
    while (run.now < 3000) {
      run.frame = run.now >= 1280 && run.now < 1300 ? 90 : 16;
      run.Step({ButtonsAt(presses, run.now)}, {ButtonsAt(presses, run.now)});
    }
    CHECK(run.LeftOut() && run.left_out_at >= 2390);  // the fifth press, not the fourth
  }

  // One person plays, the other pad lies there: never left out.
  {
    Run run;
    std::vector<Press> presses;
    for (int i = 0; i < 200; ++i) presses.push_back({300 + i * 200, 380 + i * 200, uint16_t(i % 2 ? kA : kX)});
    run.Play(presses, {}, 41000);
    CHECK(!run.LeftOut() && run.left_out_at < 0);
  }
  // Two people press A at the very same moment, three times even, with their own presses in between.
  {
    Run run;
    std::vector<Press> one, two;
    for (int i = 0; i < 3; ++i) {
      one.push_back({1000 + i * 1000, 1090 + i * 1000, kA});
      two.push_back({1000 + i * 1000, 1095 + i * 1000, kA});
    }
    one.push_back({4500, 4600, kX});
    two.push_back({5000, 5100, kStart});
    run.Play(one, two, 7000);
    CHECK(!run.LeftOut() && run.left_out_at < 0);
  }
  // Two people who follow the same prompts for an hour, each a quarter of a second or so after it: the same buttons, the
  // same moments, never one controller for longer than a blink.
  {
    std::mt19937 random(20261224);
    std::normal_distribution<double> reaction(250, 60), hold(110, 30);
    const uint16_t buttons[] = {kA, kB, kX};
    int64_t gone = 0;
    Run run;
    std::vector<Press> one, two;
    int64_t t = 1000;
    for (int i = 0; i < 3600; ++i, t += 1000) {
      const uint16_t button = buttons[random() % 3];
      const auto press = [&](std::vector<Press>& to) {
        const int64_t down = t + int64_t(std::max(80.0, reaction(random)));
        to.assign(1, {down, down + int64_t(std::max(40.0, hold(random))), button});
      };
      press(one);
      press(two);
      while (run.now < t + 1000) {
        run.Step({ButtonsAt(one, run.now)}, {ButtonsAt(two, run.now)});
        if (run.LeftOut()) gone += run.frame;
      }
    }
    std::printf("same prompts for an hour: player 2 left out for %lld ms\n", static_cast<long long>(gone));
    CHECK(gone < 10000);
  }

  // The Guide button (a touchpad press) says nothing.
  {
    Run run;
    std::vector<Press> two = Menu(300);
    two.push_back({700, 780, kGuide});
    run.Play(Menu(300), two, 3000);
    CHECK(run.LeftOut());
  }
  // Three entries of one controller: one stays. It goes away: the next one takes its place.
  {
    TwinPads twins;
    const std::vector<Press> presses = Menu(300);
    const uint64_t ranked[] = {kTwo, kOne, kThree};
    for (int64_t t = 0; t < 3000; t += 16) {
      bool changed = false;
      for (const uint64_t id : ranked) changed |= twins.Read(id, {ButtonsAt(presses, t)}, t);
      if (changed) twins.Settle(ranked);
    }
    CHECK(twins.CopyOf(kTwo) == 0 && twins.CopyOf(kOne) == kTwo && twins.CopyOf(kThree) == kTwo);
    const uint64_t left[] = {kOne, kThree};
    twins.Connected(left);
    CHECK(twins.CopyOf(kOne) == 0);
    twins.Settle(left);
    CHECK(twins.CopyOf(kOne) == 0 && twins.CopyOf(kThree) == kOne);
    twins.Clear();
    CHECK(!twins.AnyLeftOut());
  }

  // The places: a left out pad takes none, one in play keeps its own, a gap in the order stays.
  {
    PadPlace pads[] = {{0, 0, false, true}, {1, 1, true, false}, {2, 2, false, false}, {3, 3, false, false}};
    PlacePads(pads);
    CHECK(pads[0].slot == 0 && pads[1].slot == 1 && pads[2].slot == 1 && pads[3].slot == 2);
    // The copy turns out to be a pad of its own: everybody back.
    pads[1].left_out = false;
    PlacePads(pads);
    CHECK(pads[1].slot == 1 && pads[2].slot == 2 && pads[3].slot == 3);
  }
  {
    // The third pad was in play when the second was left out: it stays third. Moved up first, it stays second, and the
    // other one comes back behind it.
    PadPlace third[] = {{0, 0, false, true}, {1, 1, true, false}, {2, 2, false, true}};
    PlacePads(third);
    CHECK(third[2].slot == 2);
    PadPlace second[] = {{0, 0, false, true}, {1, 1, false, false}, {2, 1, false, true}};
    PlacePads(second);
    CHECK(second[1].slot == 2 && second[2].slot == 1);
  }
  {
    PadPlace gap[] = {{1, 0, false, false}, {3, 0, false, false}};
    PlacePads(gap);
    CHECK(gap[0].slot == 1 && gap[1].slot == 3);
  }

  // The report's ids.
  CHECK(PadIdText("0300a3b84c050000e60c000000006800") == "054C:0CE6, USB");
  CHECK(PadIdText("0500a3b84c050000e60c000000016800") == "054C:0CE6, Bluetooth");
  CHECK(PadIdText("030000005e0400008e02000000007801") == "045E:028E, XInput");
  CHECK(PadIdText("030000005e040000ff02000000007200") == "045E:02FF, Raw Input");
  CHECK(PadIdText("03000000536f6d65205061640000 00") == "no USB id");
  CHECK(PadIdText("03000000476f6f642050616400000000") == "no USB id, USB");
  CHECK(PadIdText("") == "no USB id");

  return Finish("twin_pads");
}
