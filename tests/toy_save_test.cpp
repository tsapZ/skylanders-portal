// A game's saves on their way to a real toy (hybrid/toy_save.h, real_portal_bridge.h): cut off at every single block, in
// every way a portal or a hand can do it, the toy must keep one whole save. No portal in here: the toy stands on a second
// SoftwarePortal. The saves are made with the games' own checksums and in the order the games write them.

#include <algorithm>
#include <array>
#include <chrono>
#include <cstdio>
#include <deque>
#include <filesystem>
#include <functional>
#include <initializer_list>
#include <memory>
#include <optional>
#include <string>
#include <utility>
#include <vector>

#include "portal/figure_crypto.h"
#include "portal/figure_file.h"
#include "portal/hybrid/real_portal_bridge.h"
#include "portal/hybrid/toy_save.h"
#include "portal/save_area.h"
#include "portal/software/software_portal.h"
#include "test_util.h"

using namespace skylanders::portal;
using namespace std::chrono_literals;

namespace {

std::chrono::steady_clock::time_point g_now{std::chrono::hours(1)};

// --- A game's saves ---------------------------------------------------------------------------------------------------

// Spyro's Adventure writes the main pair only, later games the extra pair too; a trap's or a crystal's area is the half.
// kStrange: areas with checksums nobody knows. kFewVillains: a trap with nothing behind its first records (one or two
// villains), where a Skylander's checksum over the first blocks and zeros fits as well.
enum class Kind { kMainOnly, kWithExtra, kTrap, kCrystal, kStrange, kFewVillains };
constexpr Kind kKinds[] = {Kind::kMainOnly, Kind::kWithExtra, Kind::kTrap, Kind::kCrystal, Kind::kStrange, Kind::kFewVillains};
// Which layout it is follows from the toy's id.
FigureData Blank(Kind kind, std::array<uint8_t, 4> uid = {0x11, 0x22, 0x33, 0x44}) {
  const bool trap = kind == Kind::kTrap || kind == Kind::kFewVillains;
  return CreateBlankFigure(trap ? 213 : kind == Kind::kCrystal ? 684 : 30, trap ? 0x3004 : 0, uid);
}
// Imaginators' Senseis and creation crystals: with a signature.
bool Signed(Kind kind) { return kind == Kind::kWithExtra || kind == Kind::kCrystal; }
bool Halves(Kind kind) { return kind != Kind::kMainOnly && kind != Kind::kWithExtra; }

struct Written {
  int block;
  FigureBlock bytes;
};
using Save = std::vector<Written>;  // in the order the game writes it

std::vector<int> DataBlocks(int first, size_t count) {
  std::vector<int> out;
  for (int b = first; out.size() < count; ++b) {
    if (b % 4 != 3) out.push_back(b);
  }
  return out;
}

void Put16(std::vector<uint8_t>& p, size_t at, uint16_t v) {
  p[at] = uint8_t(v);
  p[at + 1] = uint8_t(v >> 8);
}

// Encrypts an area: its first block is the header.
void Encrypted(const FigureData& toy, const std::vector<int>& blocks, const std::vector<uint8_t>& plain, Save& body,
               Save& header) {
  for (size_t i = 0; i < blocks.size(); ++i) {
    FigureBlock b{};
    std::copy_n(plain.begin() + i * kBlockSize, kBlockSize, b.begin());
    const auto enc = EncryptFigureBlock(toy, uint8_t(blocks[i]), b);
    CHECK(enc);
    if (enc) (i == 0 ? header : body).push_back({blocks[i], *enc});
  }
}

// The writes of one save into these areas with these numbers; `seed` makes the content.
Save MakeSave(const FigureData& toy, Kind kind, int main_half, uint8_t main_number, int extra_half, uint8_t extra_number,
              uint8_t seed) {
  Save body, main_header, extra_header;
  const auto fill = [&](std::vector<uint8_t>& p) {
    for (size_t i = 0; i < p.size(); ++i) p[i] = uint8_t(seed * 31 + i * 7 + 1);
  };
  {
    const size_t count = !Halves(kind) ? 7 : kind == Kind::kCrystal ? 20 : 21;
    const auto blocks = DataBlocks(kMainAreas[main_half].first, count);
    std::vector<uint8_t> p(count * kBlockSize);
    fill(p);
    if (kind == Kind::kFewVillains) std::fill(p.begin() + 0x70, p.end(), uint8_t(0));
    p[0x09] = main_number;
    std::vector<uint8_t> rest(p.begin() + 0x40, p.end());
    rest.resize(kind == Kind::kCrystal ? 0x100 : 0x110);
    Put16(p, 0x0A, FigureCrc16(rest.data(), rest.size()));
    Put16(p, 0x0C, FigureCrc16(p.data() + 0x10, 0x30));
    p[0x0E] = 0x05;
    p[0x0F] = 0x00;
    Put16(p, 0x0E, uint16_t(FigureCrc16(p.data(), 0x10) ^ (kind == Kind::kStrange ? 0x5A5A : 0)));
    Encrypted(toy, blocks, p, body, main_header);
  }
  if (kind == Kind::kWithExtra) {
    const auto blocks = DataBlocks(kExtraAreas[extra_half].first, 4);
    std::vector<uint8_t> p(blocks.size() * kBlockSize);
    fill(p);
    p[0x02] = extra_number;
    p[0x00] = 0x06;
    p[0x01] = 0x01;
    Put16(p, 0x00, FigureCrc16(p.data(), p.size()));
    Encrypted(toy, blocks, p, body, extra_header);
  }
  Save out = body;
  out.insert(out.end(), extra_header.begin(), extra_header.end());
  out.insert(out.end(), main_header.begin(), main_header.end());
  return out;
}

void Apply(FigureData& figure, const Save& save) {
  for (const Written& w : save) std::copy(w.bytes.begin(), w.bytes.end(), figure.begin() + size_t(w.block) * kBlockSize);
}

// Something in the four blocks of an Imaginators toy's signature.
void Sign(FigureData& figure) {
  for (const int block : kSignatureBlocks) {
    for (size_t i = 0; i < kBlockSize; ++i) figure[size_t(block) * kBlockSize + i] = uint8_t(block * 5 + i * 3 + 1);
  }
}

// A figure with two saves on it, and the game playing with it: each save goes into the older areas. The pairs are not in
// step (the newer main area and the newer extra one lie in different halves), and the numbers go over their end.
struct Player {
  explicit Player(Kind k, std::array<uint8_t, 4> uid = {0x11, 0x22, 0x33, 0x44}) : kind(k) {
    figure = Blank(kind, uid);
    if (Signed(kind)) Sign(figure);
    NextSave();
    NextSave();
  }
  // A toy saved to only once: its other half is empty.
  static Player SavedOnce(Kind k) {
    Player game(k);
    game.figure = Blank(k);
    game.had.clear();
    game.main_half = game.seed = 0;
    game.extra_half = 1;
    game.main_number = 1;
    game.extra_number = 1;
    game.NextSave();
    return game;
  }
  Save NextSave() {
    const Save save = MakeSave(figure, kind, main_half, main_number, extra_half, extra_number, ++seed);
    Apply(figure, save);
    had.push_back(figure);
    main_half ^= 1;
    extra_half ^= 1;
    ++main_number;
    ++extra_number;
    return save;
  }
  Kind kind;
  FigureData figure{};                // as the game has it
  std::vector<FigureData> had;        // and after each save
  int main_half = 0, extra_half = 1;  // the next save's
  uint8_t main_number = 253, extra_number = 20, seed = 0;
};

// The blocks that aren't the same on two figures: only those are ever written.
int Differing(const FigureData& a, const FigureData& b) {
  int n = 0;
  for (size_t at = 0; at < a.size(); at += kBlockSize) n += !std::equal(a.begin() + at, a.begin() + at + kBlockSize, b.begin() + at);
  return n;
}
// The blocks written for the next saves.
int Blocks(Player game, int saves = 1) {
  int n = 0;
  for (int i = 0; i < saves; ++i) {
    const FigureData before = game.figure;
    game.NextSave();
    n += Differing(before, game.figure);
  }
  return n;
}

const SaveArea* AreaOf(int block, Kind kind) {
  for (int half = 0; half < 2; ++half) {
    if (Halves(kind) && kHalves[half].Has(block)) return &kHalves[half];
    if (!Halves(kind) && kMainAreas[half].Has(block)) return &kMainAreas[half];
    if (!Halves(kind) && kExtraAreas[half].Has(block)) return &kExtraAreas[half];
  }
  return nullptr;
}

bool SameArea(const FigureData& a, const FigureData& b, const SaveArea& area) {
  for (int block = area.first; block <= area.last; ++block) {
    const auto at = size_t(block) * kBlockSize;
    if (area.Has(block) && !std::equal(a.begin() + at, a.begin() + at + kBlockSize, b.begin() + at)) return false;
  }
  return true;
}

// Whether a console would find a save on `after` that is at least as new as the newest on `before`, in every pair. For
// areas nobody can check: one half is as before or as the game once had it.
bool KeepsASave(const FigureData& before, const FigureData& after, const Player& game) {
  if (game.kind == Kind::kStrange) {
    return std::any_of(std::begin(kHalves), std::end(kHalves), [&](const SaveArea& half) {
      return SameArea(before, after, half) ||
             std::any_of(game.had.begin(), game.had.end(), [&](const FigureData& f) { return SameArea(f, after, half); });
    });
  }
  const auto newest = [](const FigureData& d, const SaveArea* pair) -> std::optional<uint8_t> {
    const SaveAreas areas = ReadSaveAreas(d);
    const auto a = areas.Number(pair[0]), b = areas.Number(pair[1]);
    if (a && b) return OlderSaveNumber(*a, *b) ? b : a;
    return a ? a : b;
  };
  const auto keeps = [&](const SaveArea* pair) {
    const auto was = newest(before, pair), is = newest(after, pair);
    return was && is && (*is == *was || OlderSaveNumber(*was, *is));
  };
  if (Halves(game.kind)) return keeps(kHalves);
  return keeps(kMainAreas) && (game.kind != Kind::kWithExtra || keeps(kExtraAreas));
}

// --- The toy's portal --------------------------------------------------------------------------------------------------

enum class Fault {
  kRefused,       // answered without the written flag, nothing written
  kSilent,        // no answer, nothing written
  kNotWritten,    // answered as written, but it isn't
  kWrong,         // answered as written, other bytes on the toy
  kUnreadable,    // written, but it can't be read back
  kLiftedBefore,  // lifted as the write comes
  kLiftedTorn,    // lifted while it is written: anything may be in the block
  kLiftedAfter,   // written, lifted before it is read back
  kNoFlag,        // written, answered without the flag: no fault at all
  kLostAnswer,    // written, the answer is lost: none either
};
constexpr Fault kFaults[] = {Fault::kRefused,      Fault::kSilent,     Fault::kNotWritten,  Fault::kWrong,  Fault::kUnreadable,
                             Fault::kLiftedBefore, Fault::kLiftedTorn, Fault::kLiftedAfter, Fault::kNoFlag, Fault::kLostAnswer};
bool Lifts(Fault f) { return f == Fault::kLiftedBefore || f == Fault::kLiftedTorn || f == Fault::kLiftedAfter; }
bool Harmless(Fault f) { return f == Fault::kNoFlag || f == Fault::kLostAnswer; }

// Another toy lies there from one moment to the next. What the portal says about it: nothing, "added" without a "removed"
// before, or nothing because the PC was busy for a moment, the portal lost its power, or the PC slept.
enum class Notice { kNone, kBusy, kAdded, kPowerLost, kSlept };
bool Seen(Notice n) { return n > Notice::kBusy; }
constexpr Notice kNotices[] = {Notice::kNone, Notice::kBusy, Notice::kAdded, Notice::kPowerLost, Notice::kSlept};

class Faulty final : public PortalDevice {
 public:
  void Write(const Report& report) override {
    if (dead && report[0] != 'R') return;
    dead = false;
    const int slot = report[1] & 0x0F, block = report[2];
    if (report[0] == 'W' || report[0] == 'Q') answers_at = g_now + latency;
    if (report[0] == 'V') light_at = g_now;
    if (report[0] == 'W') {
      if (light_at && !after_light) after_light = g_now - *light_at;
      CHECK(block > 1 && block < int(kBlockCount) && block % 4 != 3);
      CHECK(!InSignature(Toy(slot), block));
      CHECK(!unread || *unread == block);  // every block is read back before another one is written
      unread = block;
      writes.push_back(block);
      if (int(writes.size()) - 1 == bad_from) {
        bad_block = block;
        bad_slot = slot;
      }
      if (block == bad_block && slot == bad_slot) return Break(report);
      if (swap && !swap_after_read && int(writes.size()) - 1 == swap_at) {
        portal.Write(report);
        return Swap();
      }
    } else if (report[0] == 'Q') {
      if (swap && swap_after_read && int(writes.size()) - 1 == swap_at && block == writes.back()) {
        portal.Write(report);
        return Swap();
      }
      if (unread == block) unread.reset();
      if (block == bad_block && slot == bad_slot && fault == Fault::kUnreadable) return Answer(0x51, slot, block);
    }
    portal.Write(report);
  }
  Report Read() override {
    if (dead || g_now < answers_at) return Report{};
    Report r{};
    if (answers.empty()) {
      r = portal.Read();
    } else {
      r = answers.front();
      answers.pop_front();
    }
    if (r[0] == 0x51 && r[2] == misread_block && misreads > 0) {
      --misreads;
      r[3 + 5] ^= 0x10;
    }
    // The new toy's "added" got lost.
    if (swapped && notice != Notice::kAdded && r[0] == 0x53 && (r[1] & 0x03) == 0x03) r[1] ^= 0x02;
    return r;
  }
  void Swap() {
    lifted = *portal.Figure(0);
    const FigureData other = swap(lifted);
    swap = nullptr;
    swapped = true;
    // What the portal still had to say about the old one.
    for (Report r = portal.Read(); r[0] != 0x53; r = portal.Read()) answers.push_back(r);
    portal.RemoveFigure(0);
    portal.PlaceFigure(0, other);
    after_swap = other;
    writes_at_swap = writes.size();
    unread.reset();
    if (notice == Notice::kSlept) g_now += 5s;
    if (notice == Notice::kBusy) g_now += 700ms;
    if (notice == Notice::kPowerLost) {
      dead = true;
      answers.clear();
    }
  }
  FigureData Toy(int slot = 0) const { return portal.Figure(slot).value_or(lifted); }
  void Mend() { bad_from = bad_block = -1; }

