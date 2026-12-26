// Shared progress: the cases an independent review of its first version found (2026-12-24). "as read" is what that one did.
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <optional>
#include <string>

#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/figures_folder_use.h"
#include "portal/shared_files.h"
#include "portal/shared_progress.h"
#include "test_util.h"

using namespace skylanders::portal;
namespace fs = std::filesystem;

namespace {

constexpr uint16_t kSpyro = 16, kSeries2 = 0x1801;
constexpr uint32_t kTop = 33000;  // Spyro's Adventure's level 10: every figure at a cap has the same XP

FigureData Made(uint16_t variant, uint8_t serial, uint32_t xp, uint16_t gold) {
  FigureData d = CreateBlankFigure(kSpyro, variant, {serial, 0x22, 0x33, 0xAB});
  CHECK(CreateFigureSaveArea(d, gold, xp));
  return d;
}
void Put(const fs::path& path, const FigureData& d) {
  fs::create_directories(path.parent_path());
  CHECK(SaveFigureFileAtomic(path, d));
}
uint32_t Gold(const fs::path& path) {
  const auto d = LoadFigureFile(path);
  const auto s = d ? ParseFigureStats(*d) : std::nullopt;
  return s ? s->gold : 0;
}
uint32_t Xp(const fs::path& path) {
  const auto d = LoadFigureFile(path);
  const auto s = d ? ParseFigureStats(*d) : std::nullopt;
  return s ? s->xp : 0;
}
std::string Text(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}
void Write(const fs::path& path, const std::string& text) { std::ofstream(path, std::ios::binary) << text; }

struct Profile {
  fs::path figures, s1, s2;
  Profile(const fs::path& base, const char* name)
      : figures(base / name / "Figures"), s1(figures / "SSA" / "Spyro.dump"), s2(figures / "Giants" / "Spyro 2.dump") {
    fs::create_directories(figures);
  }
  ShareOptions Options() const {
    ShareOptions o;
    o.figures_dir = figures;
    return o;
  }
};

}  // namespace

