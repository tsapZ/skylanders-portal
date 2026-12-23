// Unit tests for the "No healing" ledger (portal/health_ledger.h).
#include "portal/health_ledger.h"

#include <cmath>
#include <limits>
#include <optional>
#include <string>
#include <vector>

#include "test_util.h"

using namespace skylanders::portal::run;

namespace {

using Serials = std::vector<uint32_t>;

bool Is(std::optional<double> left, double want) { return left && std::abs(*left - want) < 1e-9; }

void TestPoints() {
  CHECK(HealthPoints(1, 200) == 200 && HealthPoints(0.5, 201) == 101 && HealthPoints(0, 200) == 0);
  CHECK(HealthPoints(0.001, 200) == 1);  // not fallen: never rounded to 0
  CHECK(HealthPoints(0.5, 0) == 0 && HealthPoints(-1, 200) == 0 && HealthPoints(2, 200) == 200);
  CHECK(AllowedHealth(200, 200, 0.6) == 120);  // food
  CHECK(AllowedHealth(90, 200, 0.6) == 90);    // a hit goes through
  CHECK(AllowedHealth(-30, 200, 0.6) == -30);  // the game's own limits stay its own
  CHECK(AllowedHealth(5, 200, 0) == 0);        // a fallen one stays down
}

void TestLosses() {
  HealthLedger ledger;
  const Serials one{0x1234}, other{0x5678}, none{0}, nobody;
  CHECK(!ledger.Left(one) && !ledger.Left(none) && !ledger.Left(nobody));
  CHECK(!ledger.Lost(one, 1) && !ledger.Lost(one, 1.5) && !ledger.Lost(one, std::numeric_limits<double>::quiet_NaN()));
  CHECK(ledger.size() == 0);
  CHECK(ledger.Lost(one, 0.6) && Is(ledger.Left(one), 0.6));
  CHECK(!ledger.Lost(one, 0.8) && Is(ledger.Left(one), 0.6));  // no way up
  CHECK(!ledger.Lost(one, 0.6));                               // nothing new, nothing to write
  CHECK(ledger.Lost(one, 0.4) && Is(ledger.Left(one), 0.4));
  CHECK(!ledger.Left(other));  // another toy has its own
  CHECK(ledger.Lost(other, -0.5) && Is(ledger.Left(other), 0));
  CHECK(!ledger.Lost(none, 0.1) && ledger.size() == 2);
}

// A maximum that goes up and down never moves the share, however the points round.
void TestNoDrift() {
  HealthLedger ledger;
  const Serials one{7};
  CHECK(ledger.Lost(one, 100.0 / 300));
  for (const int max : {300, 455, 7, 1, 300}) {
    const int points = AllowedHealth(max, max, *ledger.Left(one));
    CHECK(points >= 1 && points <= max);
    ledger.Lost(one, double(points + 1) / max);  // what a rounded-up percentage would say
  }
  CHECK(AllowedHealth(300, 300, *ledger.Left(one)) == 100);
}

void TestSwapper() {
  HealthLedger ledger;
  const Serials pair{0xA1, 0xB1}, mixed{0xA1, 0xB2}, fresh{0xA2, 0xB2};
  CHECK(ledger.Lost(pair, 0.5));
  CHECK(Is(ledger.Left(mixed), 0.5) && !ledger.Left(fresh));
  CHECK(ledger.Lost(mixed, 0.3));
  CHECK(Is(ledger.Left(Serials{0xB1}), 0.5) && Is(ledger.Left(Serials{0xB2}), 0.3) && Is(ledger.Left(pair), 0.3));
  // One half is lower already: the other still learns of it.
  CHECK(ledger.Lost(pair, 0.4) && Is(ledger.Left(Serials{0xB1}), 0.4) && Is(ledger.Left(Serials{0xA1}), 0.3));
}

void TestLevelChange() {
  HealthLedger ledger;
  const Serials fallen{1}, weak{2}, hurt{3}, quarter{4};
  ledger.Lost(fallen, 0);
  ledger.Lost(weak, 0.1);
  ledger.Lost(hurt, 0.7);
  ledger.Lost(quarter, 0.25);
  CHECK(ledger.LevelChanged() == 2);
  CHECK(Is(ledger.Left(fallen), 0.25) && Is(ledger.Left(weak), 0.25));
  CHECK(Is(ledger.Left(hurt), 0.7) && Is(ledger.Left(quarter), 0.25));
  CHECK(ledger.LevelChanged() == 0);
  // The game's own second life within a level.
  ledger.Lost(hurt, 0);
  CHECK(ledger.Back(hurt) && Is(ledger.Left(hurt), 0.25) && !ledger.Back(hurt));
  CHECK(!ledger.Back(Serials{9}) && !ledger.Left(Serials{9}));
}

void TestFile() {
  const Serials toy{0x12345678}, second{0xF};
  HealthLedger swap_force, giants;
  swap_force.Lost(toy, 0.6);
  swap_force.Lost(second, 0);
  giants.Lost(toy, 1.0 / 3);
  const std::string first = swap_force.Save("", "Swap Force");
  CHECK(first == "health=1\n0000000F 0 Swap Force\n12345678 600000 Swap Force\nend\n");
  const std::string both = giants.Save(first, "Giants");
  CHECK(IsWholeHealthText(both));
  HealthLedger back;
  back.Load(both, "Swap Force");
  CHECK(back.size() == 2 && Is(back.Left(toy), 0.6) && Is(back.Left(second), 0));
  back.Load(both, "Giants");  // the same toy in another game: a value of its own
  CHECK(back.size() == 1 && back.Left(toy) && AllowedHealth(300, 300, *back.Left(toy)) == 100);
  back.Load(both, "Trap Team");
  CHECK(back.size() == 0);
  // Written again and again: the same text; an empty ledger takes only its own game's lines out.
  CHECK(giants.Save(both, "Giants") == both);
  CHECK(HealthLedger().Save(both, "Giants") == first);
  CHECK(HealthLedger().Save("", "Giants") == "health=1\nend\n" && IsWholeHealthText("health=1\nend\n"));
}

void TestDamagedFile() {
  const std::string whole = "health=1\n0000000F 500000 Giants\nend\n";
  HealthLedger ledger;
  // Cut off anywhere, or something else: ignored as a whole.
  for (size_t length = 0; length < whole.size(); ++length) {
    const std::string cut = whole.substr(0, length);
    CHECK(!IsWholeHealthText(cut));
    ledger.Load(cut, "Giants");
    CHECK(ledger.size() == 0);
  }
  for (const char* text : {"", "\n", "end\n", "health=1\n", "open=\ndone=\n", "health=1\n0000000F 500000 Giantsend\n"}) {
    CHECK(!IsWholeHealthText(text));
  }
  CHECK(!IsWholeHealthText(std::string(64, '\0')));  // what a power cut can leave
  CHECK(HealthLedger().Save(whole.substr(0, 20), "Giants") == "health=1\nend\n");
  // A line that makes no sense: left out, the others count, and it stays in the file.
  const std::string odd =
      "health=1\nnew thing\n0 5 Giants\nXY 5 Giants\n0000000A 2000000 Giants\n0000000B -5 Giants\n\n0000000F 500000 Giants\nend\n";
  ledger.Load(odd, "Giants");
  CHECK(ledger.size() == 1 && Is(ledger.Left(Serials{0xF}), 0.5));
  CHECK(ledger.Save(odd, "Giants") == odd);
}

}  // namespace

int main() {
  TestPoints();
  TestLosses();
  TestNoDrift();
  TestSwapper();
  TestLevelChange();
  TestFile();
  TestDamagedFile();
  return Finish("health_ledger");
}
