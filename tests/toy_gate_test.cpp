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
#include <utility>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_info.h"
#include "portal/hybrid/real_portal_bridge.h"
#include "portal/hybrid/toy_gate.h"
#include "portal/run_logic.h"
#include "portal/software/software_portal.h"
#include "test_util.h"

using namespace skylanders::portal;
using std::chrono::milliseconds;

namespace {

std::chrono::steady_clock::time_point g_now{std::chrono::hours(1)};

// The real portal, counting what is written to its toys and how often their blocks are read. It can be slow (a Trap Team
// portal takes 9 s for a toy) and refuse a block.
class Counting final : public PortalDevice {
 public:
  void Write(const Report& report) override {
    if (report[0] == 'W') ++writes;
    if (report[0] == 'Q') ++reads;
    if (report[0] == 'W' && report[2] == refuse_write) {
      Report refused{};
      refused[0] = 0x57;
      refused[1] = report[1] & 0x0F;
      refused[2] = report[2];
      refused_ = refused;
      return;
    }
    if (latency.count() > 0 && (report[0] == 'W' || report[0] == 'Q')) {
      busy_ = report;
      done_ = g_now + latency;
      return;
    }
    portal.Write(report);
  }
  Report Read() override {
    if (refused_) return *std::exchange(refused_, std::nullopt);
    if (busy_ && g_now >= done_) portal.Write(*std::exchange(busy_, std::nullopt));
    return portal.Read();
  }
  SoftwarePortal portal;
  int writes = 0;
  int reads = 0;
  milliseconds latency{0};  // for each block
  int refuse_write = -1;    // this block can't be written

