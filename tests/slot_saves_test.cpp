// slot_saves.h: Imaginators' photo folders are no slots, neither in the walk over the user data nor in the Soul Gem
// cache file an older build left. Every folder is made here, with made-up content; no real save is read.

#include "portal/slot_saves.h"

#include <algorithm>
#include <filesystem>
#include <fstream>
#include <string>

#include "portal/soul_gem_cache.h"
#include "test_util.h"

namespace fs = std::filesystem;
using namespace skylanders::portal;

namespace {

void Save(const fs::path& saves, const std::string& name, size_t size) {
  fs::create_directories(saves / name);
  std::ofstream(saves / name / (name + ".xsg"), std::ios::binary) << std::string(size, 'x');
}

}  // namespace

int main() {
  CHECK(IsPhotoFolder("IMAGINATORS_0_ALBM_00"));
  CHECK(IsPhotoFolder("IMAGINATORS_3_ALBM_19"));
  CHECK(!IsPhotoFolder("IMAGINATORS_0"));
  CHECK(!IsPhotoFolder("IMAGINATORS_OPTIONS"));
  CHECK(!IsPhotoFolder("IMAGINATORS_0_ALBM_"));
  CHECK(!IsPhotoFolder("IMAGINATORS_0_ALBM_x"));
  CHECK(!IsPhotoFolder("_ALBM_00"));
  CHECK(!IsPhotoFolder(""));

  std::error_code ec;
  const fs::path root = fs::temp_directory_path() / "skylanders_slot_saves_test";
  fs::remove_all(root, ec);
  CHECK(SlotSaves(root, "41560930").empty());  // no folder yet
  const fs::path saves = root / "B13EBABEBABEBABE" / "41560930" / "00000001";
  Save(saves, "IMAGINATORS_0", 100);
  Save(saves, "IMAGINATORS_1", 100);
  Save(saves, "IMAGINATORS_OPTIONS", 100);
  for (const char* photo : {"IMAGINATORS_0_ALBM_00", "IMAGINATORS_0_ALBM_13", "IMAGINATORS_1_ALBM_00"}) {
    Save(saves, photo, 307200);
  }
  fs::create_directories(saves / "IMAGINATORS_2");  // a slot without its file
  Save(root / "B13EBABEBABEBABE" / "4156091F" / "00000001", "SUPERCHARGERS_0", 100);  // another game's
  std::vector<fs::path> files = SlotSaves(root, "41560930");
  std::sort(files.begin(), files.end());
  CHECK(files.size() == 2);
  CHECK(files.size() == 2 && files[0].filename() == "IMAGINATORS_0.xsg" && files[1].filename() == "IMAGINATORS_1.xsg");
  fs::remove_all(root, ec);

  // A cache file with photos as slots, as the builds before wrote it.
  const SoulGemCache cache = ParseSoulGemCache(
      "all = Bash; Boomer\nslot IMAGINATORS_0 = Bash\nslot IMAGINATORS_0_ALBM_00 = \nslot IMAGINATORS_0_ALBM_13 = \n");
  CHECK(cache.slots.size() == 1);
  CHECK(cache.slots.size() == 1 && cache.slots[0].label == "IMAGINATORS_0");
  return Finish("slot_saves");
}