  SoftwarePortal portal;
  Fault fault = Fault::kNoFlag;
  int bad_from = -1;  // the write (counted from 0) whose block is bad from then on
  int bad_block = -1, bad_slot = 0;
  // After write `swap_at` (from 0), or after its read back, the toy is changed for what `swap` makes of it.
  std::function<FigureData(const FigureData&)> swap;
  int swap_at = -1;
  bool swap_after_read = false, swapped = false, dead = false;
  Notice notice = Notice::kNone;
  int misread_block = -1, misreads = 0;  // so many reads of it come back with a wrong bit
  std::chrono::milliseconds latency{0};  // before the answer to a read or a write
  std::chrono::steady_clock::time_point answers_at{};
  std::optional<std::chrono::steady_clock::time_point> light_at;      // the last 'V'
  std::optional<std::chrono::steady_clock::duration> after_light;     // from it to the next write to a toy
  FigureData after_swap{};
  size_t writes_at_swap = 0;
  std::vector<int> writes;
  std::optional<int> unread;
  FigureData lifted{};
  std::deque<Report> answers;

 private:
  void Answer(uint8_t cmd, int slot, int block) {
    Report r{};
    r[0] = cmd;
    r[1] = uint8_t(slot);
    r[2] = uint8_t(block);
    answers.push_back(r);
  }
  // Onto the toy, without an answer.
  void Put(Report report, bool wrong) {
    if (wrong) report[3 + 7] ^= 0xA5;
    portal.Write(report);
    for (Report r = portal.Read(); r[0] != 0x57; r = portal.Read()) answers.push_back(r);
  }
  void Lift(int slot) {
    lifted = *portal.Figure(slot);
    portal.RemoveFigure(slot);
    unread.reset();
  }
  void Break(const Report& report) {
    const int slot = report[1] & 0x0F, block = report[2];
    switch (fault) {
      case Fault::kRefused:
        return Answer(0x57, slot, block);
      case Fault::kSilent:
        return;
      case Fault::kNotWritten:
        return Answer(0x57, slot | 0x10, block);
      case Fault::kWrong:
        Put(report, true);
        return Answer(0x57, slot | 0x10, block);
      case Fault::kUnreadable:
        return portal.Write(report);
      case Fault::kLiftedBefore:
        return Lift(slot);
      case Fault::kLiftedTorn:
        Put(report, true);
        return Lift(slot);
      case Fault::kLiftedAfter:
        Put(report, false);
        return Lift(slot);
      case Fault::kNoFlag:
        Put(report, false);
        return Answer(0x57, slot, block);
      case Fault::kLostAnswer:
        return Put(report, false);
    }
  }
};

// --- The whole chain ---------------------------------------------------------------------------------------------------

struct Chain {
  explicit Chain(const std::filesystem::path& dir) {
    RealPortalBridge::Options options;
    options.backup_dir = dir;
    options.now = [] { return g_now; };
    options.on_save = [this](const std::string&, bool saved) {
      told.push_back(saved);
      told_too_early = told_too_early || waited_for;
    };
    options.on_arrived = [this](int) {
      ++arrived;
      told_too_early = told_too_early || waited_for;
    };
    options.gate_on = [this] { return rules; };
    options.on_toys = [this](const std::vector<RealToy>& toys) {
      told_too_early = told_too_early || waited_for;
      std::vector<ToyVerdict> verdicts;
      for (const RealToy& toy : toys) {
        if (toy.ready) verdicts.push_back({toy.real_slot, toy.placing, refused ? ToyAnswer::kOut : ToyAnswer::kIn});
      }
      bridge->Answer(verdicts);
    };
    bridge = std::make_unique<RealPortalBridge>(&emulated, options);
    emulated.SetWriteCallback(
        [this](int slot, const WrittenFigure& data, const std::optional<std::filesystem::path>& source) {
          bridge->OnEmulatedWrite(slot, data);
          if (source) last_source = *source;
        });
  }
  // As the game's callback, but once at the end instead of at each write: the test is about the toy.
  void SaveFile() {
    const auto figure = emulated.Figure(CopySlot());
    if (figure && !last_source.empty()) CHECK(SaveFigureFileAtomic(last_source, *figure));
  }
  void Run(std::chrono::milliseconds time) {
    // Coarse while nothing is on the way: there are many cuts below.
    const auto step = real.latency > 0ms ? 5ms : 1ms;
    for (const auto end = g_now + time; g_now < end; g_now += bridge->Busy() ? step : 40ms) {
      for (int i = 0; i < 3; ++i) {
        bridge->Step(&real);
        if (!bridge->Busy()) break;
      }
    }
  }
  bool InGame() const {
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      if (emulated.HasFigure(slot)) return true;
    }
    return false;
  }
  int CopySlot() const {
    for (int slot = kMaxFigures - 1; slot >= 0; --slot) {
      if (emulated.HasFigure(slot)) return slot;
    }
    return 0;
  }
  void PutOn(const FigureData& toy) {
    real.portal.PlaceFigure(0, toy);
    Run(200ms);
  }
  void GameWrites(int slot, const Save& save) {
    for (const Written& w : save) {
      Report r{};
      r[0] = 'W';
      r[1] = uint8_t(slot);
      r[2] = uint8_t(w.block);
      std::copy(w.bytes.begin(), w.bytes.end(), r.begin() + 3);
      emulated.Write(r);
    }
  }
  void GameSaves(const Save& save) { GameWrites(CopySlot(), save); }

