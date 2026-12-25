#include "portal/figure_edit.h"

#include <algorithm>
#include <cstring>
#include <random>
#include <string>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_crypto.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/save_area.h"
#include "test_util.h"

using namespace skylanders::portal;

namespace {

constexpr uint8_t kMain[2] = {8, 36}, kExtra[2] = {17, 45};

std::vector<uint8_t> Blocks(uint8_t start, size_t count) {
  std::vector<uint8_t> out;
  for (uint8_t b = start; out.size() < count; ++b) {
    if (b % 4 != 3) out.push_back(b);
  }
  return out;
}

// An area's bytes without the sector trailers, decrypted / encrypted.
std::vector<uint8_t> Get(const FigureData& d, uint8_t start, size_t count) {
  std::vector<uint8_t> out;
  for (const uint8_t b : Blocks(start, count)) {
    const auto plain = DecryptFigureBlock(d, b);
    CHECK(plain.has_value());
    if (plain) out.insert(out.end(), plain->begin(), plain->end());
  }
  return out;
}

void Put(FigureData& d, uint8_t start, const std::vector<uint8_t>& area) {
  size_t at = 0;
  for (const uint8_t b : Blocks(start, area.size() / kBlockSize)) {
    FigureBlock plain{};
    std::memcpy(plain.data(), area.data() + at, kBlockSize);
    const auto enc = EncryptFigureBlock(d, b, plain);
    CHECK(enc.has_value());
    if (enc) std::memcpy(d.data() + size_t(b) * kBlockSize, enc->data(), kBlockSize);
    at += kBlockSize;
  }
}

void Put16(std::vector<uint8_t>& a, size_t at, uint16_t v) {
  a[at] = uint8_t(v);
  a[at + 1] = uint8_t(v >> 8);
}
uint32_t Get16(const std::vector<uint8_t>& a, size_t at) { return a[at] | (uint32_t(a[at + 1]) << 8); }

void PutMain(FigureData& d, int half, std::vector<uint8_t> a) {
  std::vector<uint8_t> tail(0x110, 0);
  std::copy(a.begin() + 64, a.end(), tail.begin());
  Put16(a, 0x0A, FigureCrc16(tail.data(), tail.size()));
  Put16(a, 0x0C, FigureCrc16(a.data() + 16, 48));
  Put16(a, 0x0E, 0x0005);
  Put16(a, 0x0E, FigureCrc16(a.data(), 16));
  Put(d, kMain[half], a);
}

void PutExtra(FigureData& d, int half, std::vector<uint8_t> a) {
  Put16(a, 0, 0x0106);
  Put16(a, 0, FigureCrc16(a.data(), a.size()));
  Put(d, kExtra[half], a);
}

// Every byte with a value of its own, so what an edit must not touch shows.
std::vector<uint8_t> Marked(size_t blocks, uint8_t first) {
  std::vector<uint8_t> a(blocks * 16);
  for (size_t i = 0; i < a.size(); ++i) a[i] = uint8_t(first + i * 7);
  return a;
}

FigureData Blank(uint16_t id, uint16_t variant = 0) { return CreateBlankFigure(id, variant, {0x11, 0x22, 0x33, 0x44}); }

// A Skylander of a later year as it is after some play: both pairs filled, the newer main area the first one, the newer
// extra area the second.
FigureData Played(uint16_t id) {
  FigureData d = Blank(id);
  std::vector<uint8_t> m = Marked(7, 3);
  Put16(m, 0x00, 33000);
  m[0x02] = 0;
  Put16(m, 0x03, 1234);
  m[0x09] = 7;
  Put16(m, 0x10, 0xA400 | 0x3D | 0x40);  // the first path, all basic ones, its first upgrade; bits above that aren't upgrades
  m[0x12] = 0x5A;
  Put16(m, 0x14, 0);
  m[0x16] = 0x81;
  std::fill(m.begin() + 0x20, m.begin() + 0x40, uint8_t(0));
  Put16(m, 0x46, 0x0105);  // three Heroic Challenges
  Put16(m, 0x48, 0);
  m[0x20] = 'Z';
  PutMain(d, 0, m);
  m[0x09] = 6;
  Put16(m, 0x03, 1000);
  PutMain(d, 1, m);
  std::vector<uint8_t> e = Marked(4, 90);
  Put16(e, 0x03, 1000);
  e[0x05] = 0;
  Put16(e, 0x06, 0xBEE0 | 0x2);  // the other path's first; ranks above
  Put16(e, 0x08, 0);
  Put16(e, 0x0A, 0);
  e[0x0C] = 98;
  e[0x0E] = 0;
  Put16(e, 0x14, 0x0201);  // three of Giants' own
  e[0x16] = 0x80;
  e[0x02] = 255;
  PutExtra(d, 0, e);
  e[0x02] = 0;  // follows 255
  PutExtra(d, 1, e);
  return d;
}

bool SameBlocks(const FigureData& a, const FigureData& b, uint8_t start, size_t count) {
  for (const uint8_t block : Blocks(start, count)) {
    if (!std::equal(a.begin() + block * 16, a.begin() + block * 16 + 16, b.begin() + block * 16)) return false;
  }
  return true;
}

// Both of the library's readers find what was written, and nothing outside the save areas changed.
void CheckWritten(const FigureData& before, const FigureData& after, const FigureEdit& edit) {
  const auto back = ReadFigureEdit(after);
  CHECK(back && *back == edit);
  const auto stats = ParseFigureStats(after);
  CHECK(stats.has_value());
  if (stats) {
    CHECK(stats->xp == edit.xp && stats->gold == edit.gold && stats->hat == edit.hat && stats->nickname == edit.nickname);
    CHECK(UpgradePath(*stats) == edit.path);
  }
  FigureData outside = after;
  for (int half = 0; half < 2; ++half) {
    for (const uint8_t b : Blocks(kMain[half], 7)) std::copy_n(before.begin() + b * 16, 16, outside.begin() + b * 16);
    for (const uint8_t b : Blocks(kExtra[half], 4)) std::copy_n(before.begin() + b * 16, 16, outside.begin() + b * 16);
  }
  CHECK(outside == before);
}

}  // namespace

