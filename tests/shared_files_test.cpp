// Shared progress with files (portal/shared_files.h), on figures made here in a folder of the test's own.
#include <algorithm>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include "portal/figure_crypto.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/figures_folder_use.h"
#include "portal/shared_files.h"
#include "portal/shared_progress.h"
#include "test_util.h"

using namespace skylanders::portal;
namespace fs = std::filesystem;

namespace {

constexpr uint16_t kSpyro = 16, kLegendarySpyro = 416, kEruptor = 9, kSeries2 = 0x1801;

FigureData Made(uint16_t id, uint16_t variant, uint8_t serial, uint32_t xp, uint16_t gold) {
  FigureData d = CreateBlankFigure(id, variant, {serial, 0x22, 0x33, 0xAB});
  CHECK(CreateFigureSaveArea(d, gold, xp));
  return d;
}
// The figure as made by Made, with a play time (+0x05 of its one save area, from block 0x24 on).
FigureData WithPlayTime(FigureData d, uint32_t seconds) {
  auto head = DecryptFigureBlock(d, 0x24);
  CHECK(head.has_value());
  if (!head) return d;
  for (int i = 0; i < 4; ++i) (*head)[0x05 + i] = uint8_t(seconds >> (8 * i));
  (*head)[0x0E] = 5;  // the header's checksum counts itself as 05 00
  (*head)[0x0F] = 0;
  const uint16_t sum = FigureCrc16(head->data(), head->size());
  (*head)[0x0E] = uint8_t(sum);
  (*head)[0x0F] = uint8_t(sum >> 8);
  const auto block = EncryptFigureBlock(d, 0x24, *head);
  CHECK(block.has_value());
  if (block) std::copy(block->begin(), block->end(), d.begin() + 0x24 * kBlockSize);
  return d;
}
void Put(const fs::path& path, const FigureData& d) {
  fs::create_directories(path.parent_path());
  CHECK(SaveFigureFileAtomic(path, d));
}
std::optional<FigureStats> Stats(const fs::path& path) {
  const auto d = LoadFigureFile(path);
  return d ? ParseFigureStats(*d) : std::nullopt;
}
uint32_t Xp(const fs::path& path) { return Stats(path) ? Stats(path)->xp : 0; }
uint32_t Gold(const fs::path& path) { return Stats(path) ? Stats(path)->gold : 0; }
std::string Text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
void Write(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream(path, std::ios::binary) << text;
}
size_t FilesUnder(const fs::path& dir) {
  size_t n = 0;
  std::error_code ec;
  for (fs::recursive_directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) n += it->is_regular_file();
  return n;
}

// A profile of its own: Figures and, next to it, Backups.
struct Profile {
  fs::path root, figures, series1, series2, legendary;
  explicit Profile(const fs::path& base, const std::string& name)
      : root(base / name), figures(root / "Figures"), series1(figures / "Spyros Adventure" / "Spyro.dump"),
        series2(figures / "Giants" / "Spyro (Series 2).dump"), legendary(figures / "Spyros Adventure" / "Legendary Spyro.dump") {
    fs::create_directories(figures);
  }
  ShareOptions Options() const {
    ShareOptions options;
    options.figures_dir = figures;
    return options;
  }
  fs::path Notes() const { return SharedNotesFile(figures); }
  fs::path Copies() const { return root / "Backups" / "Shared progress"; }
  fs::path Changes() const { return root / "Backups" / "Shared progress changes"; }
};

}  // namespace

