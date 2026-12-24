// The run's rules for toys on a real portal: ToyGate behind RealPortalBridge, with a second SoftwarePortal standing in for
// the real one (as real_portal_bridge_test.cpp) and rules made up here.

#include <algorithm>
#include <chrono>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_info.h"
#include "portal/hybrid/real_portal_bridge.h"
#include "portal/hybrid/toy_gate.h"
#include "portal/software/software_portal.h"
#include "test_util.h"

using namespace skylanders::portal;
using std::chrono::milliseconds;

namespace {

std::chrono::steady_clock::time_point g_now{std::chrono::hours(1)};

// The real portal, counting what is written to its toys and how often their blocks are read.
class Counting final : public PortalDevice {
 public:
  void Write(const Report& report) override {
    if (report[0] == 'W') ++writes;
    if (report[0] == 'Q') ++reads;
    portal.Write(report);
  }
  Report Read() override { return portal.Read(); }
  SoftwarePortal portal;
  int writes = 0;
  int reads = 0;
};

// One game with a real portal and a run.
struct Table {
  explicit Table(const std::filesystem::path& dir) {
    RealPortalBridge::Options options;
    options.backup_dir = dir;
    options.now = [] { return g_now; };
    options.on_arrived = [this](int slot) { arrived.push_back(slot); };
    options.gate_on = [this] {
      ++asked;
      return on;
    };
    options.on_toys = [this](const std::vector<RealToy>& toys) {
      if (answers) bridge->Answer(gate.Judge(toys, g_now));
    };
    bridge = std::make_unique<RealPortalBridge>(&game, options);
    game.SetWriteCallback([this](int slot, const FigureData& data, const std::optional<std::filesystem::path>& source) {
      bridge->OnEmulatedWrite(slot, data);
      if (source) SaveFigureFileAtomic(*source, data);
    });
    // The game watches its portal.
    Report activate{};
    activate[0] = 'A';
    activate[1] = 1;
    game.Write(activate);
  }

  void RunFor(milliseconds time) {
    for (const auto end = g_now + time; g_now < end; g_now += std::chrono::microseconds(250)) bridge->Step(&real);
  }

  // The names of the figures the game has, in order.
  std::vector<std::string> InGame() const {
    std::vector<std::string> names;
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      const auto data = game.Figure(slot);
      if (!data) continue;
      const SkylanderInfo* sky = FindSkylander(ReadFigureId(*data), ReadFigureVariant(*data));
      names.push_back(sky ? std::string(sky->name) : "?");
    }
    std::sort(names.begin(), names.end());
    return names;
  }
  size_t Count() const { return InGame().size(); }

  Counting real;
  SoftwarePortal game;
  bool on = true;
  bool answers = true;                 // false: nobody judges (the menu's thread is busy)
  int asked = 0;                       // Options::gate_on calls
  std::set<std::string> locked;        // characters
  std::set<std::string> tired;         // characters
  std::set<std::string> team;          // player 1's
  size_t team_size = 0;                // 0: no limit
  std::set<uint32_t> busy;             // players with another Skylander on
  std::vector<uint32_t> free_players{0, 1};
  bool crystal_locked = false;
  std::vector<std::string> said;
  std::vector<std::string> joined;
  std::vector<uint32_t> joined_players;
  std::vector<int> arrived;
  ToyGate gate{{
      .extra = [](const SkylanderInfo& sky) { return sky.category == "Items" || sky.category == "Traps" ||
                                                     sky.category == "Vehicles" || sky.category == "Sidekicks"; },
      .locked =
          [this](const RealToy& toy, const SkylanderInfo& sky, std::string& why) {
            if (sky.category == "Creation Crystals") {
              if (!toy.whole) return ToyGate::Lock::kReadAll;
              why = "crystal";
              return crystal_locked ? ToyGate::Lock::kLocked : ToyGate::Lock::kFree;
            }
            if (!locked.contains(std::string(CharacterName(sky)))) return ToyGate::Lock::kFree;
            why = std::string(CharacterName(sky)) + " is locked";
            return ToyGate::Lock::kLocked;
          },
      .rests =
          [this](const SkylanderInfo& sky, std::string& why) {
            why = std::string(CharacterName(sky)) + " rests";
            return tired.contains(std::string(CharacterName(sky)));
          },
      .player =
          [this](const SkylanderInfo&, const std::vector<uint32_t>& taken) {
            for (const uint32_t p : free_players) {
              if (std::find(taken.begin(), taken.end(), p) == taken.end()) return p;
            }
            return 0u;
          },
      .busy = [this](uint32_t player, const SkylanderInfo&) { return busy.contains(player); },
      .team_full =
          [this](uint32_t player, const SkylanderInfo& lead, std::string& why) {
            why = "the team is full";
            return player == 0 && team_size > 0 && team.size() >= team_size && !team.contains(std::string(CharacterName(lead)));
          },
      .joined =
          [this](uint32_t player, const SkylanderInfo& lead) {
            joined.emplace_back(CharacterName(lead));
            joined_players.push_back(player);
            if (player == 0) team.emplace(CharacterName(lead));
          },
      .say = [this](const SkylanderInfo&, const std::string& why) { said.push_back(why); },
  }};
  std::unique_ptr<RealPortalBridge> bridge;
};