  // On the heap: main has so many chains that its stack would run out.
  std::unique_ptr<SoftwarePortal> emulated_store = std::make_unique<SoftwarePortal>();
  std::unique_ptr<Faulty> real_store = std::make_unique<Faulty>();
  SoftwarePortal& emulated = *emulated_store;
  Faulty& real = *real_store;
  std::unique_ptr<RealPortalBridge> bridge;
  std::vector<bool> told;
  int arrived = 0;
  bool waited_for = false;      // the window's thread waits for Close
  bool told_too_early = false;  // something was told meanwhile
  std::filesystem::path last_source;
  bool rules = false, refused = false;  // a run is on, and its rules keep the toy out
};

std::filesystem::path g_dir;
std::filesystem::path NewDir() {
  static int n = 0;
  const auto dir = g_dir / std::to_string(++n);
  std::filesystem::create_directories(dir);
  return dir;
}

int UnsavedIn(const std::filesystem::path& dir) {
  int n = 0;
  for (const auto& e : std::filesystem::directory_iterator(dir)) n += e.path().extension() == ".unsaved";
  return n;
}

// Saves cut off at write `at`: one, or two waiting together (both areas of each pair).
void Cut(Kind kind, Fault fault, int at, int saves, const Player* start = nullptr) {
  const auto check = [&](bool ok, const char* text) {
    if (!ok) {
      std::fprintf(stderr, "kind %d, fault %d, write %d, %d saves: %s\n", int(kind), int(fault), at, saves, text);
    }
    CHECK(ok);
  };
  const auto dir = NewDir();
  Player game = start ? *start : Player(kind);
  Chain chain(dir);
  chain.PutOn(game.figure);
  const FigureData before = game.figure;
  check(chain.emulated.Figure(chain.CopySlot()) == before, "the copy is the toy");
  chain.real.fault = fault;
  chain.real.bad_from = at;
  for (int i = 0; i < saves; ++i) chain.GameSaves(game.NextSave());
  chain.Run(3000ms);
  check(int(chain.real.writes.size()) > at, "the cut was reached");
  check(KeepsASave(before, chain.real.Toy(), game), "the toy keeps a whole save");
  if (Harmless(fault)) {
    check(chain.real.Toy() == game.figure, "the save is on the toy");
    std::vector<int> once = chain.real.writes;
    std::sort(once.begin(), once.end());
    check(std::adjacent_find(once.begin(), once.end()) == once.end(), "no block is written twice");
    check(chain.told.empty(), "nothing to tell");
    check(UnsavedIn(dir) == 0, "nothing is kept");
    return;
  }
  check(chain.told == std::vector<bool>{false}, "the player is told once");
  check(UnsavedIn(dir) == 1, "what is missing is kept");
  if (Lifts(fault)) {
    // Put on again as it was left: the game gets the figure with its last save, and the toy too.
    chain.real.Mend();
    chain.PutOn(chain.real.lifted);
    check(chain.emulated.Figure(chain.CopySlot()) == game.figure, "the game gets the finished save");
    chain.Run(2000ms);
    check(chain.real.Toy() == game.figure, "the save is finished after all");
    check(chain.told == std::vector<bool>{false, true}, "the player is told that it is saved");
    check(UnsavedIn(dir) == 0, "nothing is kept any more");
    return;
  }
  // The block stays bad through every round: nothing else is written meanwhile, so no header and no other area.
  chain.Run(20000ms);
  const int bad = chain.real.writes[size_t(at)];
  const SaveArea* area = AreaOf(bad, kind);
  check(area != nullptr, "it is in an area");
  check(std::all_of(chain.real.writes.begin() + at, chain.real.writes.end(), [&](int b) { return b == bad; }),
        "nothing else is written after a block that won't take");
  check(KeepsASave(before, chain.real.Toy(), game), "the toy still keeps a whole save");
  const size_t count = chain.real.writes.size();
  check(count - size_t(at) == (fault == Fault::kUnreadable ? 1u : 20u), "five tries in each of four rounds");
  chain.Run(15000ms);
  check(chain.real.writes.size() == count, "then the toy is left alone");
  // The game's next save starts with the same area again.
  chain.GameSaves(game.NextSave());
  chain.Run(2000ms);
  check(std::all_of(chain.real.writes.begin() + std::ptrdiff_t(count), chain.real.writes.end(), [&](int b) { return area->Has(b); }),
        "the same area again");
  check(chain.real.writes.size() > count || fault == Fault::kUnreadable, "the game's next save tries again");
  check(KeepsASave(before, chain.real.Toy(), game), "the toy keeps a whole save after the next one too");
  chain.real.Mend();
  chain.Run(8000ms);
  check(chain.real.Toy() == game.figure, "every save arrives in the end");
  check(!chain.told.empty() && chain.told.back(), "the player is told that it is saved");
  check(UnsavedIn(dir) == 0, "nothing is kept in the end");
}

// The toy played with on a console: a save into the areas that aren't whole or are older.
FigureData PlayedElsewhere(const FigureData& toy, Kind kind) {
  const SaveAreas areas = ReadSaveAreas(toy);
  const auto next = [](const std::optional<uint8_t>* numbers, int& half, uint8_t& number) {
    const auto a = numbers[0], b = numbers[1];
    half = !a ? 0 : !b ? 1 : OlderSaveNumber(*a, *b) ? 0 : 1;
    number = uint8_t((half ? a : b).value_or(0) + 1);
  };
  int main_half = 0, extra_half = 0;
  uint8_t main_number = 0, extra_number = 0;
  next(areas.main, main_half, main_number);
  next(areas.extra, extra_half, extra_number);
  FigureData out = toy;
  Apply(out, MakeSave(toy, kind, main_half, main_number, extra_half, extra_number, 99));
  return out;
}