int main() {
  const fs::path base = fs::temp_directory_path() /
                        ("shared_files_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

  // The notes: what is written comes back; a text that isn't whole is damaged, a newer version's notes are nobody's here.
  {
    SharedNotes notes;
    SharedProgress p;
    p.xp = 96000;
    p.gold = 4321;
    p.path = 2;
    p.upgrades = 0x23C;
    p.path_upgrades = {7, 1};
    p.wow_pows = 6;
    p.heroic = 0x80000103;
    p.giants_heroic = 0x800205;
    SharedProgress look = p;
    look.look.hats = {1, 2, 3, 4};
    look.look.nickname[31] = 0xFE;
    const std::string umlauts = "Eigene/S\xC3\xBC\xC3\x9F.dump";
    notes.characters[kSpyro] = p;
    notes.files["Giants/Spyro (Series 2).dump"] = {kSpyro, 0xAB332201, p, std::nullopt, false, 7200};
    notes.files[umlauts] = {kSpyro, 5, std::nullopt, look, false};
    notes.files["b.dump"] = {kSpyro, 6, std::nullopt, std::nullopt, true};
    const std::string text = SharedNotesText(notes);
    const auto back = ParseSharedNotes(text);
    REQUIRE_OR_RETURN(back.has_value());
    CHECK(SharedNotesText(*back) == text);
    CHECK(back->characters.size() == 1 && back->characters.at(kSpyro) == p && back->files.size() == 3);
    CHECK(back->files.at(umlauts).target == look && !back->files.at(umlauts).counted);
    CHECK(back->files.at("b.dump").left_out && back->files.at("Giants/Spyro (Series 2).dump").seconds == 7200);
    bool damaged = true;
    CHECK(!ParseSharedNotes("shared progress 2\n", &damaged) && !damaged);
    for (const std::string& line : {"figure 16 zz 0 - - c.dump", "figure 16 1 0 1/2 - d.dump", "skylander 9 1/2/9/0/0/0/0/0/0"}) {
      CHECK(!ParseSharedNotes(text + line + "\n", &damaged) && damaged);
    }
    CHECK(ParseSharedNotes(text + "something new\n", &damaged) && !damaged);
    std::string zeros = text;
    zeros.replace(text.size() / 2, 20, 20, '\0');
    for (const std::string& bad : {std::string(), std::string(64, '\0'), text.substr(0, text.size() / 2),
                                   text.substr(0, text.size() - 4), zeros}) {
      CHECK(!ParseSharedNotes(bad, &damaged) && damaged);
    }
  }

  // Which files take part.
  {
    const FigureData d = Made(kSpyro, 0, 0x11, 1, 1);  // serial AB332211
    CHECK(IsSharedFile(base / "Spyros Adventure" / "Spyro.dump", d, base));
    CHECK(IsSharedFile(base / "Spyro.sky", d, base));
    CHECK(!IsSharedFile(base / "real" / "Spyro.dump", d, base));
    CHECK(!IsSharedFile(base / "Real" / "x" / "Spyro.dump", d, base));
    CHECK(!IsSharedFile(base / "Spyro AB332211.dump", d, base));
    CHECK(!IsSharedFile(base / "Spyro ab332211 before (2).dump", d, base));
    CHECK(IsSharedFile(base / "Spyro AB332212.dump", d, base));
    CHECK(!IsSharedFile(base / "Spyro.txt", d, base));
    CHECK(!IsSharedFile(base.parent_path() / "Spyro.dump", d, base));
    CHECK(!IsSharedFile(base / "Spyro.dump", FigureData{}, base));
  }

  // The folder's locks: one alone, two not, and the notes to one at a time.
  {
    const Profile p(base, "locks");
    FiguresFolderUse one(p.figures);
    CHECK(one.Joined() && one.LockNotes({}) && one.Alone());
    one.AllowOthers();
    {
      FiguresFolderUse two(p.figures);
      CHECK(two.Joined() && !two.LockNotes({}));
      CHECK(!one.Alone() && one.Joined());
      one.UnlockNotes();
      CHECK(two.LockNotes({}) && !two.Alone());
      two.UnlockNotes();
    }
    CHECK(one.LockNotes({}) && one.Alone());
    one.AllowOthers();
    one.UnlockNotes();
    // Locked for longer than it waited: it gets its place later.
    CHECK(one.LockNotes({}) && one.Alone());
    FiguresFolderUse late(p.figures);
    CHECK(!late.Joined() && !late.Join({}));
    one.AllowOthers();
    one.UnlockNotes();
    CHECK(late.Join({}) && late.Joined() && one.LockNotes({}) && !one.Alone());
    one.UnlockNotes();
    CHECK(!FiguresFolderUse(p.figures / "not there").Joined());
    // A folder made after the game's start: the next try has it.
    FiguresFolderUse early(p.figures / "made later");
    CHECK(!early.Joined() && !early.Join(std::chrono::milliseconds(0)));
    fs::create_directories(p.figures / "made later");
    CHECK(early.Join(std::chrono::milliseconds(0)) && early.Joined());
    CHECK(!FiguresFolderUse(fs::path()).Joined());
  }

  // From the first time on: only the file going on changes, its copy is kept for good, gold counts by what was gained and
  // spent, and nothing is written twice.
  {
    const Profile p(base, "play");
    const fs::path eruptor = p.figures / "Eruptor.dump";
    Put(p.series1, Made(kSpyro, 0, 1, 5000, 3000));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 800, 100));
    Put(p.legendary, CreateBlankFigure(kLegendarySpyro, 0, {3, 3, 3, 3}));
    Put(eruptor, Made(kEruptor, 0, 4, 9000, 9000));
    const FigureData series1 = *LoadFigureFile(p.series1), series2 = *LoadFigureFile(p.series2);
    ShareOptions options = p.Options();
    FiguresFolderUse use(p.figures);

    ShareReport r = ShareInto(p.series2, use, options);
    CHECK(r.result == ShareResult::kChanged && r.versions == 3);
    CHECK(r.before && r.before->xp == 800 && r.now && r.now->xp == 5000 && r.now->gold == 3000);
    CHECK(Xp(p.series2) == 5000 && Gold(p.series2) == 3000 && r.written == LoadFigureFile(p.series2));
    CHECK(LoadFigureFile(p.series1) == series1);
    CHECK(Xp(eruptor) == 9000 && !Stats(p.legendary));
    CHECK(FilesUnder(p.Changes()) == 0 && FilesUnder(p.Copies()) == 1);
    const auto copies = ListFigureBackups(SharedFirstCopyDir(p.series2, p.figures));
    CHECK(copies.size() == 1 && LoadFigureFile(copies[0]) == series2);
    CHECK(SharedFirstCopyDir(p.series2, p.figures) == p.Copies() / "Giants" / "Spyro (Series 2)");

    const std::string notes = Text(p.Notes());
    r = ShareInto(p.series2, use, options);
    CHECK(r.result == ShareResult::kUpToDate && !r.written && Text(p.Notes()) == notes);

    // Played: 200 XP and 50 gold more, 2000 spent. Series 1 gets it, with its own copy first.
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5200, 1050));
    r = ShareInto(p.series1, use, options);
    CHECK(r.result == ShareResult::kChanged && Xp(p.series1) == 5200 && Gold(p.series1) == 1050);
    CHECK(FilesUnder(p.Copies()) == 2 && FilesUnder(p.Changes()) == 0);
    // A figure never played gets it too.
    r = ShareInto(p.legendary, use, options);
    CHECK(r.result == ShareResult::kChanged && !r.before && Xp(p.legendary) == 5200 && Gold(p.legendary) == 1050);
    const FigureData legendary = *LoadFigureFile(p.legendary);
    // Two versions played before the third goes on: both amounts count.
    Put(p.series1, Made(kSpyro, 0, 1, 5300, 1150));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5250, 1000));
    CHECK(ShareInto(p.legendary, use, options).result == ShareResult::kChanged);
    CHECK(Xp(p.legendary) == 5300 && Gold(p.legendary) == 1100);
    // Changed before: among the later copies now, not a second first one.
    CHECK(FilesUnder(p.Copies()) == 3 && FilesUnder(p.Changes()) == 1);
    SharedCopies copied = ListSharedCopies(p.legendary, p.figures);
    CHECK(copied.changes.size() == 1 && LoadFigureFile(copied.changes[0]) == legendary);
    CHECK(copied.first.parent_path() == SharedFirstCopyDir(p.legendary, p.figures));
    CHECK(Gold(p.series1) == 1150 && Gold(p.series2) == 1000);
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kChanged && Gold(p.series1) == 1100);
    CHECK(ShareInto(p.series2, use, options).result == ShareResult::kChanged && Gold(p.series2) == 1100);

    // Reset in the game: it gets the progress back and takes nothing from the others.
    Put(p.series1, Made(kSpyro, 0, 1, 0, 0));
    CHECK(ShareInto(p.series2, use, options).result == ShareResult::kUpToDate && Gold(p.series2) == 1100);
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kChanged);
    CHECK(Xp(p.series1) == 5300 && Gold(p.series1) == 1100);

    // Moved to another folder: still the same one, so the gold it has isn't new gold.
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5300, 100));
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kChanged && Gold(p.series1) == 100);
    const fs::path moved = p.figures / "Mine" / "Legendary.dump";
    fs::create_directories(moved.parent_path());
    fs::rename(p.legendary, moved);
    CHECK(ShareInto(moved, use, options).result == ShareResult::kChanged && Gold(moved) == 100);
    // Its first copy is still the one of the old name.
    CHECK(FilesUnder(p.Copies()) == 3 && ListSharedCopies(moved, p.figures).first == copied.first);
    CHECK(Text(p.Notes()).find("Legendary Spyro.dump") == std::string::npos);
    // Another toy under a known name is a new one.
    Put(p.series1, Made(kSpyro, 0, 77, 10, 5));
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kChanged && Xp(p.series1) == 5300);
    // And has a first copy of its own, next to the other's.
    CHECK(FilesUnder(p.Copies()) == 4 && Xp(ListSharedCopies(p.series1, p.figures).first) == 10);

    // Alone, not there, on the portal, another game.
    CHECK(ShareInto(eruptor, use, options).result == ShareResult::kNothing);
    CHECK(ShareInto(p.figures / "none.dump", use, options).result == ShareResult::kNothing);
    Put(p.series1, Made(kSpyro, 0, 77, 10, 5));
    const FigureData low = *LoadFigureFile(p.series1);
    options.in_use = {p.figures / "Spyros Adventure" / "." / "Spyro.dump"};
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kInUse);
    options.in_use.clear();
    {
      const std::string as_it_was = Text(p.Notes());
      FiguresFolderUse other(p.figures);
      CHECK(ShareInto(p.series1, use, options).result == ShareResult::kOtherGame);
      CHECK(Text(p.Notes()) == as_it_was);
    }
    CHECK(LoadFigureFile(p.series1) == low);
    // A newer version's notes are left alone, and so are the figures.
    Write(p.Notes(), "shared progress 2\n");
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kFailed);
    CHECK(LoadFigureFile(p.series1) == low && Text(p.Notes()) == "shared progress 2\n");
    // Without notes it is the first time again: the higher amounts.
    fs::remove(p.Notes());
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kChanged && Gold(p.series1) == 100);
  }

  // Copies of real toys neither get nor give.
  {
    const Profile p(base, "real");
    const FigureData toy = Made(kSpyro, kSeries2, 0x10, 30000, 30000);
    const fs::path copy = p.figures / "real" / "Spyro AB332210.dump", carried_off = p.figures / "Giants" / "Spyro AB332210.dump";
    Put(copy, toy);
    Put(carried_off, toy);
    Put(p.series1, Made(kSpyro, 0, 1, 100, 100));
    FiguresFolderUse use(p.figures);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kNothing);
    Put(p.series2, Made(kSpyro, kSeries2, 2, 200, 200));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Xp(p.series1) == 200);
    CHECK(ShareInto(copy, use, p.Options()).result == ShareResult::kNothing);
    CHECK(ShareInto(carried_off, use, p.Options()).result == ShareResult::kNothing);
    CHECK(LoadFigureFile(copy) == toy && LoadFigureFile(carried_off) == toy);
  }

  // No copy, no change.
  {
    const Profile p(base, "nocopy");
    Put(p.series1, Made(kSpyro, 0, 1, 100, 100));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 200, 200));
    Write(p.Copies(), "a file where the folder should be");
    const FigureData before = *LoadFigureFile(p.series1);
    FiguresFolderUse use(p.figures);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kNoCopy);
    CHECK(LoadFigureFile(p.series1) == before && !fs::exists(p.Notes()));
  }

  // Stopped in the middle: the note says what was to come, and the gold counts once, whether the figure was replaced or not
  // and whether a game went on with it or not.
  for (const bool replaced : {false, true}) {
    for (const bool played_on : {false, true}) {
      const Profile p(base, std::string("crash") + (replaced ? "1" : "0") + (played_on ? "1" : "0"));
      const std::string key = "Spyros Adventure/Spyro.dump";
      Put(p.series1, Made(kSpyro, 0, 1, 5000, 1000));
      Put(p.series2, Made(kSpyro, kSeries2, 2, 5000, 1000));
      FiguresFolderUse use(p.figures);
      CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kUpToDate);
      Put(p.series2, Made(kSpyro, kSeries2, 2, 5600, 1300));  // 300 found
      Put(p.series1, Made(kSpyro, 0, 1, 5000, 900));          // 100 spent
      const FigureData old = *LoadFigureFile(p.series1);
      CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Gold(p.series1) == 1200);
      auto notes = ParseSharedNotes(Text(p.Notes()));
      REQUIRE_OR_RETURN(notes.has_value() && notes->files.contains(key));
      SharedNotes::File& note = notes->files.at(key);
      SharedProgress had;
      CHECK(ReadSharedProgress(old, had) == SharedState::kOk);
      note.target = note.counted;
      note.counted = had;
      Write(p.Notes(), SharedNotesText(*notes));
      if (!replaced) Put(p.series1, old);
      const uint32_t found = played_on ? 40 : 0;
      if (played_on) Put(p.series1, Made(kSpyro, 0, 1, replaced ? 5700 : 5100, uint16_t((replaced ? 1200 : 900) + found)));
      CHECK(ShareInto(p.series2, use, p.Options()).result == ShareResult::kChanged);
      CHECK(Gold(p.series2) == 1200 + found);
      ShareInto(p.series1, use, p.Options());
      CHECK(Gold(p.series1) == 1200 + found && Xp(p.series1) == Xp(p.series2));
      notes = ParseSharedNotes(Text(p.Notes()));
      CHECK(notes && notes->files.contains(key) && !notes->files.at(key).target);
    }
  }

