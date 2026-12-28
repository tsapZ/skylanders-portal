#pragma once

#include <array>
#include <cstddef>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "portal/figure_catalog.h"

namespace skylanders::portal {

// A Skylander's element. Items, traps without a villain and unknown figures have none.
enum class Element {
  kNone,
  kMagic,
  kEarth,
  kWater,
  kFire,
  kTech,
  kUndead,
  kLife,
  kAir,
  kLight,
  kDark,
  kKaos,  // Imaginators' Kaos and Trap Team's Kaos traps (Core of Light #71, 2026-12-02)
};

// The element of a catalog entry. Variants ("Legendary Chop Chop", "Anchors Away Gill Grunt
// (Series 3)", "Nitro Freeze Blade Top") get the element of the character they are a variant of.
// Covers every game up to Imaginators (its creation crystals by toy id); kNone for items, traps and
// unreleased entries; kKaos for Kaos.
Element FigureElement(const SkylanderInfo& sky);

// A trap's element, by its toy id (210 Magic to 219 Light, 220 the Kaos traps: kKaos); kNone for
// anything that isn't a trap.
Element TrapElement(const SkylanderInfo& sky);

// The character a figure belongs to: "Chop Chop" for "Legendary Chop Chop" and "Twin Blade Chop
// Chop (Series 3)", "Freeze Blade" for "Nitro Freeze Blade Top". Same coverage as FigureElement;
// empty for items and figures it doesn't know.
std::string_view CharacterName(const SkylanderInfo& sky);

// What kind of version of its character a figure is, for a badge: "Series 1".."Series 3" for
// cores (from the "(Series N)" suffix, Series 1 otherwise), or "LightCore", "Giant", "Sidekick",
// "Swapper", "Variant", "Chase".
std::string VersionBadge(const SkylanderInfo& sky);

// The special kinds of toy, each a game's own idea, for the small mark on a menu's round picture. Variants and chase
// variants are of their base figure's kind; plain Skylanders, items and vehicles have none.
enum class ToyKind { kNone, kGiant, kSwapper, kTrapMaster, kSuperCharger, kSensei };
ToyKind ToyKindOf(const SkylanderInfo& sky);

// Imaginators' ten battle classes, a creation crystal's (FigureStats::battle_class) and a Sensei's. `picture`: the class's
// name in the art keys ("class:Knight") and in the shared picture folders ("class-Knight.png"), as the game's own files
// spell it.
struct BattleClass {
  uint8_t number;  // the game's own
  const char* picture;
  const char* english;
  const char* german;
};
// Numbers and Senseis from the game's class table (LooseData/CYOSClassDataList.igz in JuiceDomain_FrontEnd.pak, a
// CCYOSClassData each: +0x10 the number, +0x28 its character file, +0x54 its Senseis' toy ids), read 2026-12-24;
// CYOSClassDefaults.igz has the same numbers beside the classes' names. The German names are the game's.
inline constexpr std::array<BattleClass, 10> kBattleClasses = {{
    {1, "Knight", "Knight", "Ritter"},
    {2, "Bowslinger", "Bowslinger", "Bogenk\xC3\xA4" "mpfer"},
    {3, "Quickshot", "Quickshot", "Schnellsch\xC3\xBC" "tze"},
    {4, "Ninja", "Ninja", "Ninja"},
    {5, "Brawler", "Brawler", "Boxer"},
    {6, "Smasher", "Smasher", "Schmetterer"},
    {7, "Scorcerer", "Sorcerer", "Zauberer"},  // the picture's name is misspelt on the disc
    {8, "Swashbuckler", "Swashbuckler", "S\xC3\xA4" "belrassler"},
    {9, "Sentinel", "Sentinel", "W\xC3\xA4" "chter"},
    {10, "Bazooker", "Bazooker", "Panzerbrecher"},
}};
// By the game's number; nullptr for any other (11 is Kaos' own class, 14 to 16 are for enemies).
const BattleClass* FindBattleClass(uint8_t number);
// The class a Sensei teaches, by the toy's id (the villain Senseis too); nullptr for Kaos and every other toy.
const BattleClass* SenseiBattleClass(uint16_t id);

// English element name ("Magic"), empty for kNone.
std::string_view ElementName(Element element);

// Swap Force swappers are two figures: a bottom half (id 1000-1015) and a top half (2000-2015,
// bottom id + 1000), both with the same variant.
enum class SwapperHalf { kNone, kTop, kBottom };
SwapperHalf GetSwapperHalf(const SkylanderInfo& sky);

// The other half of a swapper (top for a bottom and the other way round), or nullptr.
const SkylanderInfo* SwapperPartner(const SkylanderInfo& sky);

// The swapper's name without " Top" / " Bottom" ("Freeze Blade"); the plain name otherwise.
std::string_view SwapperBaseName(const SkylanderInfo& sky);

// hybrid (Core of Light #160): a swapper half `real` stands alone on the real portal (its other
// half not there, or a tag that no longer answers). Of a placement picked in the portal menu (a
// swapper's top and bottom, or one figure), the index of the figure that goes on next to it: the
// first half of the other kind, so the game puts the two together. nullopt when `real` is no
// swapper half or the placement holds no half of the other kind.
std::optional<size_t> OtherHalfFor(const SkylanderInfo& real,
                                   const std::vector<const SkylanderInfo*>& placement);

// The name shown in menus: "_s" in catalog names stands for an apostrophe ("Dragon_s Peak"), and
// typographic apostrophes become plain ones.
std::string DisplayName(std::string_view catalog_name);

// The mystery chests' id (Imaginators). Their catalog names end with a dump pack's number ("Bronze Mystery Chest 1",
// "Blue Chest 1 (Cursed Tiki Temple)"), which says nothing on a card that stands for all chests of its kind (Core of
// Light #290): the name without it. Any other name stays as it is.
inline constexpr uint16_t kChestId = 235;
std::string ChestCardName(std::string name);

// Whether it is one of the two level packs' blue chests (Cursed Tiki Temple, Lost Imaginite Mines). Imaginators knows their
// rewards only with its title update 1.1.0; without it the game says "already emptied" to an unopened one (Imaginators #35).
constexpr bool NeedsTitleUpdate(const SkylanderInfo& sky) {
  return sky.id == kChestId && (sky.variant == 0x5017 || sky.variant == 0x5019);
}

}  // namespace skylanders::portal