// In the middle of a save another toy lies in the place of the first one (`what` 0), or the first one after a console played
// with it (1), or the first one as it was (2).
void Swapped(Kind kind, Kind other_kind, Notice notice, int at, bool after_read, int what) {
  const auto check = [&](bool ok, const char* text) {
    if (!ok) {
      std::fprintf(stderr, "kind %d, then %d, notice %d, write %d%s, what %d: %s\n", int(kind), int(other_kind), int(notice), at,
                   after_read ? " read back" : "", what, text);
    }
    CHECK(ok);
  };
  Player game(kind);
  const Player other(other_kind, {0x55, 0x66, 0x77, 0x88});
  Chain chain(NewDir());
  chain.PutOn(game.figure);
  chain.real.notice = notice;
  chain.real.swap_at = at;
  chain.real.swap_after_read = after_read;
  chain.real.swap = [&](const FigureData& now) {
    return what == 0 ? other.figure : what == 1 ? PlayedElsewhere(now, kind) : now;
  };
  chain.GameSaves(game.NextSave());
  chain.Run(3000ms);
  if (notice == Notice::kSlept) chain.Run(3000ms);
  const FigureData was = chain.real.after_swap, toy = chain.real.Toy();
  check(chain.real.swapped, "the toy was changed");
  if (what == 2) {
    check(toy == game.figure, "the same toy gets its save");
    check(chain.told.empty(), "and nobody hears of it");
    return;
  }
  // The save was on it and read back: nothing to miss. A portal without power has lost that answer too (its power went first).
  const bool done = chain.real.lifted == game.figure && after_read && notice != Notice::kPowerLost;
  if (Seen(notice)) {
    check(chain.real.writes.size() == chain.real.writes_at_swap, "nothing is written any more");
    check(toy == was, "the toy that lies there now stays as it is");
    check(chain.emulated.Figure(chain.CopySlot()) == toy, "and the game gets that one");
    check(chain.told == (done ? std::vector<bool>{} : std::vector<bool>{false}), "the player hears of a save that is missing");
  } else {
    if (notice == Notice::kBusy) check(chain.real.writes.size() == chain.real.writes_at_swap, "nothing is written to it");
    // Nothing at all said so. One area's body may be spoilt, but no header, so the toy keeps a save.
    for (const int block : {0, 1, 8, 36}) check(SameArea(toy, was, SaveArea{block, block, block}), "no header is touched");
    check(SameArea(toy, was, kHalves[0]) || SameArea(toy, was, kHalves[1]), "one half is as before");
  }
  for (const int block : kSignatureBlocks) {
    if (IsSigned(was)) check(SameArea(toy, was, SaveArea{block, block, block}), "no signature is touched");
  }
  // The first toy again, as it was when it went: its save is finished. Not if blocks meant for it went to the other one.
  if (what != 0 || (notice == Notice::kNone && after_read)) return;
  chain.real.portal.RemoveFigure(0);
  chain.Run(300ms);
  chain.PutOn(chain.real.lifted);
  chain.Run(2000ms);
  check(chain.real.Toy() == game.figure, "the first toy gets its save later");
}

// The rules take a toy off while a block was written (`at`) and never read back, and let it in again. `back`: the game wrote
// the old bytes again meanwhile, so what it wants looks like what the bridge last knew of the toy. `no_file`: the file of
// what it goes without is gone. `front`: the block lies before the save areas.
void InDoubt(Kind kind, int at, bool back, bool no_file, bool front) {
  const auto check = [&](bool ok, const char* text) {
    if (!ok) {
      std::fprintf(stderr, "kind %d, write %d%s%s%s never read back: %s\n", int(kind), at, back ? ", back" : "",
                   no_file ? ", no file" : "", front ? ", front" : "", text);
    }
    CHECK(ok);
  };
  const auto dir = NewDir();
  Player game(kind);
  Chain chain(dir);
  chain.rules = true;
  chain.PutOn(game.figure);
  const FigureData before = game.figure;
  check(chain.InGame() && chain.emulated.Figure(chain.CopySlot()) == before, "the game has the toy");
  chain.real.fault = Fault::kUnreadable;
  chain.real.bad_from = at;
  Save save;
  if (front) {
    FigureBlock bytes{};
    bytes.fill(0x42);
    save.push_back({5, bytes});
    Apply(game.figure, save);
  } else {
    save = game.NextSave();
  }
  chain.GameSaves(save);
  chain.Run(3000ms);
  if (back) {
    for (Written& w : save) std::copy_n(before.begin() + size_t(w.block) * kBlockSize, kBlockSize, w.bytes.begin());
    chain.GameSaves(save);
    chain.Run(1000ms);
  }
  const FigureData wanted = back ? before : game.figure;
  chain.refused = true;
  chain.Run(60000ms);
  check(!chain.InGame(), "the rules keep it out");
  check(chain.real.Toy() != before, "something of the save is on the toy");
  check(UnsavedIn(dir) == 1, "what is missing is kept");
  if (no_file) {
    std::vector<std::filesystem::path> files;
    for (const auto& e : std::filesystem::directory_iterator(dir)) {
      if (e.path().extension() == ".unsaved") files.push_back(e.path());
    }
    for (const auto& file : files) CHECK(std::filesystem::remove(file));
  }
  chain.real.Mend();
  const FigureData toy = chain.real.Toy();
  chain.refused = false;
  chain.Run(5000ms);
  check(chain.InGame(), "it is let in again");
  const auto copy = chain.emulated.Figure(chain.CopySlot());
  if (no_file) {
    check(copy == toy, "the game gets the toy as it is, not as it was");
    check(chain.real.Toy() == toy, "and nothing is written to it");
    return;
  }
  check(copy == wanted, "the game gets it as it left it");
  check(chain.real.Toy() == wanted, "the toy gets the rest");
  check(UnsavedIn(dir) == 0, "nothing is kept any more");
  check(!chain.told.empty() && chain.told.back(), "the player is told that it is saved");
}

// The rules take a toy off `wait` into two saves on a slow portal, and let it in again after `back`: before it is off, while
// the saves still go onto it, or long after.
void OffAndIn(Kind kind, std::chrono::milliseconds wait, std::chrono::milliseconds back) {
  const auto check = [&](bool ok, const char* text) {
    if (!ok) {
      std::fprintf(stderr, "kind %d, refused after %d ms for %d ms: %s\n", int(kind), int(wait.count()), int(back.count()), text);
    }
    CHECK(ok);
  };
  const auto dir = NewDir();
  Player game(kind);
  Chain chain(dir);
  chain.rules = true;
  chain.PutOn(game.figure);
  const FigureData before = game.figure;
  chain.real.latency = 100ms;
  for (int i = 0; i < 2; ++i) chain.GameSaves(game.NextSave());
  bool whole = true;
  const auto run = [&](std::chrono::milliseconds time) {
    for (const auto end = g_now + time; g_now < end;) {
      chain.Run(50ms);
      whole = whole && KeepsASave(before, chain.real.Toy(), game);
    }
  };
  run(wait);
  chain.refused = true;
  run(back);
  if (back >= 20000ms) check(!chain.InGame() && chain.real.Toy() == game.figure, "off, with both saves on it");
  chain.refused = false;
  run(25000ms);
  check(whole, "a whole save at any moment");
  check(chain.InGame() && chain.emulated.Figure(chain.CopySlot()) == game.figure, "the game has it as it left it");
  check(chain.real.Toy() == game.figure, "both saves are on the toy");
  check(chain.told.empty(), "nothing to tell");
  check(UnsavedIn(dir) == 0, "nothing is kept");
  // And it is played on.
  chain.real.latency = 0ms;
  chain.GameSaves(game.NextSave());
  chain.Run(2000ms);
  check(chain.real.Toy() == game.figure, "the next save arrives too");
}