int main() {
  const UpgradeLayout whole = UpgradeLayoutOf(16), half = UpgradeLayoutOf(2003);
  CHECK(whole.basic == 4 && whole.path == 3 && !whole.half);
  CHECK(half.basic == 3 && half.path == 2 && half.half);
  CHECK(UpgradeLayoutOf(1015).half && !UpgradeLayoutOf(1016).half && !UpgradeLayoutOf(3000).half);

  // Who can be edited.
  CHECK(WhyNotEditable(Blank(16)) == EditRefusal::kNone);
  CHECK(WhyNotEditable(Blank(28)) == EditRefusal::kNone);    // Dark Spyro, a number of its own
  CHECK(WhyNotEditable(Blank(1000, 8192)) == EditRefusal::kNone);
  CHECK(WhyNotEditable(Blank(601)) == EditRefusal::kImaginators);
  CHECK(WhyNotEditable(Blank(680)) == EditRefusal::kImaginators);
  CHECK(WhyNotEditable(Blank(661)) == EditRefusal::kImaginators);
  CHECK(WhyNotEditable(Blank(3220)) == EditRefusal::kVehicle);
  CHECK(WhyNotEditable(Blank(210)) == EditRefusal::kNotSkylander);
  CHECK(WhyNotEditable(Blank(200)) == EditRefusal::kNotSkylander);
  CHECK(WhyNotEditable(Blank(64000)) == EditRefusal::kUnknown);
  for (const uint16_t id : {uint16_t(601), uint16_t(3220), uint16_t(210)}) {
    CHECK(!ReadFigureEdit(Blank(id)));
    CHECK(!WriteFigureEdit(Blank(id), FigureEdit{}));
  }
  {
    // A maker's signature on any toy.
    FigureData d = Blank(16);
    d[2 * 16] = 1;
    d[4 * 16] = 1;
    d[34 * 16] = 1;
    d[62 * 16] = 1;
    CHECK(IsSigned(d));
    CHECK(WhyNotEditable(d) == EditRefusal::kImaginators);
    // A header that doesn't check out.
    d = Blank(16);
    d[0x1E] ^= 1;
    CHECK(WhyNotEditable(d) == EditRefusal::kDamaged);
    // Save data of which nothing checks out is left alone, not taken for a figure never played.
    d = Played(16);
    d[8 * 16] ^= 1;
    CHECK(WhyNotEditable(d) == EditRefusal::kNone);  // one good area is enough
    d[36 * 16] ^= 1;
    CHECK(WhyNotEditable(d) == EditRefusal::kDamaged);
    CHECK(!WriteFigureEdit(d, FigureEdit{}));
    d = Played(16);
    d[18 * 16] ^= 1;
    d[45 * 16] ^= 1;
    CHECK(WhyNotEditable(d) == EditRefusal::kDamaged);
  }

  // A figure never played: nothing on it, and the first save goes where a game's goes.
  {
    const FigureData d = Blank(16);
    FigureEdit edit = *ReadFigureEdit(d);
    CHECK(edit == FigureEdit{} && LevelOf(edit) == 1);
    CHECK(WriteFigureEdit(d, edit) == d);  // nothing changed, nothing written
    edit.gold = 500;
    const auto out = WriteFigureEdit(d, edit);
    CHECK(out.has_value());
    if (out) {
      CheckWritten(d, *out, edit);
      const SaveAreas areas = ReadSaveAreas(*out);
      CHECK(!areas.main[0] && areas.main[1] == 1 && !areas.extra[0] && !areas.extra[1]);
      FigureData same = d;
      CHECK(CreateFigureSaveArea(same, 500, 0) && same == *out);  // byte for byte the library's other first save
      // The second save goes to the first area.
      edit.gold = 600;
      const auto next = WriteFigureEdit(*out, edit);
      CHECK(next && ReadSaveAreas(*next).main[0] == 2 && ReadSaveAreas(*next).main[1] == 1);
    }
  }

  // What is read.
  const FigureData played = Played(200 + 257);  // a Skylander with a second path's upgrade kept
  {
    const auto edit = ReadFigureEdit(played);
    CHECK(edit.has_value());
    if (!edit) return Finish("figure_edit");
    CHECK(edit->xp == 34000 && LevelOf(*edit) == 10 && edit->gold == 1234);
    CHECK(edit->path == 1 && edit->basic == 15 && edit->path_upgrades[0] == 1 && edit->path_upgrades[1] == 1);
    CHECK(!edit->soul_gem && !edit->wow_pow && edit->hat == 98 && edit->nickname == "Z");
  }

  // Gold alone: only the older main area is written, the newer one and the extra pair stay byte for byte.
  {
    FigureEdit edit = *ReadFigureEdit(played);
    edit.gold = kMaxFigureGold;
    const auto out = WriteFigureEdit(played, edit);
    CHECK(out.has_value());
    if (out) {
      CheckWritten(played, *out, edit);
      CHECK(SameBlocks(played, *out, 8, 7) && !SameBlocks(played, *out, 36, 7));
      CHECK(SameBlocks(played, *out, 17, 4) && SameBlocks(played, *out, 45, 4));
      const SaveAreas areas = ReadSaveAreas(*out);
      CHECK(areas.main[0] == 7 && areas.main[1] == 8 && areas.extra[0] == 255 && areas.extra[1] == 0);
      // The rest of the area is the newer one's, whatever it means.
      auto before = Get(played, 8, 7), after = Get(*out, 36, 7);
      for (const size_t at : {0x03, 0x04, 0x09, 0x0E, 0x0F}) before[at] = after[at] = 0;
      CHECK(before == after);
      // Cut off before the new area is whole: the old one counts.
      FigureData cut = played;
      for (const uint8_t b : {uint8_t(41), uint8_t(42), uint8_t(40)}) std::copy_n(out->begin() + b * 16, 16, cut.begin() + b * 16);
      const auto kept = ReadFigureEdit(cut);
      CHECK(kept && *kept == *ReadFigureEdit(played));
    }
  }

  // Path, upgrades: both pairs, the bits that are no upgrades stay.
  {
    FigureEdit edit = *ReadFigureEdit(played);
    SetPath(edit, whole, 2);
    SetUpgrade(edit, whole, UpgradeRow::kPath2, 2, true);
    SetUpgrade(edit, whole, UpgradeRow::kWowPow, 0, true);
    CHECK(edit.path == 2 && edit.path_upgrades[1] == 7 && edit.path_upgrades[0] == 1 && edit.soul_gem && edit.wow_pow);
    const auto out = WriteFigureEdit(played, edit);
    CHECK(out.has_value());
    if (out) {
      CheckWritten(played, *out, edit);
      const auto m = Get(*out, 36, 7), e = Get(*out, 17, 4);
      CHECK(Get16(m, 0x10) == (0xA400 | 0x3FF) && m[0x12] == 0x5A);
      CHECK(Get16(e, 0x06) == (0xBEE0 | 0x1 | 0x2));  // Wow Pow, the first path's first one now as the other path's
      const SaveAreas areas = ReadSaveAreas(*out);
      CHECK(areas.main[1] == 8 && areas.extra[0] == 1 && areas.extra[1] == 0);  // 255, 0, then 1
      CHECK(SameBlocks(played, *out, 45, 4));
    }
  }

  // Levels, on a figure that was only in Spyro's Adventure: its part first, the later games' in an extra area of their own.
  for (int level = 1; level <= kMaxEditLevel; ++level) {
    FigureData d = Blank(16);
    CHECK(CreateFigureSaveArea(d, 100, 50));
    FigureEdit edit = *ReadFigureEdit(d);
    SetLevel(edit, level);
    CHECK(LevelOf(edit) == level);
    if (level == 1) CHECK(edit.xp == 50);  // the level it has: the XP stays
    const auto out = WriteFigureEdit(d, edit);
    CHECK(out.has_value());
    if (!out) continue;
    CheckWritten(d, *out, edit);
    const auto stats = ParseFigureStats(*out);
    CHECK(stats && stats->level == level);
    const SaveAreas areas = ReadSaveAreas(*out);
    CHECK(!areas.extra[0] && areas.extra[1].has_value() == (level > 10));
    const auto m = Get(*out, level == 1 ? 36 : 8, 7);
    CHECK((m[0] | (m[1] << 8) | (m[2] << 16)) <= 33000);
    if (level > 10) {
      const auto e = Get(*out, 45, 4);
      CHECK(Get16(e, 3) <= 63500 && (level <= 15 || Get16(e, 3) == 63500));
      CHECK((Get16(e, 8) == 0 && Get16(e, 10) == 0) == (level <= 15));
    }
  }
  {
    FigureEdit edit;
    SetLevel(edit, 99);
    CHECK(LevelOf(edit) == 20);
    SetLevel(edit, -3);
    CHECK(LevelOf(edit) == 1 && edit.xp == 0);
  }

  // XP in an extra area the main one doesn't count (its flag is off): another edit must not bring it back.
  {
    FigureData d = Played(16);
    auto m = Get(d, 8, 7);
    m[0x16] = 0x80;
    PutMain(d, 0, m);
    FigureEdit edit = *ReadFigureEdit(d);
    CHECK(edit.xp == 33000);
    edit.hat = 200;
    auto out = WriteFigureEdit(d, edit);
    CHECK(out.has_value());
    if (out) CheckWritten(d, *out, edit);
    edit.xp = 34000;  // just what lies there
    out = WriteFigureEdit(d, edit);
    CHECK(out.has_value());
    if (out) CheckWritten(d, *out, edit);
  }

  // Hats: one place each, by number, the others cleared.
  {
    int count = 0;
    for (int hat = 0; hat <= 400; ++hat) {
      FigureEdit edit = *ReadFigureEdit(played);
      edit.hat = uint16_t(hat);
      const auto out = WriteFigureEdit(played, edit);
      CHECK(out.has_value() == (hat == 0 || HatExists(uint16_t(hat))));
      if (!out) continue;
      ++count;
      CheckWritten(played, *out, edit);
      const auto m = Get(*out, ReadSaveAreas(*out).main[1] == 8 ? 36 : 8, 7);
      const auto e = Get(*out, ReadSaveAreas(*out).extra[0] == 1 ? 17 : 45, 4);
      const int filled = (Get16(m, 0x14) != 0) + (e[5] != 0) + (e[0x0C] != 0) + (e[0x0E] != 0);
      CHECK(filled == (hat ? 1 : 0));
      if (hat) CHECK(hat < 46 ? Get16(m, 0x14) == uint32_t(hat) : hat < 97 ? e[5] == hat : hat < 260 ? e[0x0C] == hat : e[0x0E] == hat - 256);
    }
    CHECK(count == 267);  // the 266 with a name, and none
  }

  // Spyro's Adventure's Heroic Challenges: all or none, only on its and Giants' figures, nothing else touched.
  CHECK(HasHeroicChallenges(16) && HasHeroicChallenges(28) && HasHeroicChallenges(404));
  CHECK(HasHeroicChallenges(100) && HasHeroicChallenges(115));
  CHECK(!HasHeroicChallenges(457) && !HasHeroicChallenges(200) && !HasHeroicChallenges(2003));
  {
    const FigureData d = Played(16);
    const FigureEdit now = *ReadFigureEdit(d);
    CHECK(now.heroic == 0x0105);
    for (const uint32_t bits : {kAllHeroicChallenges, 0u}) {
      FigureEdit edit = now;
      edit.heroic = bits;
      const auto out = WriteFigureEdit(d, edit);
      CHECK(out.has_value());
      if (!out) continue;
      CheckWritten(d, *out, edit);
      auto before = Get(d, 8, 7), after = Get(*out, 36, 7);
      CHECK(after[0x46] == uint8_t(bits) && after[0x47] == uint8_t(bits) && after[0x48] == uint8_t(bits) && after[0x49] == uint8_t(bits));
      // Its number, the three checksums and the four bytes are all that differs; the extra pair isn't written.
      for (const size_t at : {0x09, 0x0A, 0x0B, 0x0E, 0x0F, 0x46, 0x47, 0x48, 0x49}) before[at] = after[at] = 0;
      CHECK(before == after);
      CHECK(SameBlocks(d, *out, 17, 4) && SameBlocks(d, *out, 45, 4));
    }
    // Giants' own the same way, in the other pair; the main areas stay.
    for (const uint16_t id : {uint16_t(16), uint16_t(100)}) {
      const FigureData g = Played(id);
      CHECK(ReadFigureEdit(g)->giants_heroic == 0x800201);
      for (const uint32_t bits : {kAllGiantsHeroicChallenges, 0u}) {
        FigureEdit edit = *ReadFigureEdit(g);
        edit.giants_heroic = bits;
        const auto out = WriteFigureEdit(g, edit);
        CHECK(out.has_value());
        if (!out) continue;
        CheckWritten(g, *out, edit);
        auto before = Get(g, 45, 4), after = Get(*out, 17, 4);
        CHECK(after[0x14] == uint8_t(bits) && after[0x15] == uint8_t(bits) && after[0x16] == uint8_t(bits));
        for (const size_t at : {0x00, 0x01, 0x02, 0x14, 0x15, 0x16}) before[at] = after[at] = 0;
        CHECK(before == after);
        CHECK(SameBlocks(g, *out, 8, 7) && SameBlocks(g, *out, 36, 7));
      }
    }
    FigureEdit some = now;
    some.giants_heroic = 0x800203;
    CHECK(!WriteFigureEdit(d, some));
    some = now;
    some.heroic = 0x0107;
    CHECK(!WriteFigureEdit(d, some));
    some = *ReadFigureEdit(played);
    some.heroic = kAllHeroicChallenges;
    CHECK(!WriteFigureEdit(played, some));  // a Trap Team Skylander
  }

  // Nicknames.
  CHECK(NicknameFits("") && NicknameFits("Fifteen letters") && !NicknameFits("Sixteen letters!"));
  CHECK(NicknameFits("\xC3\xA4\xC3\xB6\xC3\xBC") && !NicknameFits("a\nb") && !NicknameFits("\xC3") && !NicknameFits("\xF0\x9F\x98\x80"));
  for (const std::string name : {"", "Fifteen letters", "\xC3\x84\xC3\x96 \xE2\x82\xAC", "B"}) {
    FigureEdit edit = *ReadFigureEdit(played);
    edit.nickname = name;
    const auto out = WriteFigureEdit(played, edit);
    CHECK(out.has_value());
    if (out) CheckWritten(played, *out, edit);
  }

  // Outside the limits: refused. What the figure had before may stay.
  {
    const FigureEdit now = *ReadFigureEdit(played);
    const auto refused = [&](auto change) {
      FigureEdit edit = now;
      change(edit);
      return !WriteFigureEdit(played, edit).has_value();
    };
    CHECK(refused([](FigureEdit& e) { e.gold = 65001; }));
    CHECK(refused([](FigureEdit& e) { e.xp = 197501; }));
    CHECK(refused([](FigureEdit& e) { e.path = 3; }));
    CHECK(refused([](FigureEdit& e) { e.path_upgrades[0] = 5; }));   // the second one left out
    CHECK(refused([](FigureEdit& e) { e.path_upgrades[0] = 15; }));  // there is no fourth
    CHECK(refused([](FigureEdit& e) { e.basic = 7; }));              // a path without the basic ones
    CHECK(refused([](FigureEdit& e) { e.basic = 31; }));
    CHECK(refused([](FigureEdit& e) { e.wow_pow = true; }));
    CHECK(refused([](FigureEdit& e) { e.path = 0; }));
    CHECK(refused([](FigureEdit& e) { e.nickname = "Sixteen letters!"; }));

    FigureData odd = played;
    auto m = Get(odd, 8, 7);
    Put16(m, 0x03, 65535);
    Put16(m, 0x10, 0x200);  // a Soul Gem bought first, nothing else
    PutMain(odd, 0, m);
    FigureEdit edit = *ReadFigureEdit(odd);
    CHECK(edit.gold == 65535 && edit.soul_gem && edit.basic == 0);
    edit.nickname = "Odd";
    const auto out = WriteFigureEdit(odd, edit);
    CHECK(out.has_value());
    if (out) CheckWritten(odd, *out, edit);
  }

  // A Swapper's half: its own bits, no hat, no nickname, no Wow Pow.
  {
    FigureData d = Blank(2003, 8192);
    CHECK(CreateFigureSaveArea(d, 0, 0));
    FigureEdit edit = *ReadFigureEdit(d);
    SetUpgrade(edit, half, UpgradeRow::kPath2, 1, true);
    SetUpgrade(edit, half, UpgradeRow::kSoulGem, 0, true);
    SetUpgrade(edit, half, UpgradeRow::kWowPow, 0, true);
    CHECK(edit.basic == 7 && edit.path == 2 && edit.path_upgrades[1] == 3 && edit.soul_gem && !edit.wow_pow);
    const auto out = WriteFigureEdit(d, edit);
    CHECK(out.has_value());
    if (out) {
      CheckWritten(d, *out, edit);
      CHECK(Get16(Get(*out, 8, 7), 0x10) == (0x3 | 0x1C | 0x60 | 0x80));
    }
    edit.hat = 5;
    CHECK(!WriteFigureEdit(d, edit));
    edit.hat = 0;
    edit.nickname = "A";
    CHECK(!WriteFigureEdit(d, edit));
  }

  // The rules between the upgrades.
  {
    FigureEdit e;
    SetUpgrade(e, whole, UpgradeRow::kBasic, 2, true);
    CHECK(e.basic == 7 && e.path == 0);
    SetUpgrade(e, whole, UpgradeRow::kPath1, 1, true);
    CHECK(e.basic == 15 && e.path == 1 && e.path_upgrades[0] == 3);
    SetUpgrade(e, whole, UpgradeRow::kPath2, 0, true);
    CHECK(e.path == 2 && e.path_upgrades[0] == 3 && e.path_upgrades[1] == 1);
    CHECK(HasUpgrade(e, UpgradeRow::kPath1, 1) && !HasUpgrade(e, UpgradeRow::kPath1, 2) && HasUpgrade(e, UpgradeRow::kBasic, 3));
    SetUpgrade(e, whole, UpgradeRow::kWowPow, 0, true);
    CHECK(e.soul_gem && e.wow_pow);
    SetUpgrade(e, whole, UpgradeRow::kSoulGem, 0, false);
    CHECK(!e.soul_gem && !e.wow_pow && e.path == 2);
    SetUpgrade(e, whole, UpgradeRow::kSoulGem, 0, true);
    SetUpgrade(e, whole, UpgradeRow::kBasic, 1, false);
    CHECK(e.basic == 1 && e.path == 0 && e.path_upgrades[0] == 0 && e.path_upgrades[1] == 0 && !e.soul_gem);
    SetUpgrade(e, whole, UpgradeRow::kBasic, 4, true);
    SetUpgrade(e, whole, UpgradeRow::kPath1, 3, true);
    CHECK(e.basic == 1 && e.path == 0);
  }

  // Any steps, one save after the other on the same figure: always written, always read back.
  std::mt19937 random(20261225);
  const auto pick = [&](int n) { return int(random() % uint32_t(n)); };
  for (const uint16_t id : {uint16_t(16), uint16_t(457), uint16_t(1003), uint16_t(3400)}) {
    const UpgradeLayout layout = UpgradeLayoutOf(id);
    FigureData d = Blank(id);
    CHECK(WhyNotEditable(d) == EditRefusal::kNone);
    for (int round = 0; round < 300; ++round) {
      FigureEdit edit = *ReadFigureEdit(d);
      for (int step = pick(4); step >= 0; --step) {
        switch (pick(layout.half ? 4 : 6)) {
          case 0: SetLevel(edit, 1 + pick(20)); break;
          case 1: edit.gold = uint16_t(pick(65001)); break;
          case 2: SetPath(edit, layout, pick(3)); break;
          case 3: SetUpgrade(edit, layout, UpgradeRow(pick(5)), pick(4), pick(3) != 0); break;
          case 4: edit.hat = uint16_t(1 + pick(46)); break;
          case 5: edit.nickname = std::string(size_t(pick(16)), char('A' + pick(26))); break;
        }
      }
      const SaveAreas was = ReadSaveAreas(d);
      const auto out = WriteFigureEdit(d, edit);
      CHECK(out.has_value());
      if (!out) break;
      CheckWritten(d, *out, edit);
      const SaveAreas is = ReadSaveAreas(*out);
      // At most one area of a pair is written at a time.
      CHECK(!(was.main[0] != is.main[0] && was.main[1] != is.main[1]));
      CHECK(!(was.extra[0] != is.extra[0] && was.extra[1] != is.extra[1]));
      d = *out;
    }
  }
  return Finish("figure_edit");
}
