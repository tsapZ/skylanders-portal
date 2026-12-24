// Shared progress with files (portal/shared_files.h), on figures made here in a folder of the test's own.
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
};

}  // namespace

int main() {
  const fs::path base = fs::temp_directory_path() /
                        ("shared_files_test_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

  // The notes: what is written comes back; a broken line is left out, a newer version's notes are nobody's here.
  {
    SharedNotes notes;
    SharedProgress p;
    p.xp = 96000;
    p.gold = 4321;
    p.path = 2;
    p.upgrades = 0x23C;
    p.path_upgrades = {7, 1};
    p.wow_pows = 6;
    SharedProgress look = p;
    look.look.hats = {1, 2, 3, 4};
    look.look.nickname[31] = 0xFE;
    const std::string umlauts = "Eigene/S\xC3\xBC\xC3\x9F.dump";
    notes.characters[kSpyro] = p;
    notes.files["Giants/Spyro (Series 2).dump"] = {kSpyro, 0xAB332201, p, std::nullopt, false};
    notes.files[umlauts] = {kSpyro, 5, std::nullopt, look, false};
    notes.files["b.dump"] = {kSpyro, 6, std::nullopt, std::nullopt, true};
    const std::string text = SharedNotesText(notes);
    const auto back = ParseSharedNotes(text);
    REQUIRE_OR_RETURN(back.has_value());
    CHECK(SharedNotesText(*back) == text);
    CHECK(back->characters.size() == 1 && back->characters.at(kSpyro) == p && back->files.size() == 3);
    CHECK(back->files.at(umlauts).target == look && !back->files.at(umlauts).counted);
    CHECK(back->files.at("b.dump").left_out);
    const auto some = ParseSharedNotes(text + "figure 16 zz - - c.dump\nfigure 16 1 1/2 - d.dump\nskylander 9 1/2/9/0/0/0/0\nx");
    CHECK(some && SharedNotesText(*some) == text);
    CHECK(!ParseSharedNotes("shared progress 2\n"));
    CHECK(ParseSharedNotes("") && ParseSharedNotes(std::string(64, '\0'))->files.empty());
    CHECK(ParseSharedNotes(text.substr(0, text.size() / 2)).has_value());  // cut off in the middle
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
    CHECK(!FiguresFolderUse(p.figures / "not there").Joined());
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
    std::vector<fs::path> usual;
    ShareOptions options = p.Options();
    options.before_change = [&](const fs::path& f) { usual.push_back(f); };
    FiguresFolderUse use(p.figures);

    ShareReport r = ShareInto(p.series2, use, options);
    CHECK(r.result == ShareResult::kChanged && r.versions == 3);
    CHECK(r.before && r.before->xp == 800 && r.now && r.now->xp == 5000 && r.now->gold == 3000);
    CHECK(Xp(p.series2) == 5000 && Gold(p.series2) == 3000);
    CHECK(LoadFigureFile(p.series1) == series1);
    CHECK(Xp(eruptor) == 9000 && !Stats(p.legendary));
    CHECK(usual.empty() && FilesUnder(p.Copies()) == 1);
    const auto copies = ListFigureBackups(SharedFirstCopyDir(p.series2, p.figures));
    CHECK(copies.size() == 1 && LoadFigureFile(copies[0]) == series2);
    CHECK(SharedFirstCopyDir(p.series2, p.figures) == p.Copies() / "Giants" / "Spyro (Series 2)");

    const std::string notes = Text(p.Notes());
    CHECK(ShareInto(p.series2, use, options).result == ShareResult::kUpToDate && Text(p.Notes()) == notes);

    // Played: 200 XP and 50 gold more, 2000 spent. Series 1 gets it, with its own copy first.
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5200, 1050));
    r = ShareInto(p.series1, use, options);
    CHECK(r.result == ShareResult::kChanged && Xp(p.series1) == 5200 && Gold(p.series1) == 1050);
    CHECK(FilesUnder(p.Copies()) == 2 && usual.empty());
    // A figure never played gets it too.
    r = ShareInto(p.legendary, use, options);
    CHECK(r.result == ShareResult::kChanged && !r.before && Xp(p.legendary) == 5200 && Gold(p.legendary) == 1050);
    // Two versions played before the third goes on: both amounts count.
    Put(p.series1, Made(kSpyro, 0, 1, 5300, 1150));
    Put(p.series2, Made(kSpyro, kSeries2, 2, 5250, 1000));
    CHECK(ShareInto(p.legendary, use, options).result == ShareResult::kChanged);
    CHECK(Xp(p.legendary) == 5300 && Gold(p.legendary) == 1100);
    CHECK(usual == std::vector<fs::path>{p.legendary});  // changed before: the usual backup now, not a second first copy
    CHECK(FilesUnder(p.Copies()) == 3);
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
    CHECK(Text(p.Notes()).find("Legendary Spyro.dump") == std::string::npos);
    // Another toy under a known name is a new one.
    Put(p.series1, Made(kSpyro, 0, 77, 10, 5));
    CHECK(ShareInto(p.series1, use, options).result == ShareResult::kChanged && Xp(p.series1) == 5300);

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
    CHECK(notes && notes->files.contains("Spyros Adventure/Spyro.dump") && notes->files.at("Spyros Adventure/Spyro.dump").target);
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