// Lifted at write `at` of two saves while the rules take it off (true: it was off the game's portal already), put back while
// they still keep it out, then let in. Among the writes are the headers: lifted just before one, or before it is read back.
bool LiftedWhileOut(Kind kind, Fault fault, int at) {
  const auto check = [&](bool ok, const char* text) {
    if (!ok) std::fprintf(stderr, "kind %d, fault %d, lifted at write %d while out: %s\n", int(kind), int(fault), at, text);
    CHECK(ok);
  };
  const auto dir = NewDir();
  Player game(kind);
  Chain chain(dir);
  chain.rules = true;
  chain.PutOn(game.figure);
  const FigureData before = game.figure;
  chain.real.latency = 100ms;
  chain.real.fault = fault;
  chain.real.bad_from = at;
  chain.refused = true;
  for (int i = 0; i < 2; ++i) chain.GameSaves(game.NextSave());
  for (int i = 0; i < 600 && chain.real.portal.HasFigure(0); ++i) chain.Run(50ms);
  const bool out = !chain.InGame();
  check(!chain.real.portal.HasFigure(0), "it was lifted");
  const FigureData toy = chain.real.lifted;
  check(KeepsASave(before, toy, game), "it has a whole save");
  chain.real.Mend();
  chain.real.latency = 0ms;
  chain.Run(1000ms);
  check(!chain.InGame(), "the game doesn't have it");
  check(chain.told == std::vector<bool>{false}, "the player is told once");
  check(UnsavedIn(dir) == 1, "what is missing is kept");
  chain.PutOn(toy);
  chain.Run(3000ms);
  check(!chain.InGame() && chain.real.Toy() == toy, "kept out, nothing is written to it");
  chain.refused = false;
  chain.Run(5000ms);
  check(chain.InGame() && chain.emulated.Figure(chain.CopySlot()) == game.figure, "the game gets the finished saves");
  check(chain.real.Toy() == game.figure, "and the toy too");
  check(chain.told == std::vector<bool>{false, true}, "the player is told that it is saved");
  check(UnsavedIn(dir) == 0, "nothing is kept any more");
  return out;
}

}  // namespace

