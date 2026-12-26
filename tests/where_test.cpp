// where: how often a level began (LevelVisits), by its name and when the game says it starts again.
#include "dev/where.h"
#include "portal/run_logic.h"
#include "portal_rex/file_watch.h"
#include "test_util.h"

namespace skylanders {
void AddFileWatcher(FileWatcher) {}  // no level archives here
}  // namespace skylanders

using namespace skylanders;

int main() {
  // Before the first level there is nothing to start again.
  dev::LevelStartedAgain("test");
  CHECK(dev::LevelVisits() == 0);

  dev::ReportPlace("ww1", false, 0, 0, 0);
  dev::ReportPlace("ww1", true, 1, 2, 3);
  CHECK(dev::LevelVisits() == 1);
  // A note on the place and a moment without a name are the same level still.
  dev::ReportPlace("ww1 (on something)", true, 1, 2, 3);
  dev::ReportPlace("", false, 0, 0, 0);
  dev::ReportPlace("ww1", true, 1, 2, 3);
  CHECK(dev::LevelVisits() == 1);

  // Started again: one more, and the reports after it change nothing.
  dev::LevelStartedAgain("test");
  CHECK(dev::LevelVisits() == 2);
  CHECK(dev::CurrentLevel() == "ww1");
  dev::ReportPlace("ww1", true, 1, 2, 3);
  CHECK(dev::LevelVisits() == 2);
  CHECK(dev::PlaceText() == "ww1 at 1.00 2.00 3.00");

  // While the level has no name for a moment it counts too.
  dev::ReportPlace("", false, 0, 0, 0);
  dev::LevelStartedAgain("test");
  dev::ReportPlace("ww1", true, 1, 2, 3);
  CHECK(dev::LevelVisits() == 3);

  // The play watcher hears of a player, not of a level without one.
  static int heard = 0;
  dev::SetPlayWatcher([](float x, float, float) { heard += int(x); });
  dev::ReportPlace("ww1", false, 5, 2, 3);
  dev::ReportPlace("ww1", true, 1, 2, 3);
  CHECK(heard == 1);

  // Another level and back: by name, as before.
  dev::ReportPlace("town_state1", true, 1, 2, 3);
  dev::ReportPlace("ww1", true, 1, 2, 3);
  CHECK(dev::LevelVisits() == 5);

  // What hangs on it: a team per level is empty again, the run's one second chance is not back.
  portal::run::Teams teams;
  teams.Follow(dev::CurrentLevel(), dev::LevelVisits());
  CHECK(teams.Add(0, "spyro") && teams.Refuses(0, "bash", 1));
  portal::run::RunState run;
  run.nuzlocke = true;
  run.open = "Spyro;Bash";
  CHECK(portal::run::TakeSecondChance(run, "Spyro"));
  dev::LevelStartedAgain("test");
  teams.Follow(dev::CurrentLevel(), dev::LevelVisits());
  CHECK(!teams.Refuses(0, "bash", 1));
  CHECK(!portal::run::TakeSecondChance(run, "Spyro") && !portal::run::TakeSecondChance(run, "Bash"));
  return Finish("where");
}
