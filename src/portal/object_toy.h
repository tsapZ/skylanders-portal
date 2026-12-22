// Giants and Trap Team name a Skylander's object in a level after its folder on the disc: "467_Void" is Enigma, toy 467.
// Mostly the number is the toy's; this knows where it isn't. Header only, no game or SDK types.
#pragma once

#include <cstdint>
#include <optional>
#include <string_view>

namespace skylanders::portal {

// The toy an object's name stands for, nothing for a name that isn't a Skylander's.
inline std::optional<uint32_t> ToyOfObjectName(std::string_view name) {
  uint32_t number = 0;
  size_t digits = 0;
  while (digits < name.size() && name[digits] >= '0' && name[digits] <= '9' && digits < 5) {
    number = number * 10 + uint32_t(name[digits++] - '0');
  }
  if (digits < 3 || digits > 4 || digits >= name.size() || name[digits] != '_') return std::nullopt;
  // Trap Team's villains have the numbers of the Swap Force bottoms: "1001_ChompyMage" and "1001_FreeRanger_Bot".
  if (number >= 1000 && number < 2000 && name.find("_Bot") == std::string_view::npos) return std::nullopt;
  // Trap Team's Minis from the older games' sidekicks: a folder of their own, the toy kept its old number.
  switch (number) {
    case 494: return 543;  // Eye Small
    case 495: return 505;  // Terrabite
    case 496: return 542;  // Mini Jini
    case 497: return 540;  // Barkley
    case 498: return 514;  // Gill Runt
    case 499: return 526;  // Whisper Elf
    case 500: return 541;  // Thumpling
    case 501: return 519;  // Trigger Snappy
    case 505: return 510;  // Drobit
    default: return number;
  }
}

// The toy whose folder a figure's object comes from: Dark Spyro (28) and the Legendary Bash, Spyro, Trigger Happy and
// Chop Chop (404, 416, 419, 430) have toy numbers of their own, but are a second look in 016_, 004_, ...
inline uint32_t FolderToy(uint32_t toy) {
  if (toy == 28) return 16;
  if (toy == 404 || toy == 416 || toy == 419 || toy == 430) return toy - 400;
  return toy;
}

}  // namespace skylanders::portal