const SkylanderInfo* Named(std::string_view name) {
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.name == name) return &sky;
  }
  return nullptr;
}

const SkylanderInfo* OfCategory(std::string_view category) {
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.category == category) return &sky;
  }
  return nullptr;
}

FigureData Toy(const SkylanderInfo& sky, uint8_t number) {
  return CreateBlankFigure(sky.id, sky.variant, {number, 0x22, 0x33, 0x44});
}

void GameWrite(SoftwarePortal& game, int slot, int block, uint8_t fill) {
  Report w{};
  w[0] = 'W';
  w[1] = uint8_t(slot);
  w[2] = uint8_t(block);
  std::fill(w.begin() + 3, w.begin() + 3 + kBlockSize, fill);
  game.Write(w);
}

bool BlockIs(const std::optional<FigureData>& data, int block, uint8_t fill) {
  return data && std::all_of(data->begin() + block * int(kBlockSize), data->begin() + (block + 1) * int(kBlockSize),
                             [&](uint8_t b) { return b == fill; });
}

size_t FilesIn(const std::filesystem::path& dir) {
  std::error_code ec;
  size_t count = 0;
  for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) ++count;
  return count;
}

}  // namespace

int main() {
  const std::filesystem::path root =
      std::filesystem::temp_directory_path() /
      ("skylanders_toy_gate_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));
  int folder = 0;
  const auto dir = [&] {
    const std::filesystem::path one = root / std::to_string(++folder);
    std::filesystem::create_directories(one);
    return one;
  };

  const SkylanderInfo* spyro = Named("Spyro");
  const SkylanderInfo* chop = Named("Chop Chop");
  const SkylanderInfo* gill = Named("Gill Grunt");
  REQUIRE_OR_RETURN(spyro && chop && gill);
  // Two Swappers' halves.
  std::vector<const SkylanderInfo*> tops;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (GetSwapperHalf(sky) != SwapperHalf::kTop || !SwapperPartner(sky)) continue;
    if (tops.empty() || CharacterName(*tops.back()) != CharacterName(sky)) tops.push_back(&sky);
  }
  REQUIRE_OR_RETURN(tops.size() >= 2);
  const SkylanderInfo &top_a = *tops[0], &top_b = *tops[1];
  const SkylanderInfo &bottom_a = *SwapperPartner(top_a), &bottom_b = *SwapperPartner(top_b);
  const std::string name_a(CharacterName(top_a)), name_b(CharacterName(top_b));
  REQUIRE_OR_RETURN(name_a == CharacterName(bottom_a) && name_b == CharacterName(bottom_b) && name_a != name_b);

  // Locked: the game sees an empty portal however long the toy stands there, the player reads why once, nothing is written
  // to the toy and no backup file is made. Its Soul Gem found while it stands there: in, without lifting it.
  {
    const auto folder = dir();
    Table t(folder);
    t.locked = {"Chop Chop"};
    const FigureData toy = Toy(*chop, 1);
    t.real.portal.PlaceFigure(0, toy);
    t.RunFor(milliseconds(5000));
    CHECK(t.Count() == 0);
    CHECK(t.arrived.empty());
    CHECK(t.said == std::vector<std::string>{"Chop Chop is locked"});
    CHECK(t.real.writes == 0);
    CHECK(t.real.reads <= 8);  // only its first blocks, not again and again
    CHECK(t.real.portal.Figure(0) == toy);
    CHECK(FilesIn(folder) == 0);
    CHECK(t.bridge->RealUids().empty());
    t.locked.clear();
    t.RunFor(milliseconds(700));
    CHECK(t.InGame() == std::vector<std::string>{"Chop Chop"});
    CHECK(t.arrived.size() == 1);
    CHECK(t.joined == std::vector<std::string>{"Chop Chop"});
    CHECK(t.gate.PlayerOf(RealPortalBridge::UidOf(toy)) == 0u);
    t.RunFor(milliseconds(500));
    CHECK(t.game.Figure(t.arrived[0]) == toy);  // whole
    CHECK(FilesIn(folder) == 1);
    CHECK(t.said.size() == 1);
    // And it is played as every toy: the game's writes go onto it.
    GameWrite(t.game, t.arrived[0], 8, 0xAB);
    t.RunFor(milliseconds(200));
    CHECK(BlockIs(t.real.portal.Figure(0), 8, 0xAB));
    // Off and on again: another placing. Locked again meanwhile (a new run): said again.
    t.real.portal.RemoveFigure(0);
    t.RunFor(milliseconds(200));
    CHECK(t.Count() == 0);
    t.locked = {"Chop Chop"};
    t.real.portal.PlaceFigure(0, toy);
    t.RunFor(milliseconds(2000));
    CHECK(t.Count() == 0);
    CHECK(t.said.size() == 2);
  }

  // Fallen while the game has it: its last save still goes onto the toy, then it goes off and stays off.
  {
    Table t(dir());
    const FigureData toy = Toy(*spyro, 2);
    t.real.portal.PlaceFigure(3, toy);
    t.RunFor(milliseconds(500));
    CHECK(t.Count() == 1);
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    t.locked = {"Spyro"};
    for (int block = 8; block < 15; ++block) {  // a save of several blocks, 100 ms apart
      if (block % 4 != 3) GameWrite(t.game, t.arrived[0], block, uint8_t(0x50 + block));
      t.RunFor(milliseconds(100));
    }
    CHECK(t.Count() == 1);  // not in the middle of it
    t.RunFor(milliseconds(1500));
    CHECK(t.Count() == 0);
    for (int block = 8; block < 15; ++block) {
      if (block % 4 != 3) CHECK(BlockIs(t.real.portal.Figure(3), block, uint8_t(0x50 + block)));
    }
    CHECK(t.said.size() == 1);
    const int writes = t.real.writes, reads = t.real.reads;
    t.RunFor(milliseconds(5000));
    CHECK(t.Count() == 0);
    CHECK(t.said.size() == 1);  // still the same placing
    CHECK(t.real.writes == writes);
    CHECK(t.real.reads == reads);
    // A new run: back in, with what the game wrote to it before.
    t.locked.clear();
    t.RunFor(milliseconds(1500));
    REQUIRE_OR_RETURN(t.arrived.size() == 2);
    CHECK(BlockIs(t.game.Figure(t.arrived[1]), 8, 0x58));
  }

  // A game that never stops writing can't keep a refused toy on.
  {
    Table t(dir());
    t.real.portal.PlaceFigure(0, Toy(*spyro, 3));
    t.RunFor(milliseconds(500));
    t.locked = {"Spyro"};
    for (int i = 0; i < 60; ++i) {
      if (t.Count()) GameWrite(t.game, t.arrived[0], 8, uint8_t(i));
      t.RunFor(milliseconds(100));
    }
    CHECK(t.Count() == 0);
  }

  // Both halves of a Swapper are one Skylander.
  {
    Table t(dir());
    t.real.portal.PlaceFigure(0, Toy(bottom_a, 4));  // the bottom first
    t.real.portal.PlaceFigure(1, Toy(top_a, 5));
    t.team_size = 1;
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 2);
    CHECK(t.joined == std::vector<std::string>{name_a});  // once
    CHECK(t.said.empty());
    // Another top with the same bottom is another Skylander: no room. The bottom the game has stays.
    t.real.portal.RemoveFigure(1);
    t.RunFor(milliseconds(300));
    t.real.portal.PlaceFigure(1, Toy(top_b, 6));
    t.RunFor(milliseconds(3000));
    CHECK(t.InGame() == std::vector<std::string>{std::string(bottom_a.name)});
    CHECK(t.said == std::vector<std::string>{"the team is full"});
    // The next level: teams empty.
    t.team.clear();
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 2);
    CHECK(t.joined == (std::vector<std::string>{name_a, name_b}));
  }

  // One half locked: neither comes in, said once. The locked half off: the other one may.
  {
    Table t(dir());
    t.locked = {name_a};
    t.real.portal.PlaceFigure(0, Toy(top_b, 7));
    t.real.portal.PlaceFigure(1, Toy(bottom_a, 8));
    t.RunFor(milliseconds(4000));
    CHECK(t.Count() == 0);
    CHECK(t.arrived.empty());  // not for a moment either
    CHECK(t.said == std::vector<std::string>{name_a + " is locked"});
    t.real.portal.RemoveFigure(1);
    t.RunFor(milliseconds(1000));
    CHECK(t.InGame() == std::vector<std::string>{std::string(top_b.name)});
    // Its own bottom: a whole Skylander.
    t.real.portal.PlaceFigure(1, Toy(bottom_b, 9));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 2);
    CHECK(t.joined == std::vector<std::string>{name_b});
    // The locked half next to a half the game has: both off, whatever came first.
    t.real.portal.RemoveFigure(1);
    t.RunFor(milliseconds(300));
    t.real.portal.PlaceFigure(1, Toy(bottom_a, 8));
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 0);
    CHECK(t.said.size() == 2);
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 0);
    CHECK(t.said.size() == 2);
  }

  // A full team and the bottom half first: its top, already in the team, comes a second later. No message meanwhile. A
  // half that stays alone gets it.
  {
    Table t(dir());
    t.team_size = 1;
    t.team = {name_a};
    t.real.portal.PlaceFigure(0, Toy(bottom_b, 10));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 0);
    t.busy = {0};  // the menu is open: not in its way, the half wasn't refused
    t.real.portal.PlaceFigure(1, Toy(top_a, 11));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 2);
    CHECK(t.said.empty());
    t.busy.clear();
    t.real.portal.RemoveFigure(0);
    t.real.portal.RemoveFigure(1);
    t.RunFor(milliseconds(300));
    t.real.portal.PlaceFigure(0, Toy(bottom_b, 10));
    t.RunFor(milliseconds(5000));
    CHECK(t.Count() == 0);
    CHECK(t.said.size() == 1);
  }

  // Items, traps, vehicles and sidekicks, and a toy nobody knows: through, whatever the run says, and never in a team.
  for (const char* category : {"Items", "Traps", "Vehicles", "Sidekicks"}) {
    const SkylanderInfo* sky = OfCategory(category);
    REQUIRE_OR_RETURN(sky);
    Table t(dir());
    t.locked = {std::string(CharacterName(*sky))};
    t.tired = t.locked;
    t.team_size = 1;
    t.team = {"Spyro"};
    t.real.portal.PlaceFigure(0, Toy(*sky, 12));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 1);
    CHECK(t.said.empty() && t.joined.empty());
  }
  {
    Table t(dir());
    t.real.portal.PlaceFigure(0, CreateBlankFigure(0xFFF0, 0, {13, 0x22, 0x33, 0x44}));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 1);
  }

  // Out of health: not back in before the level ends; one the game still has stays.
  {
    Table t(dir());
    t.real.portal.PlaceFigure(0, Toy(*gill, 14));
    t.RunFor(milliseconds(500));
    t.tired = {"Gill Grunt"};
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 1);
    t.real.portal.RemoveFigure(0);
    t.RunFor(milliseconds(200));
    t.real.portal.PlaceFigure(0, Toy(*gill, 14));
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 0);
    CHECK(t.said == std::vector<std::string>{"Gill Grunt rests"});
    t.tired.clear();
    t.RunFor(milliseconds(700));
    CHECK(t.Count() == 1);
  }

  // Two toys at once are two players', also while the rules are asked: a team of one takes both.
  {
    Table t(dir());
    t.team_size = 1;
    t.real.portal.PlaceFigure(0, Toy(*spyro, 15));
    t.real.portal.PlaceFigure(1, Toy(*gill, 16));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 2);
    CHECK(t.joined_players == (std::vector<uint32_t>{0, 1}));
  }

  // Refused, then the player puts another Skylander on through the menu (as the message says): the toy isn't the second
  // player's now, and freed it waits until its player's other Skylander is off.
  {
    Table t(dir());
    t.team_size = 1;
    t.team = {"Spyro"};
    t.real.portal.PlaceFigure(0, Toy(*gill, 17));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 0);
    t.free_players = {1};
    t.busy = {0};
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 0);
    t.team.clear();
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 0);
    t.busy.clear();
    t.RunFor(milliseconds(700));
    CHECK(t.Count() == 1);
    CHECK(t.joined_players == std::vector<uint32_t>{0});
    CHECK(t.said.size() == 1);
  }

  // A creation crystal is judged by the Imaginator on it, past the first blocks: read whole first.
  {
    const SkylanderInfo* crystal = OfCategory("Creation Crystals");
    REQUIRE_OR_RETURN(crystal);
    for (const bool locked : {false, true}) {
      Table t(dir());
      t.crystal_locked = locked;
      const FigureData toy = Toy(*crystal, 18);
      t.real.portal.PlaceFigure(0, toy);
      t.RunFor(milliseconds(1500));
      CHECK(t.Count() == (locked ? 0u : 1u));
      CHECK(t.said.size() == (locked ? 1u : 0u));
      CHECK(t.real.reads == int(kBlockCount));  // once, not again when it comes in
      if (!locked) {
        REQUIRE_OR_RETURN(t.arrived.size() == 1);
        CHECK(t.game.Figure(t.arrived[0]) == toy);
        CHECK(!t.game.IsLoading(t.arrived[0]));
        const auto source = t.game.Source(t.arrived[0]);
        CHECK(source && LoadFigureFile(*source) == toy);
        GameWrite(t.game, t.arrived[0], 9, 0xCD);
        t.RunFor(milliseconds(200));
        CHECK(BlockIs(t.real.portal.Figure(0), 9, 0xCD));
        CHECK(source && BlockIs(LoadFigureFile(*source), 9, 0xCD));
      }
    }
  }

  // No run on: a toy goes straight in, nobody is asked about it, and the setting is looked at twice a second. A run
  // started while a locked toy stands there takes it off, one ended brings it back.
  {
    Table t(dir());
    t.on = false;
    t.answers = false;
    t.locked = {"Spyro"};
    t.real.portal.PlaceFigure(0, Toy(*spyro, 19));
    t.RunFor(milliseconds(100));
    CHECK(t.Count() == 1);
    CHECK(t.said.empty() && t.joined.empty());
    const int asked = t.asked;
    t.RunFor(milliseconds(5000));
    CHECK(t.asked - asked <= 11);
    t.on = t.answers = true;
    t.RunFor(milliseconds(2000));
    CHECK(t.Count() == 0);
    CHECK(t.said.size() == 1);
    t.on = false;
    t.RunFor(milliseconds(700));
    CHECK(t.Count() == 1);
  }

  // Nobody answers (the menu's thread is busy): the toy waits, and comes in with the answer. Lifted before that: the late
  // answer doesn't let the next toy in that slot through.
  {
    Table t(dir());
    t.answers = false;
    t.real.portal.PlaceFigure(0, Toy(*spyro, 20));
    t.RunFor(milliseconds(1500));
    CHECK(t.Count() == 0);
    t.answers = true;
    t.RunFor(milliseconds(700));
    CHECK(t.Count() == 1);
    t.real.portal.RemoveFigure(0);
    t.RunFor(milliseconds(200));
    t.answers = false;
    t.bridge->Answer({{0, 1, ToyAnswer::kIn}});
    t.real.portal.PlaceFigure(0, Toy(*gill, 21));
    t.RunFor(milliseconds(1500));
    CHECK(t.Count() == 0);
  }

  // Fast on and off: a refused toy never shows, the free one never stays behind.
  {
    Table t(dir());
    t.locked = {"Chop Chop"};
    for (int i = 0; i < 25; ++i) {
      t.real.portal.PlaceFigure(0, Toy(i % 2 ? *spyro : *chop, uint8_t(30 + i)));
      t.RunFor(milliseconds(10 + 7 * i));
      const auto now = t.InGame();
      CHECK(std::find(now.begin(), now.end(), "Chop Chop") == now.end());
      t.real.portal.RemoveFigure(0);
      t.RunFor(milliseconds(20));
    }
    t.RunFor(milliseconds(500));
    CHECK(t.Count() == 0);
    CHECK(t.real.writes == 0);
  }

  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  return Finish("toy_gate");
}
