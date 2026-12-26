#include "portal/mod_words.h"

#include <optional>
#include <string_view>

namespace skylanders::portal {
namespace {

bool Has(std::string_view text, std::string_view part) { return text.find(part) != std::string_view::npos; }

// What stands between `before` at the start and `after` at the end, or nullopt.
std::optional<std::string> Between(std::string_view text, std::string_view before, std::string_view after) {
  if (text.size() < before.size() + after.size() || !text.starts_with(before) || !text.ends_with(after)) return std::nullopt;
  return std::string(text.substr(before.size(), text.size() - before.size() - after.size()));
}

// A game's key in a mod.toml as its name; the names are the same in both languages.
std::string GameName(const std::string& key) {
  struct Name {
    const char *key, *name;
  };
  static constexpr Name kNames[] = {{"ssa", "Spyro's Adventure"},   {"giants", "Giants"},
                                    {"swapforce", "Swap Force"},    {"trapteam", "Trap Team"},
                                    {"superchargers", "SuperChargers"}, {"imaginators", "Imaginators"}};
  for (const Name& n : kNames) {
    if (key == n.key) return n.name;
  }
  return key;
}

// What is wrong in a line of mod.toml (ParseModManifest), after "mod.toml line 3: ".
std::string ManifestLineText(const std::string& what, bool german) {
  if (what == "expected key = value" || what == "expected a key before =") {
    return german ? "Dort muss so etwas stehen: name = \"Mein Mod\"" : "It has to look like this: name = \"My mod\"";
  }
  if (const auto key = Between(what, "", " twice")) {
    return german ? *key + " steht schon weiter oben. L\xC3\xB6sch eine der beiden Zeilen."
                  : *key + " is there already further up. Delete one of the two lines.";
  }
  if (Has(what, " needs a list: ") || Has(what, "expected , or ]")) {
    const std::string key = what.substr(0, what.find_first_of(" :"));
    return german ? "Bei " + key + " muss eine Liste stehen, alles in einer Zeile: " + key + " = [\"a\", \"b\"]"
                  : key + " needs a list, all on one line: " + key + " = [\"a\", \"b\"]";
  }
  if (Has(what, ": expected a value in quotes") || Has(what, ": expected a closing quote")) {
    const std::string key = what.substr(0, what.find(':'));
    return german ? "Der Text bei " + key + " muss in Anf\xC3\xBChrungszeichen stehen, vorn und hinten."
                  : "The text of " + key + " has to be in quotes, at its start and its end.";
  }
  if (Has(what, "an unknown escape ")) {
    return german ? "Vor einem \\ im Text muss noch ein \\ stehen." : "A \\ in the text needs another \\ before it.";
  }
  if (what == "something after the list" || what == "something after the value") {
    return german ? "Hinter dem Wert steht noch etwas. L\xC3\xB6sch es oder setz ein # davor."
                  : "There is something after the value. Delete it or put a # before it.";
  }
  return what;
}

}  // namespace

std::string ModProblemText(const std::string& problem, bool german) {
  if (problem.starts_with("the folder's name can only have letters")) {
    return german ? "Benenne den Ordner um. Erlaubt sind nur Buchstaben ohne Umlaute, Ziffern, Punkt, - und _."
                  : "Rename its folder. Only the letters a to z, digits, dots, - and _ are allowed.";
  }
  if (problem == "no mod.toml") {
    return german ? "In seinem Ordner fehlt die Datei mod.toml. Lade den Mod noch einmal und entpack ihn ganz."
                  : "The file mod.toml is missing from its folder. Download the mod again and unpack all of it.";
  }
  if (problem == "mod.toml is too long") {
    return german ? "Seine Datei mod.toml ist zu gro\xC3\x9F (h\xC3\xB6" "chstens 64 KB)." : "Its file mod.toml is too "
                    "large (64 KB at most).";
  }
  if (const auto id = Between(problem, "mod.toml says id \"", "\": the folder must be called that")) {
    return german ? "Sein Ordner hei\xC3\x9Ft falsch. Benenne ihn um in: " + *id : "Its folder has the wrong name. "
                    "Rename it to: " + *id;
  }
  if (problem.starts_with("mod.toml doesn't say which game it is for")) {
    return german ? "In seiner mod.toml steht nicht, f\xC3\xBCr welches Spiel er ist. Es fehlt eine Zeile wie game = \"giants\""
                  : "Its mod.toml doesn't say which game it is for. It needs a line like game = \"giants\"";
  }
  if (problem.starts_with("mod.toml line ")) {
    const size_t colon = problem.find(": ");
    if (colon != std::string::npos) {
      const std::string line = problem.substr(14, colon - 14), what = problem.substr(colon + 2);
      return (german ? "Fehler in Zeile " + line + " seiner mod.toml. " : "Mistake in line " + line + " of its mod.toml. ") +
             ManifestLineText(what, german);
    }
  }
  if (problem == "not in the mods folder") {
    return german ? "Er liegt nicht mehr im Mods-Ordner." : "It isn't in the mods folder any more.";
  }
  if (const auto game = Between(problem, "made for another game (", ")")) {
    return german ? "Er ist f\xC3\xBCr ein anderes Spiel gemacht: " + GameName(*game) + "."
                  : "It is made for another game: " + GameName(*game) + ".";
  }
  if (problem == "made for another disc") {
    return german ? "Er ist f\xC3\xBCr eine andere Disc dieses Spiels gemacht." : "It is made for another disc of this game.";
  }
  if (problem == "no files folder") {
    return german ? "In seinem Ordner fehlt der Ordner files. Lade den Mod noch einmal und entpack ihn ganz."
                  : "The folder files is missing from its folder. Download the mod again and unpack all of it.";
  }
  if (const auto need = Between(problem, "needs ", " switched on")) {
    return german ? "Er braucht einen anderen Mod: " + *need + ". Schalte den auch an."
                  : "It needs another mod: " + *need + ". Switch that one on too.";
  }
  if (const auto other = Between(problem, "can't run with ", "")) {
    return german ? "Er geht nicht zusammen mit " + *other + ". Schalte einen von beiden aus."
                  : "It doesn't work together with " + *other + ". Switch one of the two off.";
  }
  return problem + ".";
}

}  // namespace skylanders::portal