#ifdef _WIN32
  // The same for real: another program holds the figure, so the change stops after the note.
  {
    const Profile p(base, "held");
    Put(p.series1, Made(kSpyro, 0, 1, 5000, 1000));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5000, 1000));
    FiguresFolderUse use(p.figures);
    ShareInto(p.series1, use, p.Options());
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5600, 1300));
    const FigureData before = *LoadFigureFile(p.series1);
    const HANDLE held = CreateFileW(p.series1.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(held != INVALID_HANDLE_VALUE);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kFailed);
    CloseHandle(held);
    CHECK(LoadFigureFile(p.series1) == before);
    const auto notes = ParseSharedNotes(Text(p.Notes()));
    // The note says again what the figure has.
    REQUIRE_OR_RETURN(notes && notes->files.contains("Spyros Adventure/Spyro.dump"));
    const SharedNotes::File& note = notes->files.at("Spyros Adventure/Spyro.dump");
    CHECK(!note.target && note.counted && note.counted->xp == 5000 && note.counted->gold == 1000);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Gold(p.series1) == 1300);
    CHECK(FilesUnder(p.Copies()) == 1);
  }
#endif

  // Restored from a backup: out until everybody is taken in again; the menu shows it as it is, the others as they would be.
  {
    const Profile p(base, "restored");
    Put(p.series1, Made(kSpyro, 0, 1, 5000, 1000));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9000, 2000));
    Put(p.legendary, Made(kLegendarySpyro, 0, 3, 100, 10));
    FiguresFolderUse use(p.figures);
    CHECK(LeaveOutOfSharedProgress(p.series1, use, p.figures) && !fs::exists(p.Notes()));  // nothing shared yet
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged);
    Put(p.series1, Made(kSpyro, 0, 1, 300, 30));
    const FigureData restored = *LoadFigureFile(p.series1);
    CHECK(!IsLeftOutOfSharedProgress(p.series1, p.figures));
    CHECK(LeaveOutOfSharedProgress(p.series1, use, p.figures) && IsLeftOutOfSharedProgress(p.series1, p.figures));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kLeftOut);
    CHECK(LoadFigureFile(p.series1) == restored);
    CHECK(ShareInto(p.legendary, use, p.Options()).result == ShareResult::kChanged && Gold(p.legendary) == 2000);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kLeftOut);  // still, after the notes were written anew

    Put(p.legendary, Made(kLegendarySpyro, 0, 3, 9500, 2500));
    const FigureData legendary = *LoadFigureFile(p.legendary);
    const std::string notes = Text(p.Notes());
    const auto show = [&] {
      std::vector<SharedView> views;
      for (const fs::path& f : {p.series1, p.series2, p.legendary}) views.push_back({f, *LoadFigureFile(f)});
      ShowShared(views, p.figures);
      return views;
    };
    std::vector<SharedView> views = show();
    CHECK(!views[0].changed && views[0].data == restored);
    CHECK(views[1].changed && ParseFigureStats(views[1].data)->xp == 9500 && ParseFigureStats(views[1].data)->gold == 2500);
    CHECK(!views[2].changed);
    CHECK(Text(p.Notes()) == notes && LoadFigureFile(p.legendary) == legendary && Xp(p.series2) == 9000);

    CHECK(TakeBackIntoSharedProgress(p.series1, use, p.figures) && !IsLeftOutOfSharedProgress(p.series1, p.figures));
    views = show();
    CHECK(views[0].changed && ParseFigureStats(views[0].data)->xp == 9500);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged);
    CHECK(Xp(p.series1) == 9500 && Gold(p.series1) == 2500);
  }

  // Restored with the setting on, before anything was shared: it keeps its own all the same.
  {
    const Profile p(base, "restored_first");
    Put(p.series1, Made(kSpyro, 0, 1, 300, 30));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9000, 2000));
    FiguresFolderUse use(p.figures);
    CHECK(LeaveOutOfSharedProgress(p.series1, use, p.figures, true) && IsLeftOutOfSharedProgress(p.series1, p.figures));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kLeftOut && Xp(p.series1) == 300);
  }
  // The same from the launcher, which says whether a game has the setting on.
  {
    const Profile p(base, "launcher_first");
    Put(p.series1, Made(kSpyro, 0, 1, 300, 30));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9000, 2000));
    Put(p.legendary, Made(kLegendarySpyro, 0, 3, 100, 10));
    const std::vector<fs::path> back = {p.series1};
    CHECK(LeaveOutOfSharedProgress(back, p.figures) && !fs::exists(p.Notes()));
    CHECK(LeaveOutOfSharedProgress(back, p.figures, true) && IsLeftOutOfSharedProgress(p.series1, p.figures));
    FiguresFolderUse use(p.figures);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kLeftOut && Xp(p.series1) == 300);
    // The others share as if it weren't there.
    const ShareReport r = ShareInto(p.legendary, use, p.Options());
    CHECK(r.result == ShareResult::kChanged && r.versions == 2 && Xp(p.legendary) == 9000);
    CHECK(IsLeftOutOfSharedProgress(p.series1, p.figures));
  }

  // Damaged notes: nothing is shared and nothing written, also no figure left out, until they are gone.
  {
    const Profile p(base, "damaged");
    Put(p.series1, Made(kSpyro, 0, 1, 300, 30));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9000, 2000));
    FiguresFolderUse use(p.figures);
    CHECK(ShareInto(p.series2, use, p.Options()).result == ShareResult::kUpToDate);
    const std::string half = Text(p.Notes()).substr(0, 60);
    Write(p.Notes(), half);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kNotesDamaged && Xp(p.series1) == 300);
    CHECK(!LeaveOutOfSharedProgress(p.series1, use, p.figures) && !ShareOnlyThis(p.series1, use, p.figures));
    CHECK(Text(p.Notes()) == half);
    fs::remove(p.Notes());
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Xp(p.series1) == 9000);
  }

  // Start over from one figure: the others give nothing more, whichever goes on first, until they have its progress.
  {
    const Profile p(base, "start_over");
    Put(p.series1, Made(kSpyro, 0, 1, 5000, 1000));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9000, 2000));
    Put(p.legendary, Made(kLegendarySpyro, 0, 3, 100, 10));
    FiguresFolderUse use(p.figures);
    CHECK(!IsSharedSkylander(p.series1, p.figures));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Xp(p.series1) == 9000);
    CHECK(IsSharedSkylander(p.legendary, p.figures));
    Put(p.series1, Made(kSpyro, 0, 1, 0, 0));
    CHECK(LeaveOutOfSharedProgress(p.series1, use, p.figures));
    CHECK(ShareOnlyThis(p.series1, use, p.figures) && !IsLeftOutOfSharedProgress(p.series1, p.figures));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kUpToDate && Xp(p.series1) == 0);
    CHECK(Xp(p.series2) == 9000);
    Put(p.series1, Made(kSpyro, 0, 1, 250, 40));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kUpToDate);
    // Series 2 was on a portal meanwhile and goes on from what it had: still nothing.
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9500, 2500));
    CHECK(ShareInto(p.legendary, use, p.Options()).result == ShareResult::kChanged);
    CHECK(Xp(p.legendary) == 250 && Gold(p.legendary) == 40);
