#include <array>
#include <cstring>
#include <optional>
#include <vector>

#include "portal/figure_crypto.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/shared_progress.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

void Put16(uint8_t* p, uint32_t v) {
  p[0] = uint8_t(v);
  p[1] = uint8_t(v >> 8);
}
uint32_t Get16(const uint8_t* p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8); }

// The data blocks of an area one after the other, without the sector trailers.
template <size_t Size>
std::array<uint8_t, Size> Plain(const FigureData& d, uint8_t start) {
  std::array<uint8_t, Size> out{};
  size_t at = 0;
  for (uint8_t b = start; at < Size; ++b) {
    if (b % 4 == 3) continue;
    const auto block = DecryptFigureBlock(d, b);
    CHECK(block.has_value());
    if (block) std::memcpy(out.data() + at, block->data(), kBlockSize);
    at += kBlockSize;
  }
  return out;
}
template <size_t Size>
void Store(FigureData& d, uint8_t start, const std::array<uint8_t, Size>& area) {
  size_t at = 0;
  for (uint8_t b = start; at < Size; ++b) {
    if (b % 4 == 3) continue;
    FigureBlock plain{};
    std::memcpy(plain.data(), area.data() + at, kBlockSize);
    const auto block = EncryptFigureBlock(d, b, plain);
    CHECK(block.has_value());
    if (block) std::memcpy(d.data() + size_t(b) * kBlockSize, block->data(), kBlockSize);
    at += kBlockSize;
  }
}
using Main = std::array<uint8_t, 0x70>;
using Extra = std::array<uint8_t, 0x40>;

// The games' checksums, written out here once more so a mistake in the code under test shows.
uint32_t MainTail(const Main& a) {
  std::array<uint8_t, 0x110> tail{};
  std::memcpy(tail.data(), a.data() + 0x40, 0x30);
  return FigureCrc16(tail.data(), tail.size());
}
uint32_t MainHeader(Main a) {
  Put16(&a[0x0E], 5);
  return FigureCrc16(a.data(), 0x10);
}
uint32_t ExtraSum(Extra a) {
  a[0] = 6;
  a[1] = 1;
  return FigureCrc16(a.data(), a.size());
}
bool MainWhole(const FigureData& d, uint8_t start) {
  const Main a = Plain<0x70>(d, start);
  return Get16(&a[0x0A]) == MainTail(a) && Get16(&a[0x0C]) == FigureCrc16(a.data() + 0x10, 0x30) &&
         Get16(&a[0x0E]) == MainHeader(a);
}
bool ExtraWhole(const FigureData& d, uint8_t start) {
  const Extra a = Plain<0x40>(d, start);
  return Get16(a.data()) == ExtraSum(a);
}
bool AllWhole(const FigureData& d) {
  return MainWhole(d, 0x08) && MainWhole(d, 0x24) && ExtraWhole(d, 0x11) && ExtraWhole(d, 0x2D);
}

struct Save {
  uint32_t xp = 0;  // Spyro's Adventure's part
  uint32_t gold = 0;
  uint32_t bits = 0;  // the fourteen upgrade bits
  uint32_t giants_xp = 0;
  uint32_t swap_force_xp = 0;
  uint32_t heroic = 0x20;  // Heroic Challenges
  uint32_t giants_heroic = 0;
};

// Marks for everything that is a figure's own, so a merge that touches it shows.
constexpr uint8_t kHat = 7, kExtraHat = 9;

void PutMain(FigureData& d, uint8_t start, uint8_t sequence, const Save& s, bool counts_extra) {
  Main a{};
  Put16(&a[0x00], s.xp);
  a[0x02] = uint8_t(s.xp >> 16);
  Put16(&a[0x03], s.gold);
  Put16(&a[0x05], 1234);  // play time
  a[0x09] = sequence;
  Put16(&a[0x10], (s.bits & 0x3FF) | 0xA800);  // bits 10 and up: the element collection
  a[0x12] = 0x11;
  a[0x14] = kHat;
  a[0x16] = counts_extra ? 1 : 0;
  a[0x18] = 0x55;          // owner
  a[0x20] = 'A';           // nickname
  a[0x40] = 30;            // last placed
  Put16(&a[0x46], s.heroic);
  Put16(&a[0x48], s.heroic >> 16);
  Put16(&a[0x4A], 77);     // hero points
  Put16(&a[0x0A], MainTail(a));
  Put16(&a[0x0C], FigureCrc16(a.data() + 0x10, 0x30));
  Put16(&a[0x0E], MainHeader(a));
  Store(d, start, a);
}