 private:
  std::optional<Report> busy_, refused_;
  std::chrono::steady_clock::time_point done_{};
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
    options.log = [this](const std::string& text) { log.push_back(text); };
    options.on_toys = [this](const std::vector<RealToy>& toys) {
      last_toys = toys;
      if (!answers) return;
      const std::vector<ToyVerdict> verdicts = gate.Judge(toys, g_now);
      for (size_t i = 0; i < verdicts.size(); ++i) {
        const auto toy = std::find_if(toys.begin(), toys.end(),
                                      [&](const RealToy& t) { return t.placing == verdicts[i].placing; });
        if (verdicts[i].answer == ToyAnswer::kOut && toy->in_game && !refused_at) refused_at = g_now;
      }
      bridge->Answer(verdicts);
    };
    bridge = std::make_unique<RealPortalBridge>(&game, options);
    game.SetWriteCallback([this](int slot, const WrittenFigure& data, const std::optional<std::filesystem::path>& source) {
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
  std::set<std::string> locked_extras;  // items, by category
  std::set<std::string> tired;         // characters
  std::set<std::string> team;          // player 1's
  size_t team_size = 0;                // 0: no limit
  std::set<uint32_t> busy;             // players with another Skylander on
  std::vector<uint32_t> free_players{0, 1};
  std::map<std::string, uint32_t> wishes;  // who asked for a character
  bool crystal_locked = false;
  std::vector<std::string> said;
  std::vector<std::string> joined;
  std::vector<uint32_t> joined_players;
  std::vector<int> arrived;
  std::vector<std::string> log;
  std::vector<RealToy> last_toys;
  std::optional<std::chrono::steady_clock::time_point> refused_at;  // a toy the game has, the first time
  ToyGate gate{{
      .extra = [](const SkylanderInfo& sky) { return sky.category == "Items" || sky.category == "Traps" ||
                                                     sky.category == "Vehicles" || sky.category == "Sidekicks"; },
      .extra_locked =
          [this](const SkylanderInfo& sky, std::string& why) {
            why = "the item is locked";
            return locked_extras.contains(std::string(sky.category));
          },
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
          [this](const SkylanderInfo&, const std::vector<ToyTaken>& taken) {
            for (const uint32_t p : free_players) {
              if (std::none_of(taken.begin(), taken.end(), [&](const ToyTaken& t) { return t.player == p; })) return p;
            }
            return 0u;
          },
      .asked = [this](const RealToy&, const SkylanderInfo& sky) -> std::optional<uint32_t> {
        const auto it = wishes.find(std::string(CharacterName(sky)));
        return it == wishes.end() ? std::nullopt : std::optional<uint32_t>(it->second);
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

// A block a save may hold. Not 2 and 4: no game writes them, and a toy with data in both counts as a signed one, whose
// blocks 34 and 62 are never written (save_area.h).
bool Writable(int block) { return block > 4 && block % 4 != 3; }

// A whole save: every block the game may write, each with its own content.
void Save(SoftwarePortal& game, int slot) {
  for (int block = 0; block < int(kBlockCount); ++block) {
    if (Writable(block)) GameWrite(game, slot, block, uint8_t(0x80 + block));
  }
}
bool HasSave(const std::optional<FigureData>& data) {
  for (int block = 0; block < int(kBlockCount); ++block) {
    if (Writable(block) && !BlockIs(data, block, uint8_t(0x80 + block))) return false;
  }
  return data.has_value();
}

// The game reading a figure block by block, the next one as soon as the last one came, while the bridge runs.
struct Reader {
  Table& t;
  int slot;
  int block = -1;
  void RunFor(milliseconds time) {
    for (int i = 0; i < int(time.count()); ++i) {
      for (;;) {
        const Report reply = t.game.Read();
        if (reply[0] == 0x51 && (reply[1] & 0x0F) == slot && reply[2] == block) Next();
        if (reply[0] == 0 || reply[0] == 0x53) break;
      }
      if (block < 0) Next();
      t.RunFor(milliseconds(1));
    }
  }
  void Next() {
    if (block + 1 >= int(kBlockCount)) return;
    Report q{};
    q[0] = 'Q';
    q[1] = uint8_t(slot);
    q[2] = uint8_t(++block);
    t.game.Write(q);
  }
};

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
    t.RunFor(milliseconds(2000));  // once the game went quiet (ToySave::Limits::quiet)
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

  // A slow portal, a second toy the game is reading (its blocks went before every write), and a whole save of the Skylander
  // that fell: nothing of it is lost. The toy gets all of it, though the game's copy is long off, and comes back with it,
  // without an old backup put aside.
  for (const int lifted_after : {0, 1000, 2500, 5000, 9000}) {
    const auto folder = dir();
    Table t(folder);
    t.real.latency = milliseconds(140);
    t.real.portal.PlaceFigure(0, Toy(*spyro, 60));
    t.RunFor(milliseconds(12000));
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    const auto file = t.game.Source(t.arrived[0]);
    REQUIRE_OR_RETURN(file && std::filesystem::exists(*file));
    t.real.portal.PlaceFigure(1, Toy(*gill, 61));
    t.RunFor(milliseconds(2000));
    REQUIRE_OR_RETURN(t.arrived.size() == 2);
    Reader reader{t, t.arrived[1]};
    reader.RunFor(milliseconds(300));
    t.locked = {"Spyro"};
    Save(t.game, t.arrived[0]);
    if (lifted_after) {
      reader.RunFor(milliseconds(lifted_after));
      const auto toy = t.real.portal.Figure(0);
      t.real.portal.RemoveFigure(0);
      CHECK(HasSave(toy) || HasSave(LoadFigureFile(*file)));
      t.RunFor(milliseconds(500));
      CHECK(HasSave(toy) || HasSave(LoadFigureFile(*file)));
      continue;
    }
    reader.RunFor(milliseconds(60000));
    CHECK(t.InGame() == std::vector<std::string>{"Gill Grunt"});
    CHECK(HasSave(t.real.portal.Figure(0)));
    CHECK(HasSave(LoadFigureFile(*file)));
    t.locked.clear();
    t.RunFor(milliseconds(12000));
    REQUIRE_OR_RETURN(t.arrived.size() == 3);
    CHECK(HasSave(t.game.Figure(t.arrived[2])));
    CHECK(t.game.Source(t.arrived[2]) == *file);
    CHECK(FilesIn(folder) == 2);
  }

  // It falls while it is still being read itself: the game's writes are in no file then. The rest of the toy is read, and
  // both have the whole save; a block the portal refuses is in the file and in the copy that comes back, and a second file
  // says what the toy goes without.
  for (const int refused : {-1, 61}) {
    const auto folder = dir();
    Table t(folder);
    t.real.latency = milliseconds(140);
    t.real.refuse_write = refused;
    const FigureData before = Toy(*spyro, 62);
    t.real.portal.PlaceFigure(0, before);
    t.RunFor(milliseconds(1800));
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    CHECK(t.game.IsLoading(t.arrived[0]));
    const auto file = t.game.Source(t.arrived[0]);
    REQUIRE_OR_RETURN(file.has_value());
    t.locked = {"Spyro"};
    Save(t.game, t.arrived[0]);
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 0);  // off the game's portal at once, its writes still going out
    CHECK(!HasSave(t.real.portal.Figure(0)));
    CHECK(std::none_of(t.log.begin(), t.log.end(), [](const std::string& line) {
      return line.find("they are in the backup") != std::string::npos || line.find("is in the backup") != std::string::npos;
    }));
    t.RunFor(milliseconds(70000));
    CHECK(HasSave(t.real.portal.Figure(0)) == (refused < 0));
    CHECK(HasSave(LoadFigureFile(*file)));
    const auto saved = LoadFigureFile(*file);
    for (const int block : {0, 1, 3, 63}) {  // and the toy's own blocks as they were
      CHECK(saved && std::equal(saved->begin() + block * int(kBlockSize), saved->begin() + (block + 1) * int(kBlockSize),
                                before.begin() + block * int(kBlockSize)));
    }
    t.locked.clear();
    t.RunFor(milliseconds(refused < 0 ? 2000 : 12000));  // without its whole save it is read again first
    REQUIRE_OR_RETURN(t.arrived.size() == 2);
    CHECK(HasSave(t.game.Figure(t.arrived[1])));
    CHECK(FilesIn(folder) == (refused < 0 ? 1u : 2u));
    // The portal takes the block now: the toy gets the rest of the save.
    t.real.refuse_write = -1;
    t.RunFor(milliseconds(30000));
    CHECK(HasSave(t.real.portal.Figure(0)));
    CHECK(FilesIn(folder) == 1);
  }

  // Lifted without its last save and put on again during a run: read whole before it comes in, also when it was locked at
  // first, and its save is finished.
  for (const bool locked : {false, true}) {
    const auto folder = dir();
    Table t(folder);
    t.real.refuse_write = 61;
    t.real.portal.PlaceFigure(0, Toy(*spyro, 73));
    t.RunFor(milliseconds(1000));
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    Save(t.game, t.arrived[0]);
    t.RunFor(milliseconds(4000));
    const auto toy = t.real.portal.Figure(0);
    REQUIRE_OR_RETURN(toy && !HasSave(toy));
    t.real.portal.RemoveFigure(0);
    t.RunFor(milliseconds(500));
    CHECK(FilesIn(folder) == 2);
    t.real.refuse_write = -1;
    if (locked) t.locked = {"Spyro"};
    t.real.portal.PlaceFigure(0, *toy);
    t.RunFor(milliseconds(3000));
    if (locked) {
      CHECK(t.Count() == 0);
      CHECK(t.real.portal.Figure(0) == toy);
      t.locked.clear();
      t.RunFor(milliseconds(3000));
    }
    REQUIRE_OR_RETURN(t.arrived.size() == 2);
    CHECK(HasSave(t.game.Figure(t.arrived[1])));
    t.RunFor(milliseconds(5000));
    CHECK(HasSave(t.real.portal.Figure(0)));
    CHECK(FilesIn(folder) == 1);
    CHECK(t.said.size() == (locked ? 1u : 0u));
  }

  // Refused while the menu has its copy off, lifted before the toy was read whole: what is read of it after that is in the
  // file and in the copy that comes back too. A file changed meanwhile is kept under another name.
  for (const bool changed : {false, true}) {
    const auto folder = dir();
    Table t(folder);
    t.real.latency = milliseconds(20);
    FigureData toy = Toy(*spyro, 68);
    t.real.portal.PlaceFigure(0, toy);
    for (int i = 0; i < 3000 && t.arrived.empty(); ++i) t.RunFor(milliseconds(1));
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    CHECK(t.game.IsLoading(t.arrived[0]));
    const auto file = t.game.Source(t.arrived[0]);
    REQUIRE_OR_RETURN(file.has_value());
    GameWrite(t.game, t.arrived[0], 8, 0x77);
    std::fill_n(toy.begin() + 8 * kBlockSize, kBlockSize, uint8_t(0x77));
    t.RunFor(milliseconds(50));
    t.game.RemoveFigure(t.arrived[0]);
    t.RunFor(milliseconds(3000));
    FigureData edited = toy;
    edited[20 * kBlockSize] ^= 0xFF;
    if (changed) CHECK(SaveFigureFileAtomic(*file, edited));
    t.locked = {"Spyro"};
    t.RunFor(milliseconds(4000));
    CHECK(t.real.portal.Figure(0) == toy);
    CHECK(LoadFigureFile(*file) == toy);
    if (changed) {
      bool kept = false;
      for (const auto& entry : std::filesystem::directory_iterator(folder)) {
        kept = kept || LoadFigureFile(entry.path()) == edited;
      }
      CHECK(kept);
    }
    t.locked.clear();
    t.RunFor(milliseconds(2000));
    REQUIRE_OR_RETURN(t.arrived.size() == 2);
    CHECK(t.game.Figure(t.arrived[1]) == toy);
    CHECK(t.real.portal.Figure(0) == toy);
  }

  // The next toy put on right after a fallen one went off gets the same slot of the game's portal: what the game writes to
  // it is its own at once, whichever of the two stands in the lower slot of the real portal.
  for (const bool fallen_lower : {false, true}) {
    const auto folder = dir();
    Table t(folder);
    const int fallen = fallen_lower ? 0 : 1, next = 1 - fallen;
    t.real.portal.PlaceFigure(fallen, Toy(*spyro, 70));
    t.RunFor(milliseconds(1000));
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    t.locked = {"Spyro"};
    for (int i = 0; i < 5000 && t.Count() == 1; ++i) t.RunFor(milliseconds(1));
    CHECK(t.Count() == 0);
    const auto off = g_now;
    t.real.portal.PlaceFigure(next, Toy(*gill, 71));
    for (int i = 0; i < 1000 && t.arrived.size() == 1; ++i) t.RunFor(milliseconds(1));
    REQUIRE_OR_RETURN(t.arrived.size() == 2);
    CHECK(t.arrived[1] == t.arrived[0]);
    CHECK(g_now - off < milliseconds(450));
    const auto spyro_toy = t.real.portal.Figure(fallen);
    GameWrite(t.game, t.arrived[1], 8, 0x99);
    t.RunFor(milliseconds(3000));
    CHECK(BlockIs(t.real.portal.Figure(next), 8, 0x99));
    CHECK(t.real.portal.Figure(fallen) == spyro_toy);
    CHECK(FilesIn(folder) == 2);
  }

  // Lifted before it was read whole, with a save of the game not yet on it: the save goes into its backup file, if that is
  // the toy as far as it was read. Another file stays as it is, and none is made of a toy known only in part.
  for (const bool refused : {false, true}) {
    for (const int file_is : {0, 1, 2}) {  // the toy's, another state, not there
      const auto folder = dir();
      Table t(folder);
      const FigureData toy = Toy(*spyro, 72);
      t.real.portal.PlaceFigure(0, toy);
      t.RunFor(milliseconds(1000));
      REQUIRE_OR_RETURN(t.arrived.size() == 1);
      const auto file = t.game.Source(t.arrived[0]);
      REQUIRE_OR_RETURN(file && LoadFigureFile(*file) == toy);
      t.real.portal.RemoveFigure(0);
      t.RunFor(milliseconds(200));
      FigureData other = toy;
      other[3 * kBlockSize] ^= 0xFF;
      if (file_is == 1) CHECK(SaveFigureFileAtomic(*file, other));
      if (file_is == 2) CHECK(std::filesystem::remove(*file));

      t.real.latency = milliseconds(140);
      t.real.portal.PlaceFigure(0, toy);
      for (int i = 0; i < 3000 && t.arrived.size() == 1; ++i) t.RunFor(milliseconds(1));
      REQUIRE_OR_RETURN(t.arrived.size() == 2);
      FigureData after = toy;
      for (const int block : {8, 9, 10, 36, 60}) {
        GameWrite(t.game, t.arrived[1], block, uint8_t(0x80 + block));
        std::fill_n(after.begin() + block * int(kBlockSize), kBlockSize, uint8_t(0x80 + block));
      }
      if (refused) t.locked = {"Spyro"};
      t.RunFor(milliseconds(refused ? 1900 : 300));
      CHECK(t.Count() == (refused ? 0u : 1u));
      CHECK(!t.last_toys.empty() && !t.last_toys[0].whole);
      t.real.portal.RemoveFigure(0);
      t.RunFor(milliseconds(500));
      CHECK(t.Count() == 0);
      if (file_is == 0) CHECK(LoadFigureFile(*file) == after);
      if (file_is == 1) CHECK(LoadFigureFile(*file) == other);
      CHECK(FilesIn(folder) == (file_is == 2 ? 0u : 1u));
    }
  }

  // A game that saves only a moment after the fall still gets it onto the toy.
  {
    Table t(dir());
    t.real.portal.PlaceFigure(0, Toy(*spyro, 63));
    t.RunFor(milliseconds(500));
    REQUIRE_OR_RETURN(t.arrived.size() == 1);
    t.locked = {"Spyro"};
    for (int i = 0; i < 1000 && !t.refused_at; ++i) t.RunFor(milliseconds(1));
    CHECK(t.refused_at.has_value());
    t.RunFor(milliseconds(400));
    CHECK(t.Count() == 1);
    Save(t.game, t.arrived[0]);
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 0);
    CHECK(HasSave(t.real.portal.Figure(0)));
  }

  // The menu asks which toys stand there, so their files aren't played a second time: also one held back, and one taken
  // off the game's portal, at every moment of it.
  {
    Table t(dir());
    const FigureData toy = Toy(*spyro, 64);
    const uint32_t uid = RealPortalBridge::UidOf(toy);
    t.locked = {"Spyro"};
    t.real.portal.PlaceFigure(0, toy);
    t.RunFor(milliseconds(1000));
    CHECK(t.bridge->RealUids() == std::vector<uint32_t>{uid});
    CHECK(t.bridge->HoldsBack(uid));
    t.locked.clear();
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 1);
    CHECK(t.bridge->RealUids() == std::vector<uint32_t>{uid});
    CHECK(!t.bridge->HoldsBack(uid));
    t.locked = {"Spyro"};
    for (int i = 0; i < 4000; ++i) {
      t.RunFor(milliseconds(1));
      CHECK(t.bridge->RealUids() == std::vector<uint32_t>{uid});
      CHECK(t.bridge->HoldsBack(uid) == (t.Count() == 0));
    }
    CHECK(t.Count() == 0);
    t.real.portal.RemoveFigure(0);
    t.RunFor(milliseconds(200));
    CHECK(t.bridge->RealUids().empty());
    CHECK(!t.bridge->HoldsBack(uid));
  }

  // The two halves of one locked Swapper put on one after the other, either first: the same message once.
  for (const bool top_first : {false, true}) {
    Table t(dir());
    t.locked = {name_a};
    t.real.portal.PlaceFigure(0, Toy(top_first ? top_a : bottom_a, 65));
    t.RunFor(milliseconds(1000));
    CHECK(t.said.size() == 1);
    t.real.portal.PlaceFigure(1, Toy(top_first ? bottom_a : top_a, 66));
    t.RunFor(milliseconds(3000));
    CHECK(t.said.size() == 1);
    CHECK(t.Count() == 0);
  }

  // An answer from before the run was ended doesn't take the toy off when the next one starts.
  {
    Table t(dir());
    t.real.portal.PlaceFigure(0, Toy(*spyro, 67));
    t.RunFor(milliseconds(1000));
    REQUIRE_OR_RETURN(t.last_toys.size() == 1);
    t.on = t.answers = false;
    t.RunFor(milliseconds(600));
    t.bridge->Answer({{0, t.last_toys[0].placing, ToyAnswer::kOut}});
    t.RunFor(milliseconds(600));
    t.bridge->Answer({{0, t.last_toys[0].placing, ToyAnswer::kOut}});
    t.on = true;
    t.RunFor(milliseconds(5000));
    CHECK(t.Count() == 1);
  }

  // Whose a toy is.
  {
    using enum SwapperHalf;
    const auto at = [](int second) { return std::chrono::steady_clock::time_point(std::chrono::seconds(second)); };
    const FiguresOn nobody{{}, {}, {}, {}};
    const FiguresOn first{{kNone}, {}, {}, {}};
    // A menu is open: its player's, though a toy was let in for them before it opened (and put away since, or still on).
    CHECK(PlayerOfToy(kNone, nobody, {{0, at(5)}}, ToyMenu{0, at(10)}) == 0u);
    CHECK(PlayerOfToy(kNone, first, {{0, at(5)}}, ToyMenu{0, at(10)}) == 0u);
    CHECK(PlayerOfToy(kNone, first, {{0, at(5)}}, ToyMenu{1, at(10)}) == 1u);
    // The second of two toys put on under the open menu is another player's.
    CHECK(PlayerOfToy(kNone, nobody, {{0, at(11)}}, ToyMenu{0, at(10)}) == 1u);
    // No menu: a toy let in counts before the menu knows of it.
    CHECK(PlayerOfToy(kNone, nobody, {{0, at(5)}}, std::nullopt) == 1u);
    CHECK(PlayerOfToy(kNone, nobody, {}, std::nullopt) == 0u);
    // A whole Swapper lacks no half.
    CHECK(PlayerOfToy(kTop, {{kTop, kBottom}, {}}, {}, std::nullopt) == 1u);
    CHECK(PlayerOfToy(kTop, {{kNone}, {kBottom}}, {}, std::nullopt) == 1u);
    // Without a run as it always was: the first player with an opposite half on, else the first with nothing on.
    CHECK(PlayerOfToy(kTop, {{kTop, kBottom}, {}}) == 0u);
    CHECK(InTheWay(kNone, {}).empty());
    CHECK(InTheWay(kNone, {kNone}) == std::vector<size_t>{0});
    CHECK((InTheWay(kNone, {kTop, kBottom}) == std::vector<size_t>{0, 1}));
    CHECK(InTheWay(kTop, {kNone}) == std::vector<size_t>{0});
    CHECK(InTheWay(kTop, {kBottom, kTop}) == std::vector<size_t>{1});
    CHECK(InTheWay(kTop, {kBottom}).empty());
    CHECK(PlayerOfToy(kTop, {{kNone}, {kBottom}}) == 1u);
    CHECK(PlayerOfToy(kTop, {{kTop}, {}}) == 1u);
    CHECK(PlayerOfToy(kNone, {{kTop}, {}}) == 1u);
    CHECK(PlayerOfToy(kNone, {{kNone}, {kNone}}) == std::nullopt);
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

  // One the run locks after all (run_items_locked): out, said once for a placing, in as soon as it is free.
  {
    const SkylanderInfo* item = OfCategory("Items");
    REQUIRE_OR_RETURN(item);
    Table t(dir());
    t.locked_extras = {"Items"};
    t.real.portal.PlaceFigure(0, Toy(*item, 12));
    t.RunFor(milliseconds(3000));
    CHECK(t.Count() == 0);
    CHECK(t.said == std::vector<std::string>{"the item is locked"});
    t.locked_extras.clear();
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 1);
    CHECK(t.said.size() == 1 && t.joined.empty());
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

  // Player 2 asked for the toy: judged for them, not for player 1, whose team is full, and it is one of player 2's team.
  {
    Table t(dir());
    t.team_size = 1;
    t.team = {"Spyro"};
    t.wishes = {{std::string(CharacterName(*gill)), 1}};
    t.real.portal.PlaceFigure(0, Toy(*gill, 16));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 1 && t.said.empty());
    CHECK(t.joined_players == std::vector<uint32_t>{1});
  }
  // It stood there refused as player 1's, then player 2 asks: it comes in, also beside the Skylander player 2 has on. A
  // locked one stays out, whoever asks.
  {
    Table t(dir());
    t.team_size = 1;
    t.team = {"Spyro"};
    t.real.portal.PlaceFigure(0, Toy(*gill, 16));
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 0);
    t.busy = {1};
    t.locked = {std::string(CharacterName(*gill))};
    t.wishes = {{std::string(CharacterName(*gill)), 1}};
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 0);
    t.locked.clear();
    t.RunFor(milliseconds(1000));
    CHECK(t.Count() == 1);
    CHECK(t.joined_players == std::vector<uint32_t>{1});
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
        // The header last, as the games do; without its checksums it takes a moment longer (ToySave::Limits::quiet_wrong).
        GameWrite(t.game, t.arrived[0], 9, 0xCD);
        GameWrite(t.game, t.arrived[0], 8, 0xCE);
        t.RunFor(milliseconds(5000));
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

  // Who counts for a player's team by what stands there.
  {
    using enum SwapperHalf;
    CHECK(!LeadOf({}) && !LeadOf({kTop}) && !LeadOf({kBottom}));
    CHECK(LeadOf({kNone}) == 0u && LeadOf({kTop, kBottom}) == 0u && LeadOf({kBottom, kTop}) == 1u && LeadOf({kTop, kNone}) == 1u);
  }

  // The menu's page "Game mode" with a toy standing there: a step past a run doesn't throw it out, one past the normal
  // game doesn't let a held one in. Only leaving the page does.
  {
    run::ModeValues settings{{"run_soul_gems", "false"}, {"run_nuzlocke", "false"}, {"run_team_size", "0"}, {"run_no_healing", "false"}};
    Table t(dir());
    const auto store = [&](const run::ModePage& page) {
      for (const auto& [name, value] : page.Changes()) {
        for (auto& setting : settings) {
          if (setting.first == name) setting.second = value;
        }
      }
    };
    // The run as the gate knows it: by the settings, as in the menu.
    const auto look = [&] {
      const run::Mode mode = run::ModeOf(settings);
      t.on = mode != run::Mode::kNormal;
      t.locked.clear();
      if (mode == run::Mode::kSoulGems || mode == run::Mode::kNuzlocke) t.locked = {"Chop Chop"};
      t.RunFor(milliseconds(3000));
    };
    t.real.portal.PlaceFigure(0, Toy(*chop, 60));
    look();
    CHECK(t.Count() == 1);
    run::ModePage page(settings);
    for (int i = 0; i < 4; ++i) {
      page.StepMode(true);
      look();
      CHECK(t.Count() == 1 && t.arrived.size() == 1 && t.said.empty());
    }
    store(page);
    CHECK(run::ModeOf(settings) == run::Mode::kNormal);
    page.StepMode(true);
    page.StepMode(true);
    store(page);  // left on the Soul Gem run: now it counts
    look();
    CHECK(t.Count() == 0 && t.said.size() == 1);
    run::ModePage again(settings);
    for (int i = 0; i < 4; ++i) {
      again.StepMode(true);
      look();
      CHECK(t.Count() == 0 && t.arrived.size() == 1);
    }
    for (int i = 0; i < 2; ++i) again.StepMode(true);
    store(again);  // left on the normal game: the toy comes in
    look();
    CHECK(run::ModeOf(settings) == run::Mode::kNormal && t.Count() == 1);
  }

  std::error_code ec;
  std::filesystem::remove_all(root, ec);
  return Finish("toy_gate");
}
