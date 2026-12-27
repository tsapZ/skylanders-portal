// whole_file: a text file is the old one or the whole new one.

#include <filesystem>
#include <fstream>
#include <iterator>
#include <string>

#include "portal/whole_file.h"
#include "portal/write_watch.h"
#include "test_util.h"

namespace fs = std::filesystem;
using skylanders::portal::WriteWholeFile;

namespace {
std::string Text(const fs::path& file) {
  std::ifstream in(file, std::ios::binary);
  return {std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>()};
}
}  // namespace

int main() {
  const fs::path dir = fs::temp_directory_path() / "skylanders_whole_file_test";
  fs::remove_all(dir);
  fs::create_directories(dir);
  const fs::path file = dir / "settings.toml";
  CHECK(WriteWholeFile(file, "a = 1\r\n"));
  CHECK(Text(file) == "a = 1\r\n");
  CHECK(WriteWholeFile(file, "b\n"));
  CHECK(Text(file) == "b\n");
  // Nothing stays beside it.
  CHECK(std::distance(fs::directory_iterator(dir), fs::directory_iterator()) == 1);
  // A folder that isn't there, and a place where a folder is: false with a reason, and what was there stays.
  std::string why;
  CHECK(!WriteWholeFile(dir / "none" / "x.txt", "c", &why));
  CHECK(!why.empty());
  why.clear();
  fs::create_directories(dir / "folder" / "inside");
  CHECK(!WriteWholeFile(dir / "folder", "c", &why));
  CHECK(!why.empty());
  CHECK(fs::exists(dir / "folder" / "inside"));
  CHECK(!fs::exists(dir / "folder.new"));
  // A link stays one: what it points at is written.
  std::error_code ec;
  fs::create_symlink(file, dir / "link.toml", ec);
  if (!ec) {  // Windows allows it only with developer mode or as administrator
    CHECK(WriteWholeFile(dir / "link.toml", "through"));
    CHECK(fs::is_symlink(dir / "link.toml"));
    CHECK(Text(file) == "through");
  }
  fs::remove_all(dir);
  // When the player hears about it (review 2, 13): not for a moment's hold, once while it lasts, and once when it is over.
  {
    using skylanders::portal::WriteWatch;
    using Say = WriteWatch::Say;
    using namespace std::chrono_literals;
    const WriteWatch::Clock::time_point start = WriteWatch::Clock::time_point{} + 100h;
    WriteWatch watch;
    CHECK(watch.Result(true, start) == Say::kNothing);
    CHECK(watch.Result(false, start) == Say::kNothing);
    CHECK(watch.Result(false, start + 1s) == Say::kNothing);  // several finds at once are one failure
    CHECK(watch.Result(true, start + 2s) == Say::kNothing);
    CHECK(watch.Result(false, start + 60s) == Say::kNothing);  // counts from here, not from the first one
    CHECK(watch.Result(false, start + 60s + WriteWatch::kTryAgain) == Say::kNotSaved);
    CHECK(watch.Result(false, start + 600s) == Say::kNothing);
    CHECK(watch.Result(true, start + 610s) == Say::kSavedAgain);
    CHECK(watch.Result(true, start + 611s) == Say::kNothing);
    CHECK(watch.Result(false, start + 700s) == Say::kNothing);
    CHECK(watch.Result(false, start + 710s) == Say::kNotSaved);
  }
  return Finish("whole_file");
}
