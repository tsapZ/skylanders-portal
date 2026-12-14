// one_copy.h: one name per data folder however it is spelled, and a claim that a second claim of the same folder
// finds taken (also from the same process: a second named object on Windows, a second open file on Linux), while
// another folder stays free.

#include "portal/one_copy.h"

#include <chrono>
#include <filesystem>
#include <string>

#include "test_util.h"

#if defined(_WIN32)
#include <windows.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;

namespace {

fs::path ScratchFolder(const char* what) {
  // Unique per run, so a test running elsewhere at the same time never meets this one's claims.
  const auto now = std::chrono::steady_clock::now().time_since_epoch().count();
  return fs::temp_directory_path() / ("one_copy_test_" + std::to_string(now)) / what;
}

void TestNames() {
  const fs::path base = ScratchFolder("names");
  std::error_code ec;
  fs::create_directories(base / "Giants", ec);
  const std::string name = skylanders::OneCopyName(base / "Giants");
  CHECK(name.rfind("SkylandersRecomp-", 0) == 0);
  CHECK(name.size() == 17 + 16);
  CHECK(skylanders::OneCopyName(base / "Giants" / "") == name);
  CHECK(skylanders::OneCopyName(base / "x" / ".." / "Giants") == name);
  CHECK(skylanders::OneCopyName(base / "." / "Giants") == name);
#if defined(_WIN32)
  CHECK(skylanders::OneCopyName(base / "GIANTS") == name);
  fs::path backslashes = base / "Giants";
  backslashes.make_preferred();
  CHECK(skylanders::OneCopyName(backslashes) == name);
#endif
  CHECK(skylanders::OneCopyName(base / "Trap Team") != name);
  // A folder that doesn't exist yet still gets its name (the data folder of a first start).
  CHECK(skylanders::OneCopyName(base / "not yet" / "there") != name);
  fs::remove_all(base.parent_path(), ec);
}

void TestClaims() {
  const fs::path base = ScratchFolder("claims");
  std::error_code ec;
  fs::create_directories(base / "Giants", ec);
  fs::create_directories(base / "Imaginators", ec);
  const skylanders::OneCopyClaim first = skylanders::ClaimDataFolder(base / "Giants");
  CHECK(first.ours);
  const skylanders::OneCopyClaim second = skylanders::ClaimDataFolder(base / "Giants");
  CHECK(!second.ours);
#if defined(_WIN32)
  // The first claim's process id, here this test's own.
  CHECK(second.other_pid == GetCurrentProcessId());
  CHECK(!skylanders::ClaimDataFolder(base / "giants").ours);
#endif
  CHECK(!skylanders::ClaimDataFolder(base / "x" / ".." / "Giants").ours);
  CHECK(skylanders::ClaimDataFolder(base / "Imaginators").ours);
  // The first claim holds: a third try still finds the folder taken.
  CHECK(!skylanders::ClaimDataFolder(base / "Giants").ours);
  fs::remove_all(base.parent_path(), ec);
}

// FindDataFolderHolder: looks without claiming (the folder can still be claimed afterwards), finds this process's
// claim with its id under another spelling, and makes no folder.
void TestHolder() {
  const fs::path base = ScratchFolder("holder");
  std::error_code ec;
  fs::create_directories(base / "Giants", ec);
  fs::create_directories(base / "Swap Force", ec);
  CHECK(!skylanders::FindDataFolderHolder(base / "Giants").held);
  CHECK(skylanders::ClaimDataFolder(base / "Giants").ours);
  const skylanders::DataFolderHolder holder = skylanders::FindDataFolderHolder(base / "Giants");
  CHECK(holder.held);
#if defined(_WIN32)
  CHECK(holder.pid == GetCurrentProcessId());
  CHECK(skylanders::FindDataFolderHolder(base / "GIANTS").held);
#else
  CHECK(holder.pid == uint32_t(getpid()));
#endif
  CHECK(skylanders::FindDataFolderHolder(base / "x" / ".." / "Giants").held);
  CHECK(!skylanders::FindDataFolderHolder(base / "Swap Force").held);
  CHECK(!skylanders::FindDataFolderHolder(base / "not there").held);
  CHECK(!fs::exists(base / "not there"));
  // Looking took nothing: the claim still holds against a second one.
  CHECK(!skylanders::ClaimDataFolder(base / "Giants").ours);
  fs::remove_all(base.parent_path(), ec);
}

// ReleaseDataFolders (a game handing over to its other build's exe): every claim of this process is gone, so another
// process finds the folders free, and nothing is claimed here any more. For good, so this test runs last.
void TestRelease() {
  const fs::path base = ScratchFolder("release");
  std::error_code ec;
  fs::create_directories(base / "SuperChargers", ec);
  CHECK(skylanders::ClaimDataFolder(base / "SuperChargers").ours);
  CHECK(skylanders::FindDataFolderHolder(base / "SuperChargers").held);
  skylanders::ReleaseDataFolders();
  CHECK(!skylanders::FindDataFolderHolder(base / "SuperChargers").held);
  // The earlier tests' claims went too.
  CHECK(skylanders::ClaimDataFolder(base / "SuperChargers").ours);
  CHECK(!skylanders::FindDataFolderHolder(base / "SuperChargers").held);
  fs::remove_all(base.parent_path(), ec);
}

}  // namespace

int main() {
  TestNames();
  TestClaims();
  TestHolder();
  TestRelease();
  return Finish("one_copy");
}