#ifdef _WIN32
    const HANDLE held = CreateFileW(p.series2.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    CHECK(ShareInto(p.series2, use, p.Options()).result == ShareResult::kFailed);
    CloseHandle(held);
#endif
    const FigureData had = *LoadFigureFile(p.series2);
    CHECK(ShareInto(p.series2, use, p.Options()).result == ShareResult::kChanged);
    CHECK(Xp(p.series2) == 250 && Gold(p.series2) == 40);
    CHECK(LoadFigureFile(ListSharedCopies(p.series2, p.figures).first) == had);
    // From then on as always.
    Put(p.series2, Made(kSpyro, kSeries2, 2, 400, 30));
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged);
    CHECK(Xp(p.series1) == 400 && Gold(p.series1) == 30);
  }

  // Started over at a level cap, then an older file comes back: its play time tells, right from the first time on.
  {
    const Profile p(base, "start_over_older");
    const auto played = [](uint16_t gold, uint32_t seconds) {
      return WithPlayTime(Made(kSpyro, 0, 1, 33000, gold), seconds);
    };
    Put(p.series1, played(5000, 90000));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 33000, 9000));
    FiguresFolderUse use(p.figures);
    CHECK(ShareOnlyThis(p.series1, use, p.figures));
    const auto notes = ParseSharedNotes(Text(p.Notes()));
    CHECK(notes && notes->files.at("Spyros Adventure/Spyro.dump").seconds == 90000);
    Put(p.series1, played(1000, 40000));
    CHECK(ShareInto(p.series2, use, p.Options()).result == ShareResult::kChanged && Gold(p.series2) == 5000);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Gold(p.series1) == 5000);
  }

  // Many changes: the first copy stays, of the later ones the last ten, and two within a second are two.
  {
    const Profile p(base, "many");
    Put(p.series1, Made(kSpyro, 0, 1, 100, 1));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 200, 2));
    const FigureData at_first = *LoadFigureFile(p.series1);
    FiguresFolderUse use(p.figures);
    for (uint32_t i = 0; i < 14; ++i) {
      Put(p.series2, Made(kSpyro, kSeries2, 2, 200 + i, uint16_t(2 + i)));
      CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged && Xp(p.series1) == 200 + i);
    }
    const SharedCopies copies = ListSharedCopies(p.series1, p.figures);
    CHECK(LoadFigureFile(copies.first) == at_first && copies.changes.size() == size_t(kFigureBackups));
    CHECK(FilesUnder(p.root / "Backups" / "Figures") == 0);
  }

  // The launcher puts figures back, with no place in the folder of its own: nothing is made where nobody shares, and then
  // both figures are out and stay as they are, one that begins anew too. Also while a game runs on the folder.
  {
    const Profile p(base, "launcher");
    Put(p.series1, Made(kSpyro, 0, 1, 5000, 1000));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 9000, 2000));
    Put(p.legendary, Made(kLegendarySpyro, 0, 3, 100, 10));
    const std::vector<fs::path> back = {p.series1, p.legendary};
    CHECK(LeaveOutOfSharedProgress(back, p.figures) && FilesUnder(p.figures) == 3);
    FiguresFolderUse use(p.figures);
    CHECK(ShareInto(p.series1, use, p.Options()).result == ShareResult::kChanged);
    CHECK(ShareInto(p.legendary, use, p.Options()).result == ShareResult::kChanged);
    Put(p.series1, Made(kSpyro, 0, 1, 300, 30));
    Put(p.legendary, CreateBlankFigure(kLegendarySpyro, 0, {3, 0x22, 0x33, 0xAB}));
    const FigureData old = *LoadFigureFile(p.series1), fresh = *LoadFigureFile(p.legendary);
    CHECK(LeaveOutOfSharedProgress(back, p.figures));
    CHECK(IsLeftOutOfSharedProgress(p.series1, p.figures) && IsLeftOutOfSharedProgress(p.legendary, p.figures));
    CHECK(!IsLeftOutOfSharedProgress(p.series2, p.figures));
    for (const fs::path& file : back) CHECK(ShareInto(file, use, p.Options()).result == ShareResult::kLeftOut);
    CHECK(LoadFigureFile(p.series1) == old && LoadFigureFile(p.legendary) == fresh);
    CHECK(ShareInto(p.series2, use, p.Options()).result == ShareResult::kUpToDate);  // the folder's locks are free again
    CHECK(TakeBackIntoSharedProgress(p.legendary, use, p.figures));
    CHECK(ShareInto(p.legendary, use, p.Options()).result == ShareResult::kChanged && Xp(p.legendary) == 9000);
    // Notes of a newer version stay as they are, and the launcher hears of it.
    const std::string newer = "shared progress 2\n";
    Write(p.Notes(), newer);
    CHECK(!LeaveOutOfSharedProgress(back, p.figures) && Text(p.Notes()) == newer);
  }

  // The remakes' switch reaches the files.
  {
    const Profile p(base, "remakes");
    const fs::path elf = p.figures / "Stealth Elf.dump", remake = p.figures / "Super Shot Stealth Elf.dump";
    Put(elf, Made(26, 0, 1, 5000, 1000));
    Put(remake, Made(3415, 0x4402, 2, 100, 10));
    FiguresFolderUse use(p.figures);
    ShareOptions options = p.Options();
    CHECK(ShareInto(remake, use, options).result == ShareResult::kNothing);
    options.rules.remakes_are_versions = true;
    CHECK(ShareInto(remake, use, options).result == ShareResult::kChanged && Xp(remake) == 5000);
  }

  std::error_code ec;
  fs::remove_all(base, ec);
  return Finish("shared_files");
}