void PutExtra(FigureData& d, uint8_t start, uint8_t sequence, const Save& s) {
  Extra a{};
  a[0x02] = sequence;
  Put16(&a[0x03], s.giants_xp);
  a[0x05] = kExtraHat;
  Put16(&a[0x06], (s.bits >> 10) | 0x1230);  // bits 4 and up: collection and rank
  Put16(&a[0x08], s.swap_force_xp);
  Put16(&a[0x0A], s.swap_force_xp >> 16);
  Put16(&a[0x14], s.giants_heroic);
  a[0x16] = uint8_t(s.giants_heroic >> 16);
  a[0x17] = 0x12;  // something right behind them
  a[0x20] = 0x42;  // something further back
  Put16(a.data(), ExtraSum(a));
  Store(d, start, a);
}

// As Spyro's Adventure leaves it: both main areas, the second the newer.
FigureData Old(uint16_t id, uint16_t variant, const Save& s, uint8_t serial = 1) {
  FigureData d = CreateBlankFigure(id, variant, {serial, 2, 3, 4});
  Save before = s;
  before.gold = 1;
  PutMain(d, 0x08, 4, before, false);
  PutMain(d, 0x24, 5, s, false);
  return d;
}

// As the later games leave it: both pairs, the newer half of each a different one.
FigureData Later(uint16_t id, uint16_t variant, const Save& s, uint8_t serial = 1) {
  FigureData d = CreateBlankFigure(id, variant, {serial, 2, 3, 4});
  Save before = s;
  before.gold = 1;
  before.giants_xp = 0;
  before.swap_force_xp = 0;
  PutMain(d, 0x08, 4, before, true);
  PutMain(d, 0x24, 5, s, true);
  PutExtra(d, 0x11, 9, s);
  PutExtra(d, 0x2D, 8, before);
  return d;
}

// The same figure with another play time in its newer area.
FigureData Played(FigureData d, uint32_t seconds) {
  Main a = Plain<0x70>(d, 0x24);
  Put16(&a[0x05], seconds);
  Put16(&a[0x07], seconds >> 16);
  Put16(&a[0x0E], MainHeader(a));
  Store(d, 0x24, a);
  return d;
}

SharedMember Of(const FigureData& d) {
  SharedMember m;
  m.data = d;
  return m;
}

SharedProgress Read(const FigureData& d) {
  SharedProgress p;
  CHECK(ReadSharedProgress(d, p) == SharedState::kOk);
  return p;
}

constexpr uint16_t kSpyro = 16, kSeries2 = 0x1801, kSeries3 = 0x2805;
constexpr SharedRules kOnePath{.one_path = true};

}  // namespace