int main() {
  const fs::path base = fs::temp_directory_path() /
                        ("shared_review_" + std::to_string(std::chrono::steady_clock::now().time_since_epoch().count()));

  // A rename that changes only upper and lower case (next75's review, 5): the same figure, so gold spent on another version
  // stays spent, and one that was left out stays out.
  {
    const Profile p(base, "spelling");
    Put(p.s1, Made(0, 1, kTop, 1000));
    Put(p.s2, Made(kSeries2, 2, kTop, 1000));
    FiguresFolderUse use(p.figures);
    ShareInto(p.s1, use, p.Options());
    Put(p.s2, Made(kSeries2, 2, kTop, 100));
    const fs::path renamed = p.figures / "SSA" / "SPYRO.dump";
    fs::rename(p.s1, renamed);
    CHECK(ShareInto(renamed, use, p.Options()).result == ShareResult::kChanged && Gold(renamed) == 100);
    const auto notes = ParseSharedNotes(Text(SharedNotesFile(p.figures)));
    REQUIRE_OR_RETURN(notes);
    CHECK(notes->files.size() == 2 && notes->files.contains("SSA/SPYRO.dump"));
    CHECK(LeaveOutOfSharedProgress(renamed, use, p.figures));
    fs::rename(renamed, p.s1);
    CHECK(IsLeftOutOfSharedProgress(p.s1, p.figures));
    CHECK(ShareInto(p.s1, use, p.Options()).result == ShareResult::kLeftOut);
    CHECK(TakeBackIntoSharedProgress(p.s1, use, p.figures) && !IsLeftOutOfSharedProgress(p.s1, p.figures));
  }

  // Finding 1: the figure couldn't be replaced (or the PC went off after the note), it was played on as it was, and its XP is
  // at the cap. Its 500 found should count; as read, the open note's target is taken for "had" and all versions drop to 1500.
  {
    const Profile p(base, "open_note");
    Put(p.s1, Made(0, 1, kTop, 1000));
    Put(p.s2, Made(kSeries2, 2, kTop, 1000));
    FiguresFolderUse use(p.figures);
    ShareInto(p.s1, use, p.Options());
    Put(p.s2, Made(kSeries2, 2, kTop, 60000));
    const FigureData old = *LoadFigureFile(p.s1);
    SharedProgress had;
    CHECK(ReadSharedProgress(old, had) == SharedState::kOk);
    CHECK(ShareInto(p.s1, use, p.Options()).result == ShareResult::kChanged);
    auto notes = ParseSharedNotes(Text(SharedNotesFile(p.figures)));
    REQUIRE_OR_RETURN(notes && notes->files.contains("SSA/Spyro.dump"));
    SharedNotes::File& note = notes->files.at("SSA/Spyro.dump");
    note.target = note.counted;
    note.counted = had;
    Write(SharedNotesFile(p.figures), SharedNotesText(*notes));
    Put(p.s1, Made(0, 1, kTop, 1500));
    ShareInto(p.s2, use, p.Options());
    CHECK(Gold(p.s2) == 60500);
  }

  // Finding: one note taken over by two files. 50000 spent once, then the file moved to one folder and copied to another.
  {
    const Profile p(base, "two_heirs");
    Put(p.s1, Made(0, 1, kTop, 60000));
    Put(p.s2, Made(kSeries2, 2, kTop, 60000));
    FiguresFolderUse use(p.figures);
    ShareInto(p.s2, use, p.Options());
    Put(p.figures / "New" / "Spyro.dump", Made(0, 1, kTop, 10000));
    Put(p.figures / "Old" / "Spyro.dump", Made(0, 1, kTop, 10000));
    fs::remove(p.s1);
    ShareInto(p.s2, use, p.Options());
    CHECK(Gold(p.s2) == 10000);  // as read: 0
  }

  // Finding: a version whose file can't be read for a moment loses its note; what was spent since comes back.
  {
    const Profile p(base, "unreadable");
    Put(p.s1, Made(0, 1, kTop, 60000));
    Put(p.s2, Made(kSeries2, 2, kTop, 60000));
    FiguresFolderUse use(p.figures);
    ShareInto(p.s1, use, p.Options());
    const FigureData s2 = *LoadFigureFile(p.s2);
    fs::resize_file(p.s2, 512);  // stands for "held by another program": LoadFigureFile says nothing
    Put(p.s1, Made(0, 1, kTop, 500));
    ShareInto(p.s1, use, p.Options());
    Put(p.s2, s2);
    ShareInto(p.s1, use, p.Options());
    CHECK(Gold(p.s1) == 500);  // as read: 60000
  }

  // Finding: notes cut off or zeroed forget who was restored on purpose, and the next time it is raised again.
  {
    const Profile p(base, "left_out");
    Put(p.s1, Made(0, 1, 100, 10));
    Put(p.s2, Made(kSeries2, 2, 9000, 900));
    FiguresFolderUse use(p.figures);
    ShareInto(p.s2, use, p.Options());
    CHECK(LeaveOutOfSharedProgress(p.s1, use, p.figures) && IsLeftOutOfSharedProgress(p.s1, p.figures));
    Write(SharedNotesFile(p.figures), std::string(200, '\0'));
    ShareInto(p.s1, use, p.Options());
    CHECK(Xp(p.s1) == 100);  // as read: 9000
  }

  // Finding: the clock went back (an empty CMOS battery). The new backup sorts first and is deleted at once, yet its path
  // comes back as if it were there.
  {
    const fs::path file = base / "clock" / "Spyro.dump", dir = base / "clock" / "Backups";
    Put(file, Made(0, 1, 5000, 500));
    for (int day = 10; day < 20; ++day) {
      char name[40];
      std::snprintf(name, sizeof(name), "2099-01-%02d 12-00-00.dump", day);
      Put(dir / name, Made(0, 1, 1, 1));
    }
    const fs::path copy = BackUpFigureFile(file, dir);
    CHECK(!copy.empty() && fs::exists(copy));
  }

  // Finding: 1024 zero bytes (a file after a power cut) are id 0, Whirlwind, never played: it is written to as one.
  {
    const Profile p(base, "zeros");
    Put(p.s1, FigureData{});
    FigureData whirlwind = CreateBlankFigure(0, 0, {1, 2, 3, 4});
    CHECK(CreateFigureSaveArea(whirlwind, 100, 5000));
    Put(p.s2, whirlwind);
    FiguresFolderUse use(p.figures);
    CHECK(ShareInto(p.s1, use, p.Options()).result == ShareResult::kNothing && LoadFigureFile(p.s1) == FigureData{});
  }

  std::error_code ec;
  fs::remove_all(base, ec);
  return Finish("shared_files_review");
}
