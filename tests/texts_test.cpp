// Our texts in further languages (portal/texts.h): the file, the lookup and what an untrusted file can't do.
#include "portal/texts.h"

#include <filesystem>
#include <fstream>
#include <string>

#include "portal/texts_files.h"
#include "test_util.h"

using namespace skylanders;

int main() {
  // The file: entries, a meaning told by the German text, comments, line ends of either kind, what isn't usable.
  {
    std::vector<std::string> refused;
    const auto entries = texts::ReadEntries(
        "\xEF\xBB\xBF# a comment\r\n[Settings menu]\r\nen: Off\r\nfr: Non\r\n\nen: Off\nde: Runter\nfr: Bas\n"
        "en: Not yet\nfr:\n"
        "en: %s falls\nfr: %d tombe\n"
        "en: Two\\nlines\nfr: Deux\\nlignes\n"
        "nonsense\n"
        "fr: alone\n"
        "en: Broken\nfr: \xC3\n",
        &refused);
    CHECK(entries.size() == 3);
    CHECK(entries[0].english == "Off" && entries[0].german.empty() && entries[0].text == "Non");
    CHECK(entries[1].german == "Runter" && entries[1].text == "Bas");
    CHECK(entries[2].english == "Two\nlines" && entries[2].text == "Deux\nlignes");
    CHECK(refused.size() == 4);  // %s against %d, nonsense, alone, broken UTF-8
    CHECK(texts::ReadEntries(std::string(texts::kMaxFile + 1, 'x')).empty());
    CHECK(texts::ReadEntries("en: Hi\nfr: " + std::string(1000, 'a') + "\n").empty());
  }
  // Places for values: the same ones in the same order.
  CHECK(texts::SamePlaces("%zu of %zu", "%zu sur %zu"));
  CHECK(!texts::SamePlaces("%s: %u", "%u : %s"));
  CHECK(!texts::SamePlaces("Level", "Niveau %n"));
  CHECK(!texts::SamePlaces("Level", "50 % de"));  // printf reads "% d"
  CHECK(texts::SamePlaces("12 % of it", "12 % de cela"));
  CHECK(texts::SamePlaces("{} fell", "{} est tomb\xC3\xA9"));
  CHECK(!texts::SamePlaces("{} fell", "{:>99999} est tomb\xC3\xA9"));
  CHECK(texts::Fill("%s and {}, %s", {"a", "%s"}) == "a and %s, ");
  // "Zywiol, Dolaczy" with its Polish letters; the games' fonts have the o with an accent
  CHECK(texts::PlainSpaces("\xC5\xBBywio\xC5\x82 Do\xC5\x82\xC4\x85" "czy \xC3\xB3") == "Zywiol Dolaczy \xC3\xB3");
  CHECK(texts::PlainSpaces("Oui\xC2\xA0!\xC2\xA0\xC2\xA0\xC3\xA9") == "Oui !  \xC3\xA9");

  // The lookup, with a file beside the program over the built-in one. In a language that never gets a lang/<language>.txt, so only
  // these entries count (the menus use "spanish" for it).
  texts::AddBuiltIn("spanish_latam",
                    "en: Off\npl: Wy\xC5\x82\nen: Off\nde: Runter\npl: D\xC3\xB3\xC5\x82\nen: Player\npl: Gracz\nen: One.\npl: Raz.\n"
                    "en: Two.\npl: Dwa.\nen: level finished\npl: poziom\n");
  const std::filesystem::path folder = std::filesystem::temp_directory_path() / "skylanders_texts_test";
  std::filesystem::create_directories(folder);
  std::ofstream(folder / "spanish_latam.txt", std::ios::binary) << "en: Player\npl: Gracz!\n";
  CHECK(std::string(texts::T("Off")) == "Off");  // English until a language is set
  texts::SetLanguage("spanish_latam", folder);
  std::filesystem::remove_all(folder);
  CHECK(texts::Language() == "spanish_latam");
  CHECK(std::string(texts::T("Off")) == "Wy\xC5\x82");
  CHECK(std::string(texts::T("Off", "Runter")) == "D\xC3\xB3\xC5\x82");
  CHECK(std::string(texts::T("Off", "Aus")) == "Wy\xC5\x82");
  CHECK(std::string(texts::T("Player")) == "Gracz!");
  CHECK(std::string(texts::T("Player 2")) == "Gracz! 2");
  CHECK(std::string(texts::T(" level finished")) == " poziom");
  CHECK(std::string(texts::T("3: level finished")) == "3: poziom");
  CHECK(std::string(texts::T("3: Unknown")) == "3: Unknown");
  CHECK(std::string(texts::T("360")) == "360");
  CHECK(std::string(texts::T("One.\n\nTwo.")) == "Raz.\n\nDwa.");
  CHECK(std::string(texts::T("\nTwo.\n3:")) == "\nDwa.\n3:");
  CHECK(std::string(texts::T("One.\nThree.")) == "One.\nThree.");  // no half translations
  CHECK(std::string(texts::T("")).empty());
  CHECK(std::string(texts::T("Unknown")) == "Unknown");
  CHECK(std::string(texts::Pick(true, "Off", "Aus")) == "Aus");
  const char* kept = texts::T("Player 2");
  texts::SetLanguage("german");
  CHECK(std::string(texts::T("Off")) == "Off");
  CHECK(std::string(kept) == "Gracz! 2");
  texts::SetLanguage("french");
  CHECK(std::string(texts::Colon()) == "\xC2\xA0: ");
  texts::SetLanguage("../../secrets");
  CHECK(texts::Language().empty());
  CHECK(std::string(texts::Colon()) == ": ");

  // The language of the game's Xbox 360 numbers.
  CHECK(texts::LanguageOfConsole(4, 0) == "french");
  CHECK(texts::LanguageOfConsole(1, 103) == "english");
  CHECK(texts::LanguageOfConsole(1, 74) == "dutch");
  CHECK(texts::LanguageOfConsole(1, 32) == "finnish");
  CHECK(texts::LanguageOfConsole(99, 0) == "english");

  // The menus' language: the game's setting, what the game runs in, the PC's.
  CHECK(texts::LanguageOfMenus("auto", "english", "polish") == "polish");      // no disc has it
  CHECK(texts::LanguageOfMenus("", "english", "french") == "french");          // this disc lacks it
  CHECK(texts::LanguageOfMenus("auto", "italian", "polish") == "polish");      // a disc without English
  CHECK(texts::LanguageOfMenus("auto", "german", "german") == "german");
  CHECK(texts::LanguageOfMenus("auto", "spanish", "english") == "spanish");    // the disc's language
  CHECK(texts::LanguageOfMenus("auto", "english", "japanese") == "english");   // no texts for it
  CHECK(texts::LanguageOfMenus("auto", "english", "finnish") == "finnish");
  CHECK(texts::LanguageOfMenus("auto", "english", "") == "english");
  CHECK(texts::LanguageOfMenus("english", "english", "polish") == "english");  // chosen by hand
  CHECK(texts::LanguageOfMenus("french", "french", "polish") == "french");
  CHECK(texts::LanguageOfMenus("spanish_latam", "spanish", "polish") == "spanish");
  CHECK(texts::LanguageOfMenus("german", "english", "polish") == "german");    // chosen, but not on the disc
  CHECK(texts::LanguageOfMenus("4", "french", "polish") == "french");          // a raw number

  // Every file in the program can be used as it is.
  for (const texts::BuiltInFile* file = texts::kBuiltInFiles; file->language; ++file) {
    std::vector<std::string> refused;
    CHECK(!texts::ReadEntries({reinterpret_cast<const char*>(file->bytes), file->size}, &refused).empty());
    for (const std::string& line : refused) std::printf("%s: %s\n", file->language, line.c_str());
    CHECK(refused.empty());
  }
  return Finish("texts");
}
