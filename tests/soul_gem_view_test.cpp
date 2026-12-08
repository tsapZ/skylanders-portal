// soul_gem_view: the Soul Gem cache made ready to show (the in-game page and Core of Light #214).

#include <string>

#include "portal/soul_gem_view.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  // Slot numbers as the games' slot screens count them.
  CHECK(SoulGemSlotNumber("SWAPFORCE_2") == 2);
  CHECK(SoulGemSlotNumber("Save_Slot_3") == 3);
  CHECK(SoulGemSlotNumber("SUPERCHARGERS_0") == 1);  // counts from 0
  CHECK(SoulGemSlotNumber("imaginators_1") == 2);
  CHECK(SoulGemSlotNumber("Skylanders - Slot 4") == 4);
  CHECK(SoulGemSlotNumber("SUPERCHARGERS_OPTIONS") == 0);
  CHECK(SoulGemSlotNumber("SAVE_12345") == 0);  // more than three digits
  CHECK(SoulGemSlotNumber("") == 0);

  // Figures by name: a plain one, Whirlwind's toy id 0, a swapper by its top half, a class with no figure.
  const SoulGemSkylander bash = SoulGemFigure("Bash");
  CHECK(bash.has_toy);
  CHECK(bash.variant == 0);
  const SoulGemSkylander whirlwind = SoulGemFigure("Whirlwind");
  CHECK(whirlwind.has_toy);
  CHECK(whirlwind.toy == 0);
  CHECK(SoulGemFigure("Wash Buckler").has_toy);
  CHECK(!SoulGemFigure("Sorcerer").has_toy);

  SoulGemCache cache;
  cache.all = {"Bash", "Chop Chop", "Sonic Boom", "Stump Smash", "Whirlwind"};
  cache.slots = {
      {"Skylanders - Slot 4", {"Chop Chop", "Sonic Boom|Stump Smash", "Nobody Known"}},
      {"Skylanders - Slot 1", {"Bash", "Bash", "Sonic Boom", "Sonic Boom|Stump Smash"}},
      {"SUPERCHARGERS_OPTIONS", {"Whirlwind"}},
  };
  const SoulGemView view = BuildSoulGemView(cache);
  CHECK(view.known);
  CHECK(view.all.size() == 5);
  CHECK(view.slots.size() == 3);
  // The options file first, then by number.
  CHECK(view.slots[0].shared);
  CHECK(view.slots[1].number == 1);
  CHECK(view.slots[1].label == "Slot 1");
  CHECK(view.slots[2].number == 4);

  // Slot 4: Chop Chop found, one of Sonic Boom and Stump Smash, an unknown name left out.
  const SoulGemViewSlot& four = view.slots[2];
  CHECK(four.found.size() == 5);
  CHECK(four.found[1] == 1);
  CHECK(four.found[2] == 2);
  CHECK(four.found[3] == 2);
  CHECK(four.found[0] == 0);
  CHECK(four.count == 2);

  // Slot 1: Bash once although named twice; the pair counts no more once Sonic Boom is known found.
  const SoulGemViewSlot& one = view.slots[1];
  CHECK(one.found[0] == 1);
  CHECK(one.found[2] == 1);
  CHECK(one.found[3] == 0);
  CHECK(one.count == 2);

  // Nothing known yet.
  const SoulGemView empty = BuildSoulGemView(SoulGemCache{});
  CHECK(!empty.known);
  CHECK(empty.slots.empty());
  return Finish("soul_gem_view");
}
