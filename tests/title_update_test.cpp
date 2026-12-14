// title_update.h: the disc list's update entries, the update folder beside rom\, which exe a disc with an update in
// update\ starts, and what keeps an update's own exe from running. Files with made-up contents in a scratch folder.

#include "xex/title_update.h"

#include <cctype>
#include <chrono>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

#include "xex/xex_verify.h"

namespace fs = std::filesystem;
using namespace skylanders::xex;

static int g_failures = 0;
#define CHECK(cond)                                                        \
  do {                                                                     \
    if (!(cond)) {                                                         \
      std::fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #cond); \
      ++g_failures;                                                        \
    }                                                                      \
  } while (0)

namespace {

const std::string kBase(64, 'a');   // a made-up disc's default.xex
const std::string kOther(64, 'b');  // another copy of the disc

void Write(const fs::path& p, const std::string& bytes) {
  fs::create_directories(p.parent_path());
  std::ofstream(p, std::ios::binary) << bytes;
}

bool Has(const std::string& text, const std::string& part) { return text.find(part) != std::string::npos; }

void TestEntries() {
  const std::string upd(64, 'c');
  const auto list = "0123," + kBase + ",update=game_update.exe@" + kBase + "@" + upd +
                    ", update=bad/name.exe@" + kBase + "@" + upd + ",update=short@" + kBase + "@abc" +
                    ",own_update=" + std::string(64, 'D');
  const auto entries = TitleUpdates(list);
  CHECK(entries.size() == 1);
  if (!entries.empty()) {
    CHECK(entries[0].exe == "game_update.exe");
    CHECK(entries[0].base_sha256 == kBase);
    CHECK(entries[0].update_sha256 == upd);
  }
  CHECK(OwnTitleUpdate(list) == std::string(64, 'd'));
  CHECK(OwnTitleUpdate(kBase).empty());
  // VerifyXex takes the new entries (a list it can't read is BadExpected).
  const fs::path xex = fs::temp_directory_path() / "title_update_test_verify.xex";
  Write(xex, "abc");
  CHECK(VerifyXex(xex, "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad,update=g.exe@" + kBase + "@" +
                           upd + ",own_update=" + upd)
            .status == XexCheck::Match);
  std::error_code ec;
  fs::remove(xex, ec);
}

void TestFolder() {
  const fs::path base = fs::temp_directory_path() / "title_update_test_folder";
  CHECK(TitleUpdateFolder(base / "game" / "rom") == base / "game" / "update");
  CHECK(TitleUpdateFolder(base / "game" / "rom" / "") == base / "game" / "update");
}

void TestChoice() {
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  const fs::path game = fs::temp_directory_path() / ("title_update_test_" + std::to_string(now));
  const fs::path rom = game / "rom";
  fs::create_directories(rom);
  const fs::path folder = TitleUpdateFolder(rom);
  // No update\: nothing to say, play here.
  auto choice = ChooseTitleUpdate(folder, kBase, "update=u.exe@" + kBase + "@" + std::string(64, 'c'), "g.exe", false);
  CHECK(choice.exe.empty());
  CHECK(choice.note.empty());

  Write(game / "update" / "default.xexp", "made-up update");
  const std::string upd = *Sha256File(game / "update" / "default.xexp");
  const std::string list = kBase + ",update=g_update.exe@" + kBase + "@" + upd;
  // The update this build has an exe for, on its disc: that exe.
  choice = ChooseTitleUpdate(folder, kBase, list, "g.exe", false);
  CHECK(choice.exe == "g_update.exe");
  CHECK(choice.problem.empty());
  // The same when mounted: it is handed over, no problem.
  CHECK(ChooseTitleUpdate(folder, kBase, list, "g.exe", true).problem.empty());
  CHECK(Has(choice.note, "starting g_update.exe"));
  // Upper-case hashes in the list and from the check alike (the keyword and the exe name stay as written).
  const auto up = [](std::string s) {
    for (char& c : s) c = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    return s;
  };
  const std::string upper = up(kBase) + ",update=g_update.exe@" + up(kBase) + "@" + up(upd);
  CHECK(ChooseTitleUpdate(folder, up(kBase), upper, "g.exe", false).exe == "g_update.exe");
  // Another copy of the disc: play here, and say why.
  choice = ChooseTitleUpdate(folder, kOther, list, "g.exe", false);
  CHECK(choice.exe.empty());
  CHECK(Has(choice.note, "another copy of the disc"));
  CHECK(choice.problem.empty());
  // Mounted (--update_data_root), the SDK would apply it here: the game stops.
  CHECK(Has(ChooseTitleUpdate(folder, kOther, list, "g.exe", true).problem, "--update_data_root"));
  // A title update in rom\: named for any build but the update's own.
  CHECK(RomTitleUpdateProblem(rom, list).empty());
  Write(rom / "default.xexp", "made-up update");
  CHECK(Has(RomTitleUpdateProblem(rom, list), "Move it"));
  CHECK(RomTitleUpdateProblem(rom, list + ",own_update=" + upd).empty());
  CHECK(Has(RomTitleUpdateProblem(rom, list + ",own_update=" + std::string(64, 'f')), "Move it"));
  // The disc check says it too, for every game: a matching disc with a default.xexp beside it.
  XexCheckResult match;
  match.status = XexCheck::Match;
  CHECK(Has(DescribeXexProblem(rom / "default.xex", match, list, "Game"), "Move it"));
  CHECK(DescribeXexProblem(rom / "default.xex", match, list + ",own_update=" + upd, "Game").empty());
  fs::remove(rom / "default.xexp");
  CHECK(DescribeXexProblem(rom / "default.xex", match, list, "Game").empty());
  // An update no entry knows: play here, and say so.
  choice = ChooseTitleUpdate(folder, kBase, kBase + ",update=g_update.exe@" + kBase + "@" + std::string(64, 'e'),
                             "g.exe", false);
  CHECK(choice.exe.empty());
  CHECK(Has(choice.note, "no title update this build knows"));
  // The update's own exe never starts itself.
  CHECK(ChooseTitleUpdate(folder, kBase, list, "g_update.exe", false).exe.empty());
  // Another folder (--update_data_root) is the one looked at.
  const fs::path elsewhere = game / "elsewhere";
  fs::create_directories(elsewhere);
  CHECK(ChooseTitleUpdate(elsewhere, kBase, list, "g.exe", true).exe.empty());
  CHECK(ChooseTitleUpdate(elsewhere, kBase, list, "g.exe", true).problem.empty());

  // The update's own exe: all right with its update on its disc.
  const std::string own = list + ",own_update=" + upd;
  CHECK(OwnTitleUpdateProblem(folder, kBase, own, "Game").empty());
  // A build of the disc alone has nothing to check.
  CHECK(OwnTitleUpdateProblem(folder, kOther, list, "Game").empty());
  // Another disc.
  CHECK(Has(OwnTitleUpdateProblem(folder, kOther, own, "Game"), "made for"));
  // Another update in update\.
  CHECK(Has(OwnTitleUpdateProblem(folder, kBase, list + ",own_update=" + std::string(64, 'f'), "Game"),
            "another title update"));
  // An own update no entry lists (CMake refuses that build too).
  CHECK(Has(OwnTitleUpdateProblem(folder, kBase, kBase + ",own_update=" + upd, "Game"), "no entry"));
  // Another folder without the update (--update_data_root).
  CHECK(Has(OwnTitleUpdateProblem(elsewhere, kBase, own, "Game"), "aren't there"));
  // No update\default.xexp.
  std::error_code ec;
  fs::remove(game / "update" / "default.xexp", ec);
  CHECK(Has(OwnTitleUpdateProblem(folder, kBase, own, "Game"), "aren't there"));
  fs::remove_all(game, ec);
}

}  // namespace

int main() {
  TestEntries();
  TestFolder();
  TestChoice();
  if (g_failures) {
    std::fprintf(stderr, "title_update: %d failures\n", g_failures);
    return 1;
  }
  std::printf("title_update: all passed\n");
  return 0;
}
