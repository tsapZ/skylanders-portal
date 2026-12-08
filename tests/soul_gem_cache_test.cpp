// soul_gem_cache: the Soul Gem cache file the games leave for Core of Light's overview (Core of Light #214).

#include <string>

#include "portal/soul_gem_cache.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  SoulGemCache cache;
  cache.all = {"Bash", "Chop Chop", "Sonic Boom", "Stump Smash"};
  cache.slots = {{"Skylanders - Slot 4", {"Chop Chop", "Sonic Boom|Stump Smash"}}, {"Skylanders - Slot 1", {}}};
  const std::string text = SoulGemCacheText(cache);
  CHECK(text.find("all = Bash; Chop Chop; Sonic Boom; Stump Smash\n") != std::string::npos);
  CHECK(text.find("slot Skylanders - Slot 4 = Chop Chop; Sonic Boom|Stump Smash\n") != std::string::npos);
  CHECK(text.find("slot Skylanders - Slot 1 = \n") != std::string::npos);

  // Read back as written.
  const SoulGemCache back = ParseSoulGemCache(text);
  CHECK(back.all == cache.all);
  CHECK(back.slots.size() == 2);
  CHECK(back.slots[0].label == "Skylanders - Slot 4");
  CHECK(back.slots[0].gems.size() == 2);
  CHECK(back.slots[0].gems[1] == "Sonic Boom|Stump Smash");
  CHECK(back.slots[1].label == "Skylanders - Slot 1");
  CHECK(back.slots[1].gems.empty());

  // Windows line endings, comments, unknown and broken lines, blanks between the names.
  const SoulGemCache odd = ParseSoulGemCache(
      "# a comment\r\nversion = 2\r\nno equals sign\r\nall =  Bash ;;Chop Chop ;\r\nslot  = Bash\r\n"
      "slot Slot 2=Bash\r\n");
  CHECK(odd.all.size() == 2);
  CHECK(odd.all[0] == "Bash");
  CHECK(odd.all[1] == "Chop Chop");
  CHECK(odd.slots.size() == 1);  // the slot with no name is skipped
  CHECK(odd.slots[0].label == "Slot 2");
  CHECK(odd.slots[0].gems.size() == 1);

  // A name or label that would break the file is cleaned when written.
  SoulGemCache bad;
  bad.all = {"Bash;Boomer", " ", "Zap"};
  bad.slots = {{"Slot = 3", {"Zap\nTrigger Happy"}}};
  const SoulGemCache bad_back = ParseSoulGemCache(SoulGemCacheText(bad));
  CHECK(bad_back.all.size() == 2);
  CHECK(bad_back.all[0] == "Bash Boomer");
  CHECK(bad_back.slots.size() == 1);
  CHECK(bad_back.slots[0].label == "Slot - 3");
  CHECK(bad_back.slots[0].gems.size() == 1);
  CHECK(bad_back.slots[0].gems[0] == "Zap Trigger Happy");

  // Nothing: an empty cache.
  CHECK(ParseSoulGemCache("").all.empty());
  CHECK(ParseSoulGemCache("").slots.empty());
  return Finish("soul_gem_cache");
}