int main() {
  // Who shares with whom.
  {
    CHECK(SharedCharacter(16) == std::optional<uint16_t>(16));
    CHECK(SharedCharacter(28) == std::optional<uint16_t>(16));   // Dark Spyro
    CHECK(SharedCharacter(416) == std::optional<uint16_t>(16));  // Legendary Spyro
    CHECK(SharedCharacter(404) == std::optional<uint16_t>(4));
    CHECK(SharedCharacter(419) == std::optional<uint16_t>(19));
    CHECK(SharedCharacter(430) == std::optional<uint16_t>(30));
    CHECK(SharedCharacter(3415) == std::optional<uint16_t>(3415));  // Super Shot Stealth Elf: her own moveset
    CHECK(SharedCharacter(1005) == std::optional<uint16_t>(1005));
    CHECK(SharedCharacter(2005) == std::optional<uint16_t>(2005));
    CHECK(SharedCharacter(505) == std::optional<uint16_t>(505));
    CHECK(!SharedCharacter(200));   // Anvil Rain
    CHECK(!SharedCharacter(210));   // a trap
    CHECK(!SharedCharacter(601));   // King Pen, a Sensei
    CHECK(!SharedCharacter(606));   // Barbella: one of her versions is a "Chase Variant" like a Skylander's
    CHECK(!SharedCharacter(680));   // a creation crystal
    CHECK(!SharedCharacter(3204));  // UFO Hat
    CHECK(!SharedCharacter(3220));  // a vehicle
    CHECK(!SharedCharacter(9999));
    CHECK(!SharedCharacter(999));   // only an unreleased one has the id
  }

  // The test's own figures read back, and as the rest of the library reads them.
  {
    const FigureData d = Later(kSpyro, kSeries2, {33000, 500, 0x7FD, 63500, 20000});
    CHECK(AllWhole(d));
    const SharedProgress p = Read(d);
    const auto stats = ParseFigureStats(d);
    REQUIRE_OR_RETURN(stats.has_value());
    CHECK(p.xp == 116500 && stats->xp == p.xp);
    CHECK(p.gold == 500 && stats->gold == p.gold);
    CHECK(p.path == 1 && p.upgrades == 0x23C && p.path_upgrades[0] == 7 && p.path_upgrades[1] == 0);
    CHECK(p.wow_pows == 2);
  }

  // The first merge: the higher XP and gold, all common upgrades, the path of the only one that has chosen; an old figure
  // gets the second pair of areas for a level above 10. Everything else stays its own.
  {
    std::vector<SharedMember> m = {Of(Old(kSpyro, 0, {5000, 9000, 0x004})),
                                   Of(Later(kSpyro, kSeries2, {33000, 200, 0x24B, 30000}))};
    const FigureData old_before = m[0].data;
    const auto shared = MergeSharedProgress(m, std::nullopt, std::nullopt, kOnePath);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->xp == 63000 && shared->gold == 9000 && shared->path == 2);
    CHECK(shared->upgrades == 0x20C && shared->path_upgrades[1] == 1 && shared->path_upgrades[0] == 0);
    CHECK(m[0].changed && m[1].changed);
    for (const SharedMember& x : m) {
      const auto stats = ParseFigureStats(x.data);
      REQUIRE_OR_RETURN(stats.has_value());
      CHECK(stats->xp == 63000 && stats->gold == 9000 && UpgradePath(*stats) == 2);
      CHECK(stats->upgrades == 0x24F);
      CHECK(stats->play_seconds == 1234 && stats->hero_points == 77 && stats->nickname == "A");
      CHECK(MainWhole(x.data, 0x08) && MainWhole(x.data, 0x24));
      // Both main areas hold it, whichever a game takes.
      for (const uint8_t start : {uint8_t(0x08), uint8_t(0x24)}) {
        const Main a = Plain<0x70>(x.data, start);
        CHECK(Get16(&a[0x03]) == 9000 && Get16(&a[0x00]) == 33000);
        CHECK((Get16(&a[0x10]) & ~0x3FFu) == 0xA800 && a[0x12] == 0x11);
        CHECK(a[0x14] == kHat && a[0x18] == 0x55 && a[0x46] == 0x20);
        CHECK(a[0x09] == (start == 0x08 ? 4 : 5));
        CHECK(a[0x16] == 1);
      }
      // The tag's own blocks and the sector trailers never change.
      CHECK(std::memcmp(x.data.data(), (&x == &m[0] ? old_before : m[1].data).data(), 0x80) == 0);
    }
    // The second figure had both extra areas: both hold it, the rest of them is as it was.
    CHECK(AllWhole(m[1].data));
    for (const uint8_t start : {uint8_t(0x11), uint8_t(0x2D)}) {
      const Extra a = Plain<0x40>(m[1].data, start);
      CHECK(Get16(&a[0x03]) == 30000 && Get16(&a[0x08]) == 0);
      CHECK(a[0x05] == kExtraHat && a[0x20] == 0x42 && (Get16(&a[0x06]) & ~0xFu) == 0x1230);
      CHECK(a[0x02] == (start == 0x11 ? 9 : 8));
    }
    // The first had none: one is made where the games make their first, the other stays empty.
    CHECK(ExtraWhole(m[0].data, 0x2D));
    CHECK(Plain<0x40>(m[0].data, 0x2D)[0x02] == 1);
    for (size_t i = 0x11 * kBlockSize; i < 0x13 * kBlockSize; ++i) CHECK(m[0].data[i] == 0);
    for (size_t b = 3; b < kBlockCount; b += 4) {
      CHECK(std::memcmp(&m[0].data[b * kBlockSize], &old_before[b * kBlockSize], kBlockSize) == 0);
    }

    // Twice changes nothing more, with what the first one returned and without.
    std::vector<SharedMember> again = m;
    CHECK(MergeSharedProgress(again, shared, std::nullopt, kOnePath) == shared);
    CHECK(!again[0].changed && !again[1].changed);
    CHECK(again[0].data == m[0].data && again[1].data == m[1].data);
    std::vector<SharedMember> anew = {Of(m[0].data), Of(m[1].data)};
    CHECK(MergeSharedProgress(anew, std::nullopt, std::nullopt, kOnePath) == shared);
    CHECK(!anew[0].changed && !anew[1].changed);
  }

  // Gold spent stays spent, on every version; earned gold counts once.
  {
    std::vector<SharedMember> m = {Of(Old(kSpyro, 0, {5000, 3000, 0})), Of(Old(kSpyro, 0x2C02, {5000, 3000, 0}, 9))};
    auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(!m[0].changed && !m[1].changed && m[0].seen && m[1].seen);
    m[0].data = Old(kSpyro, 0, {5200, 800, 0x004});  // 200 found, an upgrade for 2400 bought
    shared = MergeSharedProgress(m, shared, 0);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->gold == 800 && shared->xp == 5200 && shared->upgrades == 4);
    CHECK(!m[0].changed && m[1].changed);
    CHECK(Read(m[1].data) == Read(m[0].data));
    // Both played at once (two players): what each found and spent.
    m[0].data = Old(kSpyro, 0, {5300, 1000, 0x004});
    m[1].data = Old(kSpyro, 0x2C02, {5400, 700, 0x00C}, 9);
    shared = MergeSharedProgress(m, shared, 0);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->gold == 900 && shared->xp == 5400 && shared->upgrades == 0x0C);
    CHECK(Read(m[0].data) == *shared && Read(m[1].data) == *shared);
  }

  // At a level cap the XP is the same whatever happens. An older file has less play time and nothing new: it gives nothing and
  // takes nothing. Spyro's Adventure starts the play time anew: what is spent on an upgrade or found then counts.
  {
    constexpr uint32_t kTop = 33000;
    std::vector<SharedMember> m = {Of(Played(Old(kSpyro, 0, {kTop, 5000, 0x00C}), 90000)),
                                   Of(Played(Old(kSpyro, kSeries2, {kTop, 5000, 0x00C}, 9), 100000))};
    const auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(m[0].seen_seconds == 90000 && m[1].seen_seconds == 100000);
    struct Case {
      uint32_t seconds, gold, bits, now_gold, now_upgrades;
    };
    for (const Case& c : {Case{80000, 1000, 0x00C, 5000, 0x00C},    // an older file
                          Case{80000, 7000, 0x004, 5000, 0x00C},    // one from before an upgrade was bought
                          Case{95000, 1000, 0x00C, 1000, 0x00C},    // spent
                          Case{300, 1000, 0x02C, 1000, 0x02C},      // the time began anew, an upgrade bought
                          Case{300, 5200, 0x00C, 5200, 0x00C}}) {   // and gold found
      std::vector<SharedMember> now = m;
      now[0].data = Played(Old(kSpyro, 0, {kTop, c.gold, c.bits}), c.seconds);
      const auto after = MergeSharedProgress(now, shared);
      REQUIRE_OR_RETURN(after.has_value());
      CHECK(after->gold == c.now_gold && after->upgrades == c.now_upgrades);
      CHECK(Read(now[0].data) == *after && Read(now[1].data) == *after);
    }
  }

  // A figure on the portal counts but keeps its bytes; it catches up after, and its gold isn't counted twice.
  {
    std::vector<SharedMember> m = {Of(Old(kSpyro, 0, {5000, 1000, 0})), Of(Old(kSpyro, kSeries2, {5000, 1000, 0}, 9))};
    auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    m[0].data = Old(kSpyro, 0, {5500, 1200, 0});
    m[1].data = Old(kSpyro, kSeries2, {5100, 700, 0x008}, 9);
    m[1].on_portal = true;
    const FigureData on_portal = m[1].data;
    shared = MergeSharedProgress(m, shared, 0);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->gold == 900 && shared->upgrades == 8);
    CHECK(m[0].changed && !m[1].changed && m[1].data == on_portal);
    m[1].data = Old(kSpyro, kSeries2, {5150, 750, 0x008}, 9);
    m[1].on_portal = false;
    shared = MergeSharedProgress(m, shared, 1);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->gold == 950 && shared->xp == 5500);
    CHECK(Read(m[0].data) == *shared && Read(m[1].data) == *shared);
  }

  // Each version its own path: neither gets the other's, both have the basic upgrades, and what one spends on its path is
  // spent for all.
  {
    std::vector<SharedMember> m = {Of(Later(kSpyro, kSeries2, {33000, 5000, 0x001 | 0x004 | 0x040})),
                                   Of(Later(kSpyro, kSeries3, {6000, 0, 0x003 | 0x008}, 9)), Of(Old(kSpyro, 0, {100, 0, 0}, 10))};
    const auto bits = [&](size_t i) { return ParseFigureStats(m[i].data)->upgrades; };
    auto shared = MergeSharedProgress(m, std::nullopt, 1);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->path == 0 && shared->path_upgrades[0] == 0 && shared->path_upgrades[1] == 0 && shared->upgrades == 0x00C);
    CHECK(bits(0) == (0x001 | 0x00C | 0x040) && bits(1) == (0x003 | 0x00C) && bits(2) == 0x00C);
    m[1].data = Later(kSpyro, kSeries3, {33000, 1500, 0x003 | 0x00C | 0x0C0}, 9);  // two on its path for 3500
    shared = MergeSharedProgress(m, shared, 1);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->gold == 1500 && Read(m[0].data).gold == 1500 && Read(m[2].data).gold == 1500);
    CHECK(bits(0) == (0x001 | 0x00C | 0x040) && bits(1) == (0x003 | 0x00C | 0x0C0) && bits(2) == 0x00C);
    CHECK(MergeSharedProgress(m, shared) == shared && !m[0].changed && !m[1].changed && !m[2].changed);

    // Reset in the game: it gets its own path back with the rest. The same when another version is put on in between, while
    // its own bytes stay (on_portal, as ShareInto does it).
    const std::vector<SharedMember> before = m;
    m[1].data = Later(kSpyro, kSeries3, {0, 0, 0, 0, 0, 0}, 9);
    CHECK(MergeSharedProgress(m, shared) == shared);
    CHECK(m[1].changed && Read(m[1].data) == Read(before[1].data));
    m[1] = before[1];
    m[1].data = Later(kSpyro, kSeries3, {0, 0, 0, 0, 0, 0}, 9);
    m[1].on_portal = true;
    CHECK(MergeSharedProgress(m, shared) == shared && !m[1].changed);
    m[1].on_portal = false;
    CHECK(MergeSharedProgress(m, shared) == shared);
    CHECK(m[1].changed && Read(m[1].data) == Read(before[1].data));

    // Changed to the other path in a later game: its own, and what it had bought on the first one stays.
    m = before;
    m[0].data = Later(kSpyro, kSeries2, {33000, 1500, 0x003 | 0x00C | (1 << 11)});
    shared = MergeSharedProgress(m, shared, 0);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(Read(m[0].data).path == 2 && Read(m[0].data).path_upgrades[0] == 1 && Read(m[1].data).path_upgrades[1] == 3);

    // Started over from a fresh figure: the others give nothing and lose their paths. Taken from one with as much XP: they keep
    // them.
    SharedProgress nothing;
    nothing.xp = kGivesNothing;
    for (const uint32_t xp : {0u, 33000u}) {
      m = before;
      m[2].data = Old(kSpyro, 0, {xp, 0, 0}, 10);
      m[2].seen = Read(m[2].data);
      m[0].seen = m[1].seen = nothing;
      const auto over = MergeSharedProgress(m, Read(m[2].data));
      REQUIRE_OR_RETURN(over.has_value());
      CHECK(over->xp == xp && over->upgrades == 0);
      CHECK(bits(0) == (xp ? 0x041u : 0u) && bits(1) == (xp ? 0x0C3u : 0u) && bits(2) == 0);
    }
  }

  // Heroic Challenges: every one any of the versions has done, none is lost by an older file; a later Skylander's bytes there
  // aren't touched.
  {
    std::vector<SharedMember> m = {Of(Old(kSpyro, 0, {500, 0, 0, 0, 0, 0x80000001})),
                                   Of(Later(416, 0, {900, 0, 0, 0, 0, 0x00000102}, 9)),
                                   Of(CreateBlankFigure(kSpyro, kSeries2, {5, 6, 7, 8}))};
    auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->heroic == 0x80000103);
    for (const SharedMember& x : m) {
      CHECK(Read(x.data).heroic == 0x80000103);
      CHECK(MainWhole(x.data, 0x24));
    }
    CHECK(MainWhole(m[0].data, 0x08) && Get16(&Plain<0x70>(m[0].data, 0x08)[0x46]) == 0x103);
    CHECK(Get16(&Plain<0x70>(m[0].data, 0x24)[0x4A]) == 77);  // hero points, right behind them
    m[0].data = Old(kSpyro, 0, {950, 0, 0, 0, 0, 0x80000107});
    shared = MergeSharedProgress(m, shared, 0);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->heroic == 0x80000107 && Read(m[1].data).heroic == 0x80000107);
    // Giants' own, for its new Skylanders and the older ones; one without the second pair of areas gets it for them.
    for (const uint16_t id : {uint16_t(100), kSpyro}) {
      std::vector<SharedMember> both = {Of(Later(id, 0x1000, {500, 0, 0, 0, 0, 1, 0x800001})), Of(Later(id, 0x1206, {900, 0, 0, 0, 0, 2, 0x000204}, 9)),
                                        Of(Old(id, 0, {100, 0, 0, 0, 0, 0}, 10))};
      const auto done = MergeSharedProgress(both);
      REQUIRE_OR_RETURN(done.has_value());
      CHECK(done->heroic == 3 && done->giants_heroic == 0x800205);
      for (const SharedMember& x : both) {
        CHECK(Read(x.data).heroic == 3 && Read(x.data).giants_heroic == 0x800205);
        CHECK(ExtraWhole(x.data, 0x2D));
      }
      CHECK(AllWhole(both[0].data) && Plain<0x40>(both[0].data, 0x11)[0x17] == 0x12 && Plain<0x40>(both[2].data, 0x2D)[0x17] == 0);
    }
    std::vector<SharedMember> later = {Of(Later(3012, 0x2000, {500, 0, 0, 0, 0, 1, 1})), Of(Later(3012, 0x2206, {900, 0, 0, 0, 0, 2, 2}, 9))};
    const auto brawl = MergeSharedProgress(later);
    REQUIRE_OR_RETURN(brawl.has_value());
    CHECK(brawl->xp == 900 && brawl->heroic == 0 && brawl->giants_heroic == 0);
    CHECK(Plain<0x40>(later[0].data, 0x11)[0x14] == 1 && Plain<0x40>(later[1].data, 0x11)[0x14] == 2);
    CHECK(later[0].changed && Plain<0x70>(later[0].data, 0x24)[0x46] == 1 && Plain<0x70>(later[1].data, 0x24)[0x46] == 2);
  }

  // SharedRules::one_path, two paths: the played figure's first, neither's upgrades are lost, and a path changed later goes
  // to the others.
  {
    std::vector<SharedMember> m = {Of(Later(kSpyro, kSeries2, {9000, 0, 0x001 | 0x0C0})),
                                   Of(Later(kSpyro, kSeries2, {6000, 0, 0x003 | 0x040}, 9))};
    auto shared = MergeSharedProgress(m, std::nullopt, 1, kOnePath);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->path == 2 && shared->path_upgrades[0] == 3 && shared->path_upgrades[1] == 1);
    for (const SharedMember& x : m) {
      const auto stats = ParseFigureStats(x.data);
      REQUIRE_OR_RETURN(stats.has_value());
      CHECK(stats->upgrades == (0x003 | 0x040 | (3 << 11)));
      CHECK(AllWhole(x.data));
    }
    // Without knowing which was played: the one with more XP.
    std::vector<SharedMember> unknown = {Of(Later(kSpyro, kSeries2, {6000, 0, 0x003 | 0x040}, 9)),
                                         Of(Later(kSpyro, kSeries2, {9000, 0, 0x001 | 0x0C0}))};
    const auto by_xp = MergeSharedProgress(unknown, std::nullopt, std::nullopt, kOnePath);
    REQUIRE_OR_RETURN(by_xp.has_value());
    CHECK(by_xp->path == 1);
    // Changed in a game on the first one, while the other one is named as played.
    m[0].data = Later(kSpyro, kSeries2, {9000, 0, 0x001 | 0x0C0 | (1 << 11)});
    shared = MergeSharedProgress(m, shared, 1, kOnePath);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->path == 1 && shared->path_upgrades[0] == 3 && shared->path_upgrades[1] == 1);
    CHECK(Read(m[1].data).path == 1);
  }

  // Each year's Wow Pow is its own: Series 2's doesn't go to Series 3, Series 1 or back, but to another figure of the year.
  {
    std::vector<SharedMember> m = {Of(Later(kSpyro, kSeries2, {9000, 0, 0x400})), Of(Later(kSpyro, kSeries3, {1000, 0, 0}, 9)),
                                   Of(Old(kSpyro, 0, {1000, 0, 0}, 10)), Of(Later(kSpyro, 0x1206, {1000, 0, 0}, 11))};
    auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    const auto wow_pow = [](const FigureData& d) { return (ParseFigureStats(d)->upgrades & 0x400) != 0; };
    CHECK(shared->xp == 9000 && shared->wow_pows == 2);
    CHECK(wow_pow(m[0].data) && !wow_pow(m[1].data) && !wow_pow(m[2].data) && wow_pow(m[3].data));
    CHECK(Read(m[1].data).xp == 9000 && Read(m[2].data).xp == 9000);
    // Series 3 buys its own: Series 2 keeps its one, Series 1 has none.
    m[1].data = Later(kSpyro, kSeries3, {9000, 0, 0x400}, 9);
    shared = MergeSharedProgress(m, shared, 1);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->wow_pows == 6);
    CHECK(wow_pow(m[0].data) && wow_pow(m[1].data) && !wow_pow(m[2].data));
    CHECK(!m[0].changed && !m[2].changed && !m[3].changed);
  }

  // A figure never played gets the progress, and isn't touched when there is none.
  {
    std::vector<SharedMember> m = {Of(CreateBlankFigure(kSpyro, kSeries2, {5, 6, 7, 8})),
                                   Of(Later(kSpyro, 0, {33000, 40, 0x1FD, 63500, 101000}))};
    const auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(m[0].changed);
    const auto stats = ParseFigureStats(m[0].data);
    REQUIRE_OR_RETURN(stats.has_value());
    CHECK(stats->level == 20 && stats->gold == 40 && stats->upgrades == 0x03C);  // the path is its own
    CHECK(MainWhole(m[0].data, 0x24) && ExtraWhole(m[0].data, 0x2D));

    std::vector<SharedMember> nothing = {Of(CreateBlankFigure(kSpyro, kSeries2, {5, 6, 7, 8})),
                                         Of(Old(kSpyro, 0, {0, 0, 0, 0, 0, 0}))};
    CHECK(MergeSharedProgress(nothing).has_value());
    CHECK(!nothing[0].changed && !nothing[1].changed);
    std::vector<SharedMember> blank = {Of(CreateBlankFigure(kSpyro, 0, {5, 6, 7, 8}))};
    CHECK(!MergeSharedProgress(blank).has_value());
  }

  // A Swapper's half has its path a bit lower and one upgrade shorter; bits without a meaning there stay.
  {
    std::vector<SharedMember> m = {Of(Later(1005, 0x2000, {100, 0, 0x001 | 0x060 | 0x100})),
                                   Of(Later(1005, 0x2402, {200, 0, 0x003 | 0x020 | 0x080}, 9))};
    const auto shared = MergeSharedProgress(m, std::nullopt, 1, kOnePath);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->path == 2 && shared->path_upgrades[0] == 3 && shared->path_upgrades[1] == 1 && shared->upgrades == 0x80);
    CHECK(ParseFigureStats(m[0].data)->upgrades == (0x003 | 0x020 | 0x080 | 0x100 | (3 << 11)));
    CHECK(ParseFigureStats(m[1].data)->upgrades == (0x003 | 0x020 | 0x080 | (3 << 11)));
  }

  // SharedRules::remakes_are_versions: Super Shot Stealth Elf with Stealth Elf, level and gold only.
  {
    constexpr SharedRules kWithRemakes{.remakes_are_versions = true, .one_path = true};
    CHECK(SharedCharacter(3415, kWithRemakes) == std::optional<uint16_t>(26));
    CHECK(SharedCharacter(3417, kWithRemakes) == std::optional<uint16_t>(3012));
    CHECK(SharedCharacter(16, kWithRemakes) == std::optional<uint16_t>(16));
    std::vector<SharedMember> m = {Of(Later(26, 0x1801, {9000, 100, 0x001 | 0x040 | 0x004})),
                                   Of(Later(3415, 0x4402, {500, 800, 0x003 | 0x008}, 9)),
                                   Of(CreateBlankFigure(3415, 0x4402, {5, 6, 7, 8}))};
    std::vector<SharedMember> apart = m;
    CHECK(MergeSharedProgress(apart).has_value() && !apart[1].changed && apart[1].state == SharedState::kNotShared);
    const auto shared = MergeSharedProgress(m, std::nullopt, std::nullopt, kWithRemakes);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->xp == 9000 && shared->gold == 800 && shared->path == 1 && shared->upgrades == 4);
    CHECK(ParseFigureStats(m[0].data)->upgrades == (0x001 | 0x040 | 0x004) && Read(m[0].data).gold == 800);
    CHECK(ParseFigureStats(m[1].data)->upgrades == (0x003 | 0x008) && Read(m[1].data).xp == 9000);
    CHECK(ParseFigureStats(m[2].data)->upgrades == 0 && Read(m[2].data).xp == 9000 && Read(m[2].data).gold == 800);
    CHECK(MergeSharedProgress(m, shared, std::nullopt, kWithRemakes) == shared);
    CHECK(!m[0].changed && !m[1].changed && !m[2].changed);
  }

  // SharedRules::hat_and_nickname: the look changed last goes to all, at first the one of the figure with more XP.
  {
    constexpr SharedRules kWithLook{.hat_and_nickname = true};
    const auto look = [](FigureData d, uint8_t hat, char name) {
      Main a = Plain<0x70>(d, 0x24);
      a[0x14] = hat;
      a[0x20] = uint8_t(name);
      Put16(&a[0x0C], FigureCrc16(a.data() + 0x10, 0x30));
      Put16(&a[0x0E], MainHeader(a));
      Store(d, 0x24, a);
      return d;
    };
    std::vector<SharedMember> m = {Of(look(Old(kSpyro, 0, {5000, 0, 0}), 3, 'B')),
                                   Of(look(Later(kSpyro, kSeries2, {6000, 0, 0}, 9), 4, 'C'))};
    auto shared = MergeSharedProgress(m, std::nullopt, std::nullopt, kWithLook);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(m[0].changed && AllWhole(m[1].data) && MainWhole(m[0].data, 0x24) && ExtraWhole(m[0].data, 0x2D));
    CHECK(ParseFigureStats(m[0].data)->nickname == "C" && ParseFigureStats(m[0].data)->hat == kExtraHat);
    CHECK(Plain<0x70>(m[0].data, 0x24)[0x14] == 4);
    m[0].data = look(m[0].data, 4, 'D');
    shared = MergeSharedProgress(m, shared, std::nullopt, kWithLook);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(!m[0].changed && m[1].changed && ParseFigureStats(m[1].data)->nickname == "D");
  }

  // Left alone: an unknown character, another Skylander, a Sensei, a figure without a whole area.
  {
    FigureData damaged = Old(kSpyro, 0, {30000, 30000, 0});
    damaged[0x08 * kBlockSize] ^= 1;
    damaged[0x26 * kBlockSize] ^= 1;  // the header is fine, a block behind it isn't
    std::vector<SharedMember> m = {Of(Old(9999, 0, {30000, 30000, 0})), Of(Old(kSpyro, 0, {5000, 100, 0})),
                                   Of(Old(30, 0, {30000, 30000, 0})), Of(Later(601, 0x5000, {30000, 30000, 0})),
                                   Of(damaged), Of(Old(416, 0, {1000, 0, 0}))};
    const std::vector<SharedMember> before = m;
    const auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->xp == 5000 && shared->gold == 100);
    for (const size_t i : {0, 2, 3, 4}) CHECK(!m[i].changed && m[i].data == before[i].data && !m[i].seen);
    CHECK(m[0].state == SharedState::kNotShared && m[2].state == SharedState::kNotShared);
    CHECK(m[3].state == SharedState::kNotShared && m[4].state == SharedState::kDamaged);
    CHECK(m[5].changed && Read(m[5].data).xp == 5000);  // Legendary Spyro
    std::vector<SharedMember> alone = {Of(Old(9999, 0, {30000, 30000, 0}))};
    CHECK(!MergeSharedProgress(alone).has_value());
  }

  // A save cut off in the middle: the whole area counts, the broken one is neither read nor made to look whole.
  {
    FigureData cut = Old(kSpyro, 0, {5000, 100, 0});
    cut[0x25 * kBlockSize] ^= 1;
    std::vector<SharedMember> m = {Of(cut), Of(Old(kSpyro, kSeries2, {6000, 50, 0}, 9))};
    const auto shared = MergeSharedProgress(m);
    REQUIRE_OR_RETURN(shared.has_value());
    CHECK(shared->gold == 50);  // the older area's 1, not the broken one's 100
    CHECK(m[0].changed && MainWhole(m[0].data, 0x08) && !MainWhole(m[0].data, 0x24));
    CHECK(std::memcmp(&m[0].data[0x24 * kBlockSize], &cut[0x24 * kBlockSize], 9 * kBlockSize) == 0);
    CHECK(Read(m[0].data).xp == 6000);
  }

  // Reset in the game: it takes nothing from the others and gets the progress back.
  {
    std::vector<SharedMember> m = {Of(Old(kSpyro, 0, {5000, 1000, 0x00D})), Of(Old(kSpyro, kSeries2, {5000, 1000, 0x00D}, 9))};
    const auto shared = MergeSharedProgress(m);
    m[0].data = Old(kSpyro, 0, {});
    const auto after = MergeSharedProgress(m, shared, 0);
    REQUIRE_OR_RETURN(after.has_value());
    CHECK(after == shared && !m[1].changed);
    CHECK(m[0].changed && Read(m[0].data) == Read(m[1].data) && Read(m[0].data).path == 1);  // its own path too
  }

  // Gold stays within what the games allow.
  {
    std::vector<SharedMember> m = {Of(Old(kSpyro, 0, {10, 64000, 0})), Of(Old(kSpyro, kSeries2, {10, 64000, 0}, 9))};
    const auto shared = MergeSharedProgress(m);
    m[0].data = Old(kSpyro, 0, {10, 65000, 0});
    m[1].data = Old(kSpyro, kSeries2, {10, 65000, 0}, 9);
    const auto after = MergeSharedProgress(m, shared);
    REQUIRE_OR_RETURN(after.has_value());
    CHECK(after->gold == kMaxFigureGold);
  }

  return Finish("shared_progress");
}
