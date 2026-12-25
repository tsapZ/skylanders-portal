// older_hint: which figures count as older Skylanders, and when the portal menu's hint about them is due.

#include <string>
#include <string_view>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/older_hint.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

// The first figure of a game's category in the catalog; a category that is gone fails the test instead of passing it.
const SkylanderInfo* First(std::string_view game, std::string_view category) {
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.game == game && sky.category == category) return &sky;
  }
  std::fprintf(stderr, "no %s / %s in the catalog\n", std::string(game).c_str(), std::string(category).c_str());
  ++g_failures;
  return nullptr;
}

bool Older(std::string_view game, std::string_view category, std::string_view running = "Imaginators") {
  const SkylanderInfo* sky = First(game, category);
  return sky && IsOlderSkylander(*sky, running);
}

}  // namespace

int main() {
  // Every kind of Skylander from the earlier games.
  CHECK(Older("Spyro's Adventure", "Cores"));
  CHECK(Older("Spyro's Adventure", "Sidekicks"));
  CHECK(Older("Giants", "Giants"));
  CHECK(Older("Giants", "LightCores"));
  CHECK(Older("Swap Force", "Swappers"));
  CHECK(Older("Trap Team", "Trap Masters"));
  CHECK(Older("Trap Team", "Minis"));
  CHECK(Older("Trap Team", "Eon's Elite"));
  CHECK(Older("SuperChargers", "SuperChargers"));
  CHECK(Older("SuperChargers", "Variants"));
  // Not Imaginators' own, not what stands beside a Skylander.
  CHECK(!Older("Imaginators", "Senseis"));
  CHECK(!Older("Imaginators", "Villain Senseis"));
  CHECK(!Older("Imaginators", "Sensei Variants"));
  CHECK(!Older("Imaginators", "Creation Crystals"));
  CHECK(!Older("Imaginators", "Items"));
  CHECK(!Older("Spyro's Adventure", "Items"));
  CHECK(!Older("Trap Team", "Traps"));
  CHECK(!Older("SuperChargers", "Vehicles"));
  CHECK(!Older("SuperChargers", "Vehicle Variants"));
  CHECK(!Older("Giants", "Unreleased"));
  // A game that passes no name has no older ones.
  CHECK(!Older("Spyro's Adventure", "Cores", ""));

  const std::vector<const SkylanderInfo*> chop{FindSkylander(30, 0)};
  REQUIRE_OR_RETURN(chop[0] != nullptr);
  const std::vector<const SkylanderInfo*> sensei{First("Imaginators", "Senseis")};
  const std::vector<const SkylanderInfo*> swapper{nullptr, First("Swap Force", "Swappers")};

  const OlderHint first{.game = "Imaginators"};
  CHECK(OlderHintDue(first, chop));
  CHECK(OlderHintDue(first, swapper));  // either half, and a missing one is skipped
  CHECK(!OlderHintDue(first, sensei));
  CHECK(!OlderHintDue(first, {}));
  CHECK(!OlderHintDue(OlderHint{}, chop));  // the other five games pass nothing

  // Each reason alone keeps it away.
  OlderHint hint = first;
  hint.full_strength = true;
  CHECK(!OlderHintDue(hint, chop));
  hint = first;
  hint.wanted = false;
  CHECK(!OlderHintDue(hint, chop));
  hint = first;
  hint.shown = true;
  CHECK(!OlderHintDue(hint, chop));
  hint = first;
  hint.run = true;
  CHECK(!OlderHintDue(hint, chop));
  hint = first;
  hint.guest = true;
  CHECK(!OlderHintDue(hint, chop));

  return Finish("older_hint");
}
