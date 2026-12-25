#pragma once

// Editing a Skylander's figure file: level, gold, path, upgrades, hat, nickname and Heroic Challenges, as Core of Light's figure page offers it.
// Figure bytes in, figure bytes out: no file is opened here, no portal is known, and the caller makes the backup.
//
// Only what the games can produce themselves. The limits are the ones of Imaginators' own code that loads a figure (82D64B00)
// and saves it (82D65438, the disc's program, read 2026-12-25), which upgrade needs which other one comes from the upgrade
// lists of the 208 characters on the Imaginators disc and the 168 on SuperChargers'.
//
// Written as a game saves: the older of the two save areas gets the new values with the next number and all of its
// checksums, the newer one stays as it is, so a write that is cut off leaves a good figure.

#include <array>
#include <cstdint>
#include <optional>
#include <string>

#include "portal/portal_device.h"

namespace skylanders::portal {

enum class EditRefusal {
  kNone,
  kImaginators,   // a Sensei or a creation crystal: signed by the maker, nothing of theirs is written
  kVehicle,       // other fields, not all of them known
  kNotSkylander,  // a trap, a magic item, an adventure pack
  kUnknown,       // the catalog doesn't know the toy
  kDamaged,       // the toy's header or its save data isn't whole
  kCryptoFailed,
};
// Whether this figure can be edited, and if not, why. A figure never played can.
EditRefusal WhyNotEditable(const FigureData& data);

// Which upgrades a Skylander has, as its bits lie on the figure: four basic ones and three on each path, or a Swapper's
// half's three and two.
struct UpgradeLayout {
  int basic = 4;
  int path = 3;
  bool half = false;  // a Swapper's half: its hat and nickname aren't offered (what the games keep there isn't known)
};
UpgradeLayout UpgradeLayoutOf(uint16_t id);

struct FigureEdit {
  uint32_t xp = 0;  // all games' parts together
  uint16_t gold = 0;
  uint8_t path = 0;                        // 0 none chosen yet, 1 the first, 2 the second
  uint8_t basic = 0;                       // bit n: the n-th basic upgrade
  std::array<uint8_t, 2> path_upgrades{};  // each path's the same way; the games keep those of the path not chosen
  bool soul_gem = false;
  bool wow_pow = false;  // only figures of a year with one have it: the caller knows from the figure's upgrade list
  uint16_t hat = 0;      // the games' hat number, 0 none
  std::string nickname;  // UTF-8
  uint32_t heroic = 0;   // Spyro's Adventure's 32 Heroic Challenges, a bit for each done one
  uint32_t giants_heroic = 0;  // Giants' own 24, the same way

  bool operator==(const FigureEdit&) const = default;
};
// What is on the figure now; a figure never played has nothing. nullopt when WhyNotEditable refuses it.
std::optional<FigureEdit> ReadFigureEdit(const FigureData& data);

// The highest level a Skylander gets to in any game; Spyro's Adventure stops at 10, Giants at 15.
inline constexpr int kMaxEditLevel = 20;
// XP at `level` when the edit has another one, else unchanged.
void SetLevel(FigureEdit& edit, int level);
int LevelOf(const FigureEdit& edit);

// The rules between the upgrades, so every state is one all games can come to: each row is bought from its first upgrade on,
// a path needs the basic ones, the Soul Gem too, a Wow Pow the Soul Gem. Stricter than the games in places (a Soul Gem can be
// bought first), never looser.
enum class UpgradeRow { kBasic, kPath1, kPath2, kSoulGem, kWowPow };
bool HasUpgrade(const FigureEdit& edit, UpgradeRow row, int n);
// With what it needs; taken away: with what needs it. An upgrade of the path not chosen chooses that path.
void SetUpgrade(FigureEdit& edit, const UpgradeLayout& layout, UpgradeRow row, int n, bool on);
// 1 or 2, with the basic upgrades; what was bought on the other path is kept. 0: no path, the upgrades of both gone.
void SetPath(FigureEdit& edit, const UpgradeLayout& layout, int path);

// Whether the games have a hat of this number (1 to 280 with holes).
bool HatExists(uint16_t hat);
inline constexpr int kMaxNickname = 15;  // characters, as the games write it
// What a nickname can be: at most kMaxNickname characters the figure can hold (one UTF-16 unit each), no control characters.
bool NicknameFits(const std::string& nickname);

// Whether the figure is one of Spyro's Adventure's or Giants', whose Heroic Challenges can be set: in each of the two sets
// all or none. Spyro's Adventure keeps nothing but its 32 bits on the figure and adds the bonuses up from them each time
// (82763630, 826A1B00), so level, gold and the rest have no part in it; Swap Force reads both sets (82A76698) and asks for
// no character.
bool HasHeroicChallenges(uint16_t id);
inline constexpr uint32_t kAllHeroicChallenges = 0xFFFFFFFF;
inline constexpr uint32_t kAllGiantsHeroicChallenges = 0xFFFFFF;

// `data` with `edit`; the same bytes when nothing differs. nullopt when WhyNotEditable refuses it, when a value that differs
// from the figure's is outside the rules above, or when the crypto provider fails. What isn't changed keeps its bytes, also
// values a game wouldn't write (an edited figure's 65535 gold). Read back and compared before it is handed out.
std::optional<FigureData> WriteFigureEdit(const FigureData& data, const FigureEdit& edit);

}  // namespace skylanders::portal
