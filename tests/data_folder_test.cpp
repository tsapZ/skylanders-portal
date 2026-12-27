// data_folder.h's plain parts: the game folder names, which folder a game's user data shares its Figures, Pictures and
// Textures with, and the verified copy of a data folder with its checks (the move to one data folder for all six games
// and the profiles rely on these). The known-folder lookups (Documents, AppData) are left out: they ask Windows.

#include "portal/data_folder.h"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <string>

#include "test_util.h"

namespace fs = std::filesystem;

namespace {

void Write(const fs::path& path, const std::string& text) {
  fs::create_directories(path.parent_path());
  std::ofstream out(path, std::ios::binary);
  out << text;
}

void TestGameFolders() {
  CHECK(skylanders::IsGameFolderName("Giants"));
  CHECK(skylanders::IsGameFolderName("Spyro's Adventure"));
  CHECK(skylanders::IsGameFolderName("Imaginators"));
  CHECK(!skylanders::IsGameFolderName("giants"));  // the names as the games write them, nothing else
  CHECK(!skylanders::IsGameFolderName("Figures"));
  // A title update's own folder beside the game's (xex/title_update.h).
  CHECK(skylanders::IsGameFolderName("Imaginators Update"));
  CHECK(!skylanders::IsGameFolderName("Imaginators Updates"));
  CHECK(!skylanders::IsGameFolderName("Figures Update"));
  CHECK(!skylanders::IsGameFolderName(""));
  CHECK(skylanders::GameFolderForExe("ssarecomp") == "Spyro's Adventure");
  CHECK(skylanders::GameFolderForExe("superchargersrecomp") == "SuperChargers");
  CHECK(skylanders::GameFolderForExe("coreoflight").empty());
}

void TestSharedBase() {
  const fs::path docs = fs::path("C:") / "Users" / "someone" / "Documents";
  // A game folder in the data folder: the data folder itself.
  CHECK(skylanders::SharedBase(docs / "Skylanders" / "Giants") == docs / "Skylanders");
  CHECK(skylanders::SharedBase(docs / "Skylanders" / "Imaginators Update") == docs / "Skylanders");
  // A profile's game folder: the profile.
  const fs::path profile = docs / "Skylanders" / "Profiles" / "abc123";
  CHECK(skylanders::SharedBase(profile / "Swap Force") == profile);
  // The old layout (a folder named after the exe): "Skylanders" next to it.
  CHECK(skylanders::SharedBase(docs / "giantsrecomp") == docs / "Skylanders");
  // A test's own user data root keeps its own Skylanders folder beside it.
  const fs::path run = fs::path("runs") / "userdata" / "smoke_SSARecomp";
  CHECK(skylanders::SharedBase(run) == fs::path("runs") / "userdata" / "Skylanders");
  // A bare name has nothing beside it: itself.
  CHECK(skylanders::SharedBase("Giants") == fs::path("Giants"));
}

void TestCopy() {
  const auto unique = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  const fs::path base = fs::temp_directory_path() / ("skylanders_data_folder_test_" + unique);
  const fs::path from = base / "old";
  const fs::path to = base / "new";
  Write(from / "Giants" / "save.dat", "12345");
  Write(from / "Figures" / "Giants" / "Ninjini.dump", std::string(1024, 'x'));
  Write(from / "settings.toml", "a = 1\n");
  // What a copy that stopped half-way left: removed, not mixed in.
  Write(fs::path(to.string() + ".partial") / "stale.txt", "old");

  int heard = 0;
  const skylanders::CopyResult result =
      skylanders::CopyFolderVerified(from, to, [&heard](const fs::path&) { ++heard; });
  CHECK(result.ok);
  CHECK(result.error.empty());
  CHECK(result.files == 3);
  CHECK(result.bytes == 5 + 1024 + 6);
  CHECK(heard == 3);
  CHECK(fs::exists(to / "Figures" / "Giants" / "Ninjini.dump"));
  CHECK(fs::file_size(to / "Figures" / "Giants" / "Ninjini.dump") == 1024);
  CHECK(!fs::exists(to / "stale.txt"));
  CHECK(!fs::exists(fs::path(to.string() + ".partial")));

  // The target there already: refused, nothing changed.
  const skylanders::CopyResult again = skylanders::CopyFolderVerified(from, to);
  CHECK(!again.ok);
  CHECK(!again.error.empty());

  // Every file of the old folder in the new one; the moved note in the old one doesn't count.
  CHECK(skylanders::AllFilesThere(from, to));
  skylanders::WriteMovedNote(from, to);
  CHECK(fs::exists(from / skylanders::kMovedNote));
  CHECK(skylanders::AllFilesThere(from, to));
  {
    std::ifstream note(from / skylanders::kMovedNote, std::ios::binary);
    std::string first;
    std::getline(note, first);
    if (!first.empty() && first.back() == '\r') first.pop_back();
    CHECK(fs::path(first) == to);
  }
  // A game saved in the old place after the copy: the old folder holds the newer save.
  const auto saved = fs::last_write_time(from / "Giants" / "save.dat");
  fs::last_write_time(from / "Giants" / "save.dat", fs::last_write_time(to / "Giants" / "save.dat") + std::chrono::minutes(5));
  CHECK(!skylanders::AllFilesThere(from, to));
  fs::last_write_time(from / "Giants" / "save.dat", saved);
  CHECK(skylanders::AllFilesThere(from, to));
  // Played on in the new place: as it should be.
  fs::last_write_time(to / "Giants" / "save.dat", saved + std::chrono::hours(1));
  CHECK(skylanders::AllFilesThere(from, to));
  fs::remove(to / "Giants" / "save.dat");
  CHECK(!skylanders::AllFilesThere(from, to));
  CHECK(!skylanders::AllFilesThere(from, base / "missing"));

  fs::remove_all(base);
}

// The claim's lock file (Linux, one_copy.cpp) is made in the target before the copy: such a target is still unused,
// the copy goes in beside the lock and leaves the lock alone; a failed one empties it again but for the lock.
void TestCopyIntoClaimed() {
  const auto unique = std::to_string(std::chrono::steady_clock::now().time_since_epoch().count());
  const fs::path base = fs::temp_directory_path() / ("skylanders_data_folder_claim_" + unique);
  const fs::path from = base / "Game";
  const fs::path to = base / "Game Update";
  Write(from / "save.dat", "12345");
  Write(from / skylanders::kClaimLock, "111\n");  // the game's own claim: not taken along
  Write(to / skylanders::kClaimLock, "222\n");
  CHECK(skylanders::UnusedFolder(to));
  CHECK(skylanders::UnusedFolder(base / "missing"));
  CHECK(!skylanders::UnusedFolder(from));
  const skylanders::CopyResult result = skylanders::CopyFolderVerified(from, to);
  CHECK(result.ok);
  CHECK(result.files == 1);
  CHECK(fs::exists(to / "save.dat"));
  {
    std::ifstream lock(to / skylanders::kClaimLock, std::ios::binary);
    std::string pid;
    std::getline(lock, pid);
    CHECK(pid == "222");
  }
  CHECK(!skylanders::UnusedFolder(to));
  CHECK(!skylanders::CopyFolderVerified(from, to).ok);
  // A source that can't be read: the claimed target is emptied again but for its lock.
  const fs::path to2 = base / "Other";
  Write(to2 / skylanders::kClaimLock, "333\n");
  Write(base / "half" / "a.dat", "1");
  CHECK(!skylanders::CopyFolderVerified(base / "missing", to2).ok);
  CHECK(skylanders::UnusedFolder(to2));
  CHECK(fs::exists(to2 / skylanders::kClaimLock));
  // A target inside the folder copied: refused, nothing made.
  const skylanders::CopyResult inside = skylanders::CopyFolderVerified(from, from / "Game Update");
  CHECK(!inside.ok);
  CHECK(!fs::exists(from / "Game Update"));
  CHECK(!fs::exists(from / "Game Update.partial"));
  fs::remove_all(base);
}

}  // namespace

int main() {
  TestGameFolders();
  TestSharedBase();
  TestCopy();
  TestCopyIntoClaimed();
  return Finish("data_folder");
}
