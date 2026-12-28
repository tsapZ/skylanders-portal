#include <cstdio>
#include <string>
#include <string_view>

#include "portal/figure_catalog.h"
#include "portal/figure_info.h"
#include "test_util.h"

using namespace skylanders::portal;

static const SkylanderInfo* ByName(std::string_view name) {
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.name == name) {
      return &sky;
    }
  }
  return nullptr;
}

static Element ElementOf(std::string_view name) {
  const SkylanderInfo* sky = ByName(name);
  CHECK(sky != nullptr);
  return sky ? FigureElement(*sky) : Element::kNone;
}

int main() {
  // Cores and their variants share the element.
  CHECK(ElementOf("Chop Chop") == Element::kUndead);
  CHECK(ElementOf("Legendary Chop Chop") == Element::kUndead);
  CHECK(ElementOf("Twin Blade Chop Chop (Series 3)") == Element::kUndead);
  CHECK(ElementOf("Anchors Away Gill Grunt (Series 3)") == Element::kWater);
  CHECK(ElementOf("Mega Ram Dark Spyro") == Element::kMagic);
  CHECK(ElementOf("Metallic Purple Eye-Brawl") == Element::kUndead);
  CHECK(ElementOf("Legendary LightCore Chill") == Element::kWater);
  CHECK(ElementOf("Green Flame Frito-Lay Fire Bone Hot Dog") == Element::kFire);
  // The Nintendo vehicles' elements aren't their drivers' (CoL #56), the dark ones' the same.
  CHECK(ElementOf("Turbo Charge Donkey Kong") == Element::kLife);
  CHECK(ElementOf("Barrel Blaster") == Element::kTech);
  CHECK(ElementOf("Dark Barrel Blaster") == Element::kTech);
  CHECK(ElementOf("Clown Cruiser") == Element::kAir);
  CHECK(ElementOf("Dark Clown Cruiser") == Element::kAir);
  // Swappers, both halves.
  CHECK(ElementOf("Freeze Blade Top") == Element::kWater);
  CHECK(ElementOf("Nitro Freeze Blade Bottom") == Element::kWater);
  CHECK(ElementOf("Blast Zone Top") == Element::kFire);
  // Items have no element, even when their name contains a character's ("Scorpion" / "Scorp").
  CHECK(ElementOf("Scorpion Striker Catapult") == Element::kNone);
  CHECK(ElementOf("Sparx Dragonfly") == Element::kNone);
  // The later games, from their own data: Light and Dark, a Mini, a vehicle, a sensei.
  CHECK(ElementOf("Knight Light") == Element::kLight);
  CHECK(ElementOf("Blackout") == Element::kDark);
  CHECK(ElementOf("Drobit Mini") == Element::kTech);
  CHECK(ElementOf("Nitro Krypt King") == Element::kUndead);
  CHECK(ElementOf("Sea Shadow") == Element::kDark);
  CHECK(ElementOf("Starcast") == Element::kDark);
  // Crypt Crusher contains Crusher (Earth) but is Undead.
  CHECK(ElementOf("Crypt Crusher") == Element::kUndead);
  // Creation crystals by id: "Magic Bazooker" contains Zook (Life).
  CHECK(ElementOf("Magic Bazooker") == Element::kMagic);
  // And no crystal is a version of a character whose name is in its own.
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.category == "Creation Crystals") CHECK(CharacterName(sky).empty());
  }
  CHECK(ElementOf("Cy (@echoseeker715)") == Element::kMagic);
  // Traps have none, though "Fire Torch" contains Torch (Fire).
  CHECK(ElementOf("Fire Torch (Eternal Flame)") == Element::kNone);
  // Kaos and his traps: the Kaos element (Core of Light #71, 2026-12-02).
  CHECK(ElementOf("Kaos") == Element::kKaos);
  CHECK(ElementOf("Kaos Trap") == Element::kNone);  // a trap: no character element
  {
    const SkylanderInfo* trap = ByName("Kaos Trap");
    CHECK(trap && TrapElement(*trap) == Element::kKaos);
    const SkylanderInfo* water = ByName("Water Tiki (Tidal Tiki)");
    CHECK(water && TrapElement(*water) == Element::kWater);
  }

  // An unreleased figure is its released twin's character, with that element (Core of Light
  // #194); one without a twin has neither.
  {
    const SkylanderInfo* food_fight = ByName("Instant Food Fight");
    CHECK(food_fight && CharacterName(*food_fight) == "Food Fight");
    CHECK(food_fight && FigureElement(*food_fight) == FigureElement(*ByName("Food Fight")));
    CHECK(food_fight && FigureElement(*food_fight) != Element::kNone);
    const SkylanderInfo* corrupted = ByName("Corrupted Air Acorn 1");  // an unreleased crystal: its id says the element
    CHECK(corrupted && FigureElement(*corrupted) == Element::kAir);
    const SkylanderInfo* hot_streak = ByName("Instant Hot Streak");
    CHECK(hot_streak && CharacterName(*hot_streak) == CharacterName(*ByName("Hot Streak")));
    const SkylanderInfo* minion = ByName("Debug Minion");
    CHECK(minion && CharacterName(*minion).empty() && FigureElement(*minion) == Element::kNone);
  }

  // The gold Hand of Fate is a magic item like the plain one, not a variant.
  CHECK(ByName("Legendary Hand of Fate") && ByName("Legendary Hand of Fate")->category == "Items");

  // Every character entry has an element.
  for (const SkylanderInfo& sky : AllSkylanders()) {
    bool character = sky.category != "Items" && sky.category != "Unreleased" && sky.category != "Traps";
    if (character && FigureElement(sky) == Element::kNone) {
      std::fprintf(stderr, "no element: %s\n", std::string(sky.name).c_str());
      CHECK(!"every character has an element");
    }
  }

  // Swapper halves and partners.
  const SkylanderInfo* top = ByName("Freeze Blade Top");
  const SkylanderInfo* bottom = ByName("Freeze Blade Bottom");
  CHECK(top && bottom);
  CHECK(GetSwapperHalf(*top) == SwapperHalf::kTop);
  CHECK(GetSwapperHalf(*bottom) == SwapperHalf::kBottom);
  CHECK(SwapperPartner(*top) == bottom);
  CHECK(SwapperPartner(*bottom) == top);
  CHECK(SwapperBaseName(*top) == "Freeze Blade");
  const SkylanderInfo* nitro_top = ByName("Nitro Freeze Blade Top");
  CHECK(nitro_top && SwapperPartner(*nitro_top) == ByName("Nitro Freeze Blade Bottom"));
  const SkylanderInfo* spyro = ByName("Spyro");
  CHECK(spyro && GetSwapperHalf(*spyro) == SwapperHalf::kNone && SwapperPartner(*spyro) == nullptr);
  CHECK(SwapperBaseName(*spyro) == "Spyro");

  // A lone real half takes the other kind of half from a placement (Core of Light #160).
  const SkylanderInfo* other_bottom = ByName("Nitro Freeze Blade Bottom");
  CHECK(OtherHalfFor(*top, {top, bottom}) == std::optional<size_t>(1));
  CHECK(OtherHalfFor(*bottom, {top, bottom}) == std::optional<size_t>(0));
  CHECK(OtherHalfFor(*top, {nitro_top, other_bottom}) == std::optional<size_t>(1));  // another swapper's bottom
  CHECK(OtherHalfFor(*top, {other_bottom}) == std::optional<size_t>(0));
  CHECK(!OtherHalfFor(*top, {nitro_top}));        // only a top: nothing to put beside a top
  CHECK(!OtherHalfFor(*top, {spyro}));            // no swapper at all
  CHECK(!OtherHalfFor(*top, {}));
  CHECK(!OtherHalfFor(*spyro, {top, bottom}));    // the real figure is no half
  CHECK(OtherHalfFor(*bottom, {nullptr, top}) == std::optional<size_t>(1));

  // Characters and version badges.
  auto character = [](std::string_view name) {
    const SkylanderInfo* sky = ByName(name);
    return sky ? std::string(CharacterName(*sky)) : std::string("?");
  };
  auto badge = [](std::string_view name) {
    const SkylanderInfo* sky = ByName(name);
    return sky ? VersionBadge(*sky) : std::string("?");
  };
  CHECK(character("Legendary Chop Chop") == "Chop Chop");
  CHECK(character("Twin Blade Chop Chop (Series 3)") == "Chop Chop");
  CHECK(character("Metallic Blue Chop Chop") == "Chop Chop");
  CHECK(character("Nitro Freeze Blade Top") == "Freeze Blade");
  CHECK(character("Sparx Dragonfly").empty());
  // Weeruptor is a Mini of its own: "Weeruptor Mini" contains Eruptor but is not an Eruptor.
  CHECK(character("Weeruptor Mini") == "Weeruptor");
  CHECK(ElementOf("Weeruptor Mini") == Element::kFire);
  CHECK(character("Eggsellent Weeruptor Mini") == "Weeruptor");
  CHECK(character("Eruptor") == "Eruptor");
  CHECK(ElementOf("Eruptor") == Element::kFire);
  CHECK(badge("Chop Chop") == "Series 1");
  CHECK(badge("Chop Chop (Series 2)") == "Series 2");
  CHECK(badge("Twin Blade Chop Chop (Series 3)") == "Series 3");
  CHECK(badge("Chill") == "Series 1");
  CHECK(badge("Chill LightCore") == "LightCore");
  CHECK(badge("Legendary Chop Chop") == "Variant");
  CHECK(badge("Metallic Blue Chop Chop") == "Chase");
  CHECK(badge("Tree Rex") == "Giant");
  CHECK(badge("Freeze Blade Top") == "Swapper");
  CHECK(badge("Wildfire") == "Trap Master");
  CHECK(badge("Barkley Mini") == "Mini");
  CHECK(badge("Soda Skimmer") == "Vehicle");
  CHECK(badge("Buckshot") == "Sensei");
  CHECK(badge("Hood Sickle") == "Villain Sensei");

  CHECK(DisplayName("Dragon_s Peak") == "Dragon's Peak");
  CHECK(DisplayName("Spyro") == "Spyro");
  CHECK(ChestCardName("Bronze Mystery Chest 1") == "Bronze Mystery Chest");
  CHECK(ChestCardName("Blue Chest 1 (Cursed Tiki Temple)") == "Blue Chest (Cursed Tiki Temple)");
  CHECK(ChestCardName("Bronze Mystery Chest 12") == "Bronze Mystery Chest 12");
  CHECK(ChestCardName("Platinum Treasure Chest") == "Platinum Treasure Chest");
  // The two packs' chests and nothing else in the catalog, the other chests included.
  size_t need_update = 0;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (!NeedsTitleUpdate(sky)) continue;
    ++need_update;
    CHECK(sky.name.starts_with("Blue Chest"));
  }
  CHECK(need_update == 2);
  CHECK(DisplayName("Eon\xE2\x80\x99s Elite Boomer") == "Eon's Elite Boomer");
  // The marks of the special toys, a variant's as its base figure's.
  auto kind = [](std::string_view name) {
    const SkylanderInfo* sky = ByName(name);
    return sky ? ToyKindOf(*sky) : ToyKind::kNone;
  };
  CHECK(kind("Spyro") == ToyKind::kNone);
  CHECK(kind("Tree Rex") == ToyKind::kGiant);
  CHECK(kind("Legendary Bouncer") == ToyKind::kGiant);
  CHECK(kind("Nitro Freeze Blade Top") == ToyKind::kSwapper);
  CHECK(kind("Snap Shot") == ToyKind::kTrapMaster);
  CHECK(kind("Spitfire") == ToyKind::kSuperCharger);
  CHECK(kind("Hot Streak") == ToyKind::kNone);
  CHECK(kind("King Pen") == ToyKind::kSensei);
  CHECK(kind("Sparx Dragonfly") == ToyKind::kNone);
  // Imaginators' battle classes: the game's numbers, and the class each Sensei teaches.
  auto teaches = [](std::string_view name) {
    const SkylanderInfo* sky = ByName(name);
    const BattleClass* c = sky ? SenseiBattleClass(sky->id) : nullptr;
    return std::string_view(c ? c->english : "none");
  };
  CHECK(teaches("Ambush") == "Knight");
  CHECK(teaches("King Pen") == "Brawler");
  CHECK(teaches("Tae Kwon Crow") == "Ninja");
  CHECK(teaches("Golden Queen") == "Sorcerer");
  CHECK(teaches("Wolfgang") == "Bowslinger");
  CHECK(teaches("Buckshot") == "Bowslinger");
  CHECK(teaches("Hood Sickle") == "Sentinel");
  CHECK(teaches("Kaos") == "none");
  CHECK(teaches("Spyro") == "none");
  CHECK(!SenseiBattleClass(600) && !SenseiBattleClass(632));
  size_t senseis = 0;
  for (const SkylanderInfo& sky : AllSkylanders()) {
    if (sky.category != "Senseis" && sky.category != "Villain Senseis") continue;
    ++senseis;
    CHECK(SenseiBattleClass(sky.id) || CharacterName(sky) == "Kaos");
  }
  CHECK(senseis >= 31);
  for (const BattleClass& c : kBattleClasses) CHECK(FindBattleClass(c.number) == &c);
  CHECK(!FindBattleClass(0) && !FindBattleClass(11) && !FindBattleClass(127));
  CHECK(ElementName(Element::kTech) == "Tech");
  CHECK(ElementName(Element::kKaos) == "Kaos");
  CHECK(ElementName(Element::kNone).empty());
  return Finish("figure_info");
}