int main() {
  g_dir = std::filesystem::temp_directory_path() /
          ("skylanders_toy_save_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

  // The areas as read: whole ones have their number, a changed byte in any block breaks its own.
  CHECK(OlderSaveNumber(254, 255) && OlderSaveNumber(255, 0) && !OlderSaveNumber(0, 255) && !OlderSaveNumber(7, 7));
  CHECK(ReadSaveAreas(CreateBlankFigure(30, 0, {1, 2, 3, 4})).layout == SaveLayout::kUnknown);
  for (const Kind kind : kKinds) {
    Player game(kind);
    const SaveLayout layout = ReadSaveAreas(game.figure).layout;
    if (kind == Kind::kStrange) {
      CHECK(layout == SaveLayout::kUnknown);
      continue;
    }
    CHECK(layout == (Halves(kind) ? SaveLayout::kWhole : SaveLayout::kSplit));
    const SaveArea* main = Halves(kind) ? kHalves : kMainAreas;
    CHECK(ReadSaveAreas(game.figure).Number(main[0]) == 253);
    CHECK(ReadSaveAreas(game.figure).Number(main[1]) == 254);
    if (kind == Kind::kWithExtra) CHECK(ReadSaveAreas(game.figure).Number(kExtraAreas[0]) == 21);
    for (const Written& w : game.NextSave()) {
      const SaveArea* area = AreaOf(w.block, kind);
      REQUIRE_OR_RETURN(area);
      CHECK(ReadSaveAreas(game.figure).Number(*area));
      FigureData broken = game.figure;
      broken[size_t(w.block) * kBlockSize + 3] ^= 0x01;
      CHECK(!ReadSaveAreas(broken).Number(*area));
    }
  }

  // Cut at every write of one save, and of two together, in every way.
  int cuts = 0;
  for (const Kind kind : kKinds) {
    const int blocks = Blocks(Player(kind));
    for (const Fault fault : kFaults) {
      for (int at = 0; at < blocks; ++at, ++cuts) Cut(kind, fault, at, 1);
      // With a second save waiting: one fault of each sort, there are many cuts.
      if (fault != Fault::kSilent && fault != Fault::kWrong && fault != Fault::kUnreadable && fault != Fault::kLiftedTorn) continue;
      for (int at = 0; at < Blocks(Player(kind), 2); ++at, ++cuts) Cut(kind, fault, at, 2);
    }
  }
  // A new trap's second save, its other half still empty, and a third villain moving in: the blocks behind the first
  // records differ on the toy for the first time.
  for (const bool third : {false, true}) {
    Player game = third ? Player(Kind::kFewVillains) : Player::SavedOnce(Kind::kFewVillains);
    if (third) game.kind = Kind::kTrap;  // from now on it writes the whole half
    const int blocks = Blocks(game);
    for (const Fault fault : kFaults) {
      for (int at = 0; at < blocks; ++at, ++cuts) Cut(game.kind, fault, at, 1, &game);
      if (fault != Fault::kLiftedBefore && fault != Fault::kLiftedTorn && fault != Fault::kUnreadable) continue;
      for (int at = 0; at < Blocks(game, 2); ++at, ++cuts) Cut(game.kind, fault, at, 2, &game);
    }
    // Lifted at any moment after one save or two, not only as a block is written: what was said to be saved is on it.
    for (const int saves : {1, 2}) {
      for (int wait = 0; wait < 700; wait += wait < 60 ? 1 : 40) {
        const auto dir = NewDir();
        Player played = game;
        Chain chain(dir);
        chain.PutOn(played.figure);
        const FigureData before = played.figure;
        bool whole = true;
        for (int i = 0; i < saves; ++i) chain.GameSaves(played.NextSave());
        for (const auto end = g_now + std::chrono::milliseconds(wait); g_now < end; g_now += 200us) {
          chain.bridge->Step(&chain.real);
          whole = whole && KeepsASave(before, chain.real.Toy(), played);
        }
        CHECK(whole);
        const FigureData toy = chain.real.Toy();
        chain.real.portal.RemoveFigure(0);
        chain.real.unread.reset();
        chain.Run(200ms);
        // What isn't on it was never told as saved (told as missing: also when only its last read back was missing).
        CHECK(chain.told == std::vector<bool>{false} || (toy == played.figure && chain.told.empty()));
        chain.PutOn(toy);
        chain.Run(1500ms);
        CHECK(chain.real.Toy() == played.figure);
        CHECK(chain.emulated.Figure(chain.CopySlot()) == played.figure);
        CHECK(UnsavedIn(dir) == 0);
      }
    }
  }
  std::printf("%d cuts\n", cuts);

  // A run's rules and a save on its way.
  for (const Kind kind : kKinds) {
    for (int at = 0; at < Blocks(Player(kind)); ++at) {
      for (const bool back : {false, true}) InDoubt(kind, at, back, false, false);
      InDoubt(kind, at, false, true, false);
    }
  }
  for (const bool back : {false, true}) InDoubt(Kind::kMainOnly, 0, back, false, true);
  InDoubt(Kind::kMainOnly, 0, false, true, true);
  int while_out = 0;
  for (const Kind kind : {Kind::kMainOnly, Kind::kWithExtra, Kind::kTrap, Kind::kCrystal}) {
    for (const auto wait : {0ms, 300ms, 900ms, 1700ms}) {
      for (const auto back : {200ms, 800ms, 1300ms, 2500ms, 25000ms}) OffAndIn(kind, wait, back);
    }
    for (const Fault fault : {Fault::kLiftedBefore, Fault::kLiftedTorn, Fault::kLiftedAfter}) {
      for (int at = 0; at < Blocks(Player(kind), 2); ++at) while_out += LiftedWhileOut(kind, fault, at);
    }
  }
  CHECK(while_out > 100);
  std::printf("%d lifted while the rules kept them out\n", while_out);

  // The portal is told to light the trap by the sound, and the game saves at once: the write waits as after a light.
  {
    Chain chain(NewDir());
    Player game(Kind::kMainOnly);
    chain.PutOn(game.figure);
    Report command{};
    command[0] = 'M';
    command[1] = 1;
    chain.bridge->OnSpeakerSwitch(command);
    chain.Run(500ms);
    CHECK(chain.bridge->RealHasSpeaker());
    command = {};
    command[0] = 'V';
    command[2] = 0x01;
    command[3] = 0x3F;
    chain.bridge->OnLightModulation(command);
    for (int i = 0; i < 500 && !chain.real.light_at; ++i, g_now += 1ms) chain.bridge->Step(&chain.real);
    CHECK(chain.real.light_at);
    chain.GameSaves(game.NextSave());
    chain.Run(1000ms);
    CHECK(chain.real.after_light && *chain.real.after_light >= 40ms);
    CHECK(chain.real.Toy() == game.figure);
  }

  // A new toy's first save, into empty areas; the main header is the last block of all.
  for (const Kind kind : kKinds) {
    Chain chain(NewDir());
    FigureData toy = Blank(kind);
    chain.PutOn(toy);
    const Save save = MakeSave(toy, kind, 1, 1, 1, 1, 9);
    chain.GameSaves(save);
    chain.Run(1000ms);
    Apply(toy, save);
    CHECK(chain.real.Toy() == toy);
    CHECK(chain.real.writes.size() == save.size() && chain.real.writes.back() == 36);
  }

  // Half a save in the game's copy stays off the toy, however long it lasts; its headers then let it through.
  for (const bool blank : {false, true}) for (const Kind kind : {Kind::kMainOnly, Kind::kWithExtra, Kind::kTrap, Kind::kCrystal, Kind::kFewVillains}) {
    if (blank && !Halves(kind)) continue;  // a Skylander without any save: its layout shows with the first one
    Chain chain(NewDir());
    Player game(kind);
    if (blank) game.figure = Blank(kind);
    chain.PutOn(game.figure);
    Save body = game.NextSave();
    const Save headers(body.end() - (kind == Kind::kWithExtra ? 2 : 1), body.end());
    body.resize(body.size() - headers.size());
    chain.GameSaves(body);
    chain.Run(30000ms);
    CHECK(chain.real.writes.empty());
    chain.GameSaves(headers);
    chain.Run(500ms);
    CHECK(chain.real.Toy() == game.figure);
  }

  // The game saves again and again while the toy is behind, by more and by less: whole at any moment, never a step back,
  // and the last save in the end.
  for (const Kind kind : {Kind::kMainOnly, Kind::kWithExtra, Kind::kTrap, Kind::kCrystal, Kind::kFewVillains}) {
    for (int steps = 0; steps < 30; steps += 2) {
      Chain chain(NewDir());
      Player game(kind);
      chain.PutOn(game.figure);
      FigureData toy = game.figure;
      size_t blocks = 0;
      bool whole = true;
      for (int i = 0; i < 5; ++i) {
        const FigureData before = game.figure;
        const Save save = game.NextSave();
        blocks += size_t(Differing(before, game.figure));
        for (const Written& w : save) {
          chain.GameSaves({w});
          for (int step = 0; step < steps; ++step, g_now += 100us) {
            chain.bridge->Step(&chain.real);
            const FigureData now = chain.real.Toy();
            if (now == toy) continue;
            whole = whole && KeepsASave(toy, now, game);
            toy = now;
          }
        }
      }
      CHECK(whole);
      chain.Run(1000ms);
      CHECK(chain.real.Toy() == game.figure);
      CHECK(chain.real.writes.size() <= blocks);
      // Five saves at once: only the last of each area is written.
      if (steps == 0) CHECK(chain.real.writes.size() == 2 * blocks / 5);
    }
  }

  // Lifted, and changed by one bit before it comes back (a console played with it): the toy wins, nothing is written to
  // it, and the figure with the game's last save is kept under another name.
  for (const Kind kind : kKinds) {
    const int blocks = Blocks(Player(kind));
    for (int at = 0; at < blocks; ++at) {
      const auto dir = NewDir();
      Player game(kind);
      Chain chain(dir);
      chain.PutOn(game.figure);
      chain.real.fault = Fault::kLiftedBefore;
      chain.real.bad_from = at;
      chain.GameSaves(game.NextSave());
      chain.SaveFile();
      chain.Run(1000ms);
      FigureData toy = chain.real.lifted;
      const int other = chain.real.writes.back() == 62 ? 61 : 62;  // the block lifted at may hold anything
      toy[size_t(other) * kBlockSize + 1] ^= 0x01;
      chain.real.Mend();
      chain.real.writes.clear();
      chain.PutOn(toy);
      chain.Run(2000ms);
      CHECK(chain.real.writes.empty());
      CHECK(chain.real.Toy() == toy);
      CHECK(chain.emulated.Figure(chain.CopySlot()) == toy);
      CHECK(UnsavedIn(dir) == 0);
      int kept = 0;
      for (const auto& e : std::filesystem::directory_iterator(dir)) kept += LoadFigureFile(e.path()) == game.figure;
      CHECK(kept == 1);
    }
  }

  // The game closes at any moment of two saves: the area being written is finished, no other one is begun, and the rest
  // is finished the next time the game runs.
  for (const Kind kind : kKinds) {
    for (int steps = 0; steps < 120; steps += 3) {
      const auto dir = NewDir();
      Player game(kind);
      const FigureData before = game.figure;
      FigureData toy;
      {
        Chain chain(dir);
        chain.PutOn(game.figure);
        chain.GameSaves(game.NextSave());
        chain.GameSaves(game.NextSave());
        if (kind == Kind::kStrange) chain.Run(499ms);
        for (int i = 0; i < steps; ++i, g_now += 100us) chain.bridge->Step(&chain.real);
        const SaveArea* at = chain.real.writes.empty() ? nullptr : AreaOf(chain.real.writes.back(), kind);
        const size_t written = chain.real.writes.size();
        chain.bridge->Close(3000ms);
        const auto from = g_now;
        for (; !chain.bridge->Closed() && g_now - from < 4000ms; g_now += 100us) chain.bridge->Step(&chain.real);
        CHECK(chain.bridge->Closed() && g_now - from < 100ms);
        toy = chain.real.Toy();
        CHECK(KeepsASave(before, toy, game));
        for (const int block : chain.real.writes) CHECK(SameArea(toy, game.figure, *AreaOf(block, kind)));
        // At most the area it was at, or the one just picked.
        std::vector<const SaveArea*> later;
        for (size_t i = written; i < chain.real.writes.size(); ++i) {
          const SaveArea* area = AreaOf(chain.real.writes[i], kind);
          if (area != at && std::find(later.begin(), later.end(), area) == later.end()) later.push_back(area);
        }
        CHECK(later.size() <= 1);
        const size_t closed = chain.real.writes.size();
        chain.Run(500ms);
        CHECK(chain.real.writes.size() == closed);
        CHECK(UnsavedIn(dir) == (toy == game.figure ? 0 : 1));
      }
      Chain chain(dir);
      chain.PutOn(toy);
      CHECK(chain.emulated.Figure(chain.CopySlot()) == game.figure);
      chain.Run(1000ms);
      CHECK(chain.real.Toy() == game.figure);
      CHECK(UnsavedIn(dir) == 0);
    }
  }
  // While the window's thread waits for Close nothing is told: these calls go to that thread, and one that had to wait for
  // it would never let the save through. Here a second toy is put on, at any moment of the first one's save.
  int held = 0;
  for (int steps = 0; steps < 400; steps += 5) {
    Player game(Kind::kMainOnly), other(Kind::kMainOnly, {0x55, 0x66, 0x77, 0x88});
    const FigureData before = game.figure;
    Chain chain(NewDir());
    chain.PutOn(game.figure);
    CHECK(chain.arrived == 1);
    chain.real.portal.PlaceFigure(1, other.figure);
    for (int i = 0; i < steps; ++i, g_now += 100us) chain.bridge->Step(&chain.real);
    chain.GameWrites(kMaxFigures - 1, game.NextSave());
    for (int i = 0; i < 6; ++i, g_now += 100us) chain.bridge->Step(&chain.real);
    const int arrived = chain.arrived;
    chain.bridge->Close(3000ms);
    chain.waited_for = true;
    const auto from = g_now;
    for (; !chain.bridge->Closed() && g_now - from < 4000ms; g_now += 100us) chain.bridge->Step(&chain.real);
    chain.waited_for = false;
    CHECK(chain.bridge->Closed() && g_now - from < 200ms);
    CHECK(!chain.told_too_early);
    CHECK(KeepsASave(before, chain.real.Toy(), game));
    chain.bridge->Step(&chain.real);
    held += chain.arrived > arrived;  // told now
  }
  CHECK(held > 0);
  // The same with a run's rules, which are asked for twice a second, on a portal so slow that this falls into it.
  {
    Player game(Kind::kMainOnly);
    Chain chain(NewDir());
    chain.rules = true;
    chain.PutOn(game.figure);
    CHECK(chain.InGame());
    chain.real.latency = 100ms;
    chain.GameSaves(game.NextSave());
    chain.Run(300ms);
    CHECK(!chain.real.writes.empty());
    chain.bridge->Close(3000ms);
    chain.waited_for = true;
    const auto from = g_now;
    for (; !chain.bridge->Closed() && g_now - from < 4000ms; g_now += 1ms) chain.bridge->Step(&chain.real);
    CHECK(chain.bridge->Closed() && g_now - from > 600ms && g_now - from < 2500ms);
    CHECK(!chain.told_too_early);
    CHECK(chain.real.Toy() == game.figure);
  }

  // A slow portal: the whole half of a trap needs more than the limit, and gets it while its blocks still arrive, but not
  // without `longest`, and never more than that.
  for (const int longest : {0, 7000, 4000}) {
    Player game = Player::SavedOnce(Kind::kTrap);
    const FigureData before = game.figure;
    Chain chain(NewDir());
    chain.PutOn(game.figure);
    chain.real.latency = longest == 4000 ? 150ms : 100ms;
    chain.GameSaves(game.NextSave());
    chain.Run(700ms);
    CHECK(!chain.real.writes.empty());
    chain.bridge->Close(3000ms, std::chrono::milliseconds(longest));
    const auto from = g_now;
    for (; !chain.bridge->Closed() && g_now - from < 9000ms; g_now += 1ms) chain.bridge->Step(&chain.real);
    const auto took = g_now - from;
    CHECK(chain.bridge->Closed());
    CHECK((chain.real.Toy() == game.figure) == (longest == 7000));
    CHECK(took > (longest == 4000 ? 3900ms : longest ? 3100ms : 2900ms) && took <= std::chrono::milliseconds(longest ? longest : 3000) + 10ms);
    CHECK(KeepsASave(before, chain.real.Toy(), game));
  }

  // A block that won't take while the game closes: no longer than the limit, and what is missing is kept.
  {
    const auto dir = NewDir();
    Player game(Kind::kMainOnly);
    const FigureData before = game.figure;
    Chain chain(dir);
    chain.PutOn(game.figure);
    chain.real.fault = Fault::kSilent;
    chain.real.bad_from = 3;
    chain.GameSaves(game.NextSave());
    chain.Run(100ms);
    chain.bridge->Close(300ms);
    chain.Run(250ms);
    CHECK(!chain.bridge->Closed());
    chain.Run(60ms);
    CHECK(chain.bridge->Closed());
    CHECK(KeepsASave(before, chain.real.Toy(), game));
    CHECK(UnsavedIn(dir) == 1);
  }
  // No real portal: nothing to wait for.
  {
    Chain chain(NewDir());
    chain.bridge->Step(nullptr);
    chain.bridge->Close(3000ms);
    chain.bridge->Step(nullptr);
    CHECK(chain.bridge->Closed());
  }

  // Two toys, one with a bad block: the other one gets its saves meanwhile.
  {
    Chain chain(NewDir());
    Player bad(Kind::kWithExtra), good(Kind::kWithExtra, {0x55, 0x66, 0x77, 0x88});
    chain.real.portal.PlaceFigure(0, bad.figure);
    chain.real.portal.PlaceFigure(1, good.figure);
    chain.Run(400ms);
    int slot_bad = -1, slot_good = -1;
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      if (chain.emulated.Figure(slot) == bad.figure) slot_bad = slot;
      if (chain.emulated.Figure(slot) == good.figure) slot_good = slot;
    }
    REQUIRE_OR_RETURN(slot_bad >= 0 && slot_good >= 0);
    chain.real.fault = Fault::kRefused;
    chain.real.bad_block = 9;
    const FigureData before = bad.figure;
    for (int i = 0; i < 2; ++i) {
      chain.GameWrites(slot_bad, bad.NextSave());
      chain.GameWrites(slot_good, good.NextSave());
    }
    chain.Run(400ms);
    CHECK(chain.real.Toy(1) == good.figure);
    CHECK(KeepsASave(before, chain.real.Toy(0), bad));
  }

  // The game's copy with other bytes in the signature's place (a fault, or the portal menu's tools): the save arrives, the
  // signature on the toy stays, also when the toy is lifted in between and finished later. A trap has save data there.
  CHECK(!IsSigned(CreateBlankFigure(30, 0, {1, 2, 3, 4})) && !IsSigned(Player(Kind::kTrap).figure));
  for (const Kind kind : {Kind::kWithExtra, Kind::kCrystal}) {
    const int blocks = Blocks(Player(kind));
    for (int at = -1; at < blocks; ++at) {
      Player game(kind);
      CHECK(IsSigned(game.figure) && InSignature(game.figure, 34) && !InSignature(game.figure, 33));
      Chain chain(NewDir());
      chain.PutOn(game.figure);
      chain.real.fault = Fault::kLiftedTorn;
      chain.real.bad_from = at < 0 ? 1000 : at;
      Save save = game.NextSave();
      for (const int block : kSignatureBlocks) {
        FigureBlock junk{};
        junk.fill(0xEE);
        save.insert(save.begin(), {block, junk});
      }
      chain.GameSaves(save);
      chain.Run(5000ms);
      if (at >= 0) {
        for (const int block : kSignatureBlocks) {
          CHECK(std::equal(game.figure.begin() + block * 16, game.figure.begin() + block * 16 + 16, chain.real.lifted.begin() + block * 16));
        }
        chain.real.Mend();
        chain.PutOn(chain.real.lifted);
        chain.Run(5000ms);
      }
      CHECK(chain.real.Toy() == game.figure);
      for (const int block : chain.real.writes) CHECK(!InSignature(game.figure, block));
    }
  }

  // The game ends in the middle of a save, without a word (a crash, a power cut), at every block: written and not read back,
  // half written, or read back. The next time the save is finished, also when a second one was waiting, or a newer one came
  // in between. A toy that was changed meanwhile stays as it is.
  for (const Kind kind : kKinds) {
    const int blocks = Blocks(Player(kind));
    for (const int saves : {1, 2, 3}) {
      if (saves == 3 && kind == Kind::kStrange) continue;  // nobody can tell there which half is the newer one
      for (int at = saves == 3 ? 1 : 0; at < (saves == 2 ? Blocks(Player(kind), 2) : blocks); ++at) {
        for (const int how : {0, 1, 2, 3}) {
          const auto dir = NewDir();
          Player game(kind);
          FigureData toy;
          {
            Chain chain(dir);
            chain.PutOn(game.figure);
            const auto until = [&](size_t writes) {
              for (int i = 0; i < 40000 && chain.real.writes.size() < writes; ++i, g_now += 100us) chain.bridge->Step(&chain.real);
            };
            chain.GameSaves(game.NextSave());
            if (saves == 3) until(size_t(at) / 2 + 1);
            for (int i = 1; i < saves; ++i) chain.GameSaves(game.NextSave());
            until(size_t(at) + 1);
            REQUIRE_OR_RETURN(chain.real.writes.size() == size_t(at) + 1);
            CHECK(UnsavedIn(dir) == 1);
            if (how == 2) {
              for (int i = 0; i < 40 && chain.real.unread; ++i, g_now += 100us) chain.bridge->Step(&chain.real);
            }
            chain.SaveFile();
            toy = chain.real.Toy();
            if (how == 1) toy[size_t(chain.real.writes.back()) * kBlockSize + 7] ^= 0xA5;
            if (how == 3) toy = kind == Kind::kStrange ? toy : PlayedElsewhere(toy, kind);
          }
          const bool changed = how == 3 && kind != Kind::kStrange;
          Chain chain(dir);
          chain.PutOn(toy);
          chain.Run(2000ms);
          if (changed ? chain.real.Toy() != toy : chain.real.Toy() != game.figure) {
            std::fprintf(stderr, "kind %d, %d saves, ended at write %d, how %d\n", int(kind), saves, at, how);
          }
          CHECK(chain.real.Toy() == (changed ? toy : game.figure));
          CHECK(chain.emulated.Figure(chain.CopySlot()) == (changed ? toy : game.figure));
          CHECK(UnsavedIn(dir) == 0);
        }
      }
    }
  }

  // Another toy lies there, without a report that the first one is gone. A trap's save goes over the blocks where an
  // Imaginators toy has its signature.
  for (const Notice notice : kNotices) {
    for (const auto& [kind, other] : {std::pair{Kind::kTrap, Kind::kWithExtra}, std::pair{Kind::kTrap, Kind::kCrystal},
                                      std::pair{Kind::kMainOnly, Kind::kMainOnly}, std::pair{Kind::kWithExtra, Kind::kWithExtra},
                                      std::pair{Kind::kCrystal, Kind::kTrap}, std::pair{Kind::kStrange, Kind::kWithExtra}}) {
      const int blocks = Blocks(Player(kind));
      for (int at = 0; at < blocks; ++at) {
        for (const bool after_read : {false, true}) {
          Swapped(kind, other, notice, at, after_read, 0);
          if (Seen(notice) && kind != Kind::kStrange) Swapped(kind, other, notice, at, after_read, 1);
          Swapped(kind, other, notice, at, after_read, 2);
        }
      }
    }
  }
  // Also while nothing is being written: the game gets the toy that is there now.
  for (const Notice notice : {Notice::kAdded, Notice::kPowerLost, Notice::kSlept}) {
    for (const bool elsewhere : {false, true}) {
      Chain chain(NewDir());
      Player game(Kind::kWithExtra);
      const FigureData other = elsewhere ? PlayedElsewhere(game.figure, game.kind) : Player(Kind::kTrap, {0x55, 0x66, 0x77, 0x88}).figure;
      chain.PutOn(game.figure);
      chain.real.notice = notice;
      chain.real.swap = [&](const FigureData&) { return other; };
      chain.real.Swap();
      chain.Run(4000ms);
      CHECK(chain.emulated.Figure(chain.CopySlot()) == other);
      CHECK(chain.real.Toy() == other && chain.real.writes.empty() && chain.told.empty());
    }
  }

  // Block 0 or 1 comes back wrong: read again, and the game gets the toy as it is. Wrong every time: the game may play with
  // it, but nothing is ever written to it, and the player hears that the save isn't on it. Read right the next time: as ever.
  for (const Kind kind : kKinds) {
    for (const int block : {0, 1}) {
      for (const int misreads : {1, 1000}) {
        const auto dir = NewDir();
        Player game(kind);
        const FigureData toy = game.figure;
        FigureData seen = toy;
        seen[size_t(block) * kBlockSize + 5] ^= 0x10;
        Chain chain(dir);
        chain.real.misread_block = block;
        chain.real.misreads = misreads;
        chain.PutOn(toy);
        chain.Run(1500ms);
        CHECK(chain.emulated.Figure(chain.CopySlot()) == (misreads == 1 ? toy : seen));
        for (int i = 0; i < 2; ++i) {
          chain.GameSaves(game.NextSave());
          chain.Run(5000ms);
        }
        if (misreads == 1) {
          CHECK(chain.real.Toy() == game.figure && chain.told.empty());
          continue;
        }
        CHECK(chain.real.writes.empty() && chain.real.Toy() == toy);
        CHECK(chain.told == std::vector<bool>{false});
        chain.real.portal.RemoveFigure(0);
        chain.Run(300ms);
        CHECK(UnsavedIn(dir) == 0);
        chain.real.misreads = 0;
        Player again(kind);
        chain.PutOn(toy);
        chain.GameSaves(again.NextSave());
        chain.Run(3000ms);
        CHECK(chain.real.Toy() == again.figure);
      }
    }
  }
  // A cloned number: block 0 is the same on both, block 1 isn't.
  for (int at = 0; at < 6; ++at) {
    Player game(Kind::kMainOnly);
    const FigureData clone = CreateBlankFigure(31, 0, {0x11, 0x22, 0x33, 0x44});
    Chain chain(NewDir());
    chain.PutOn(game.figure);
    CHECK(std::equal(clone.begin(), clone.begin() + kBlockSize, game.figure.begin()) && !SameToy(clone, game.figure));
    chain.real.swap_at = at;
    chain.real.swap = [&](const FigureData&) { return clone; };
    chain.GameSaves(game.NextSave());
    chain.Run(3000ms);
    CHECK(chain.real.Toy() == clone);
    CHECK(chain.real.writes.size() == size_t(at) + 1);
    CHECK(chain.emulated.Figure(chain.CopySlot()) == clone);
  }

  // The copy's slot holds another figure and the game saves to it twice before the bridge looks again: nothing of that goes
  // onto the toy.
  for (const Kind kind : kKinds) {
    Player game(kind), other(kind, {0x55, 0x66, 0x77, 0x88});
    Chain chain(NewDir());
    chain.PutOn(game.figure);
    const int slot = chain.CopySlot();
    CHECK(chain.emulated.RemoveFigure(slot) && chain.emulated.PlaceFigure(slot, other.figure));
    chain.GameWrites(slot, other.NextSave());
    chain.GameWrites(slot, other.NextSave());
    chain.Run(5000ms);
    CHECK(chain.real.writes.empty());
    CHECK(chain.real.Toy() == game.figure);
    ToySave save(game.figure, ToySave::Limits{});
    save.Want(other.figure, {}, g_now);
    CHECK(!save.Next(g_now + 10s) && !save.Rest());
  }

  // Another toy stands there and nothing said so: nothing is written, and the owner hears of it.
  {
    Player game(Kind::kMainOnly);
    ToySave save(game.figure, ToySave::Limits{});
    CHECK(!save.Next(g_now));
    game.NextSave();
    save.Want(game.figure, {}, g_now);
    const auto first = save.Next(g_now);
    CHECK(first && !first->write && first->block == 0);
    FigureData other = game.figure;
    other[2] ^= 0x01;
    save.BlockRead(0, other.data(), g_now);
    CHECK(save.TakeEvent() == ToySave::Event::kOtherToy);
    const auto next = save.Next(g_now);
    CHECK(next && !next->write && next->block == 0);
    save.BlockRead(0, game.figure.data(), g_now);
    CHECK(save.TakeEvent() == ToySave::Event::kNone);
    const auto second = save.Next(g_now);
    CHECK(second && !second->write && second->block == 1);
    save.BlockRead(1, game.figure.data() + kBlockSize, g_now);
    const auto write = save.Next(g_now);
    CHECK(write && write->write && write->block == 9);
  }

  // The file of what a toy goes without: read back as written; another file, a short or a longer one is none.
  {
    const auto dir = NewDir();
    Player game(Kind::kMainOnly);
    UnsavedToy unsaved;
    unsaved.left = game.figure;
    game.NextSave();
    unsaved.want = game.figure;
    for (const int unsure : {-1, 8, 62}) {
      unsaved.unsure = unsure;
      CHECK(SaveUnsavedToy(dir / "a.unsaved", unsaved));
      const auto read = LoadUnsavedToy(dir / "a.unsaved");
      CHECK(read && read->left == unsaved.left && read->want == unsaved.want && read->unsure == unsure);
    }
    CHECK(unsaved.IsLeft(unsaved.left) && !unsaved.IsLeft(unsaved.want));
    // Begun at block 8's area (9, 10, 12, 13, 14, 16, then 8).
    unsaved.unsure = -1;
    unsaved.area = 0;
    CHECK(SaveUnsavedToy(dir / "a.unsaved", unsaved) && LoadUnsavedToy(dir / "a.unsaved")->area == 0);
    CHECK(unsaved.IsLeft(unsaved.left) && unsaved.IsLeft(unsaved.want));
    const auto with = [&](std::initializer_list<int> wanted, std::initializer_list<int> torn) {
      FigureData toy = unsaved.left;
      for (const int block : wanted) std::copy_n(unsaved.want.begin() + block * 16, 16, toy.begin() + block * 16);
      for (const int block : torn) toy[size_t(block) * 16 + 5] ^= 0x41;
      return unsaved.IsLeft(toy);
    };
    CHECK(with({9}, {}) && with({9, 10, 12}, {}) && with({9, 10, 12, 13, 14, 16}, {}) && with({9, 10}, {12}) && with({}, {9}));
    CHECK(with({9, 10, 12, 13, 14, 16}, {8}));
    CHECK(!with({10}, {}) && !with({8}, {}) && !with({9}, {12}) && !with({9}, {10, 12}) && !with({}, {8}) && !with({9}, {40}));
    unsaved.area = -1;
    const auto size = std::filesystem::file_size(dir / "a.unsaved");
    std::filesystem::resize_file(dir / "a.unsaved", size + 1);
    CHECK(!LoadUnsavedToy(dir / "a.unsaved"));
    std::filesystem::resize_file(dir / "a.unsaved", size - 1);
    CHECK(!LoadUnsavedToy(dir / "a.unsaved"));
    CHECK(SaveFigureFileAtomic(dir / "b.unsaved", game.figure));
    CHECK(!LoadUnsavedToy(dir / "b.unsaved"));
    CHECK(!LoadUnsavedToy(dir / "none.unsaved"));
    unsaved.want[17] ^= 0x01;  // another figure's
    CHECK(SaveUnsavedToy(dir / "a.unsaved", unsaved) && !LoadUnsavedToy(dir / "a.unsaved"));
  }

  std::error_code ec;
  std::filesystem::remove_all(g_dir, ec);
  return Finish("toy save");
}
