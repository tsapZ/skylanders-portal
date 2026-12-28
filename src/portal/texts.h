#pragma once

// Our own texts (menus, messages, the launcher) in more languages than the two in the code. The code keeps its pairs, English and
// German; for any other language the English text is the key into lang/<language>.txt (lang/README.md), and a text without an
// entry stays English. So `german` as a parameter means "the German text", and false "the English one or its translation":
// what must stay English (logs, files) doesn't go through here.
//
// The language is the program's, one at a time: SetLanguage() by whoever reads the setting. T() can be called from any thread;
// what it returns stays valid until the program ends.

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <initializer_list>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::texts {

// `english` in the program's language: the text itself for English and German, and where the file has no translation. A text of
// several lines is looked up as a whole, then line by line (settings put their explanations together that way). Spaces around
// it are kept as they are in the English.
const char* T(const char* english);
// The same where English has one word for two things ("Off": switched off, or the way down): the file's entry with that German
// text beside it comes first.
const char* T(const char* english, const char* german_text);
std::string T(const std::string& english);
std::string T(const std::string& english, const std::string& german_text);

// Between a label and its value, put together in the code ("Mode: Normal"): French has a space before it,
// one that never breaks the line.
const char* Colon();
inline const char* Pick(bool german, const char* english, const char* german_text) {
  return german ? german_text : T(english, german_text);
}

// `text` with each "%s" or "{}" replaced by the next of `values`; one too many of either does nothing. For translated texts
// instead of fmt::format, which wants its text at compile time.
std::string Fill(std::string_view text, std::initializer_list<std::string> values);

// `text` with plain spaces for non-breaking ones (French has them before : ! ?), for a text a game draws with its own font:
// Spyro's Adventure's has no such letter, and its French texts don't use it. The Polish letters become plain ones too (a for the a
// with a tail, l for the l with a stroke): the games were never sold in Polish, their fonts lack them. The o with an accent stays.
std::string PlainSpaces(std::string text);

// --- languages ---

// The languages there is a file for in the program (their names as the `language` setting has them: "french"), and English and
// German first.
std::vector<std::string> Languages();
// A language by its own name ("Fran\xC3\xA7ais"); the name itself for an unknown one.
std::string OwnName(std::string_view language);

// The language of all texts from now on. `beside`: the folder of the program; a lang/<language>.txt or <language>.txt in it goes
// over the built-in one, entry by entry, so a player can try a correction at once. Unknown languages are English.
void SetLanguage(std::string_view language, const std::filesystem::path& beside = {});
std::string Language();

// A further built-in file of `language` (the launcher's own texts). Before SetLanguage().
void AddBuiltIn(std::string_view language, std::string_view file);

// The menus' language when the game runs with these Xbox 360 numbers (XGetLanguage and the country, which the games' own
// localization.cpp set from their `language` setting): "english" for one we don't know.
std::string LanguageOfConsole(uint32_t language, uint32_t country);
// The menus' language when they follow the game. `setting`: the game's own `language` setting, `console`: what it runs in
// (LanguageOfConsole), `system`: the PC's language (SystemTextLanguage), "" for one we don't know. A language the player chose
// for the game wins; on "auto" it is the PC's if we have texts for it (the game takes that one too when its disc has it, and
// falls back to another when not: no disc has Polish), else the game's.
std::string LanguageOfMenus(std::string_view setting, std::string_view console, std::string_view system);

// --- the file ---

struct Entry {
  std::string english, german, text;  // german: only where it tells two meanings apart
};
// The usable entries of a file: at most kMaxFile bytes of UTF-8 are read, texts without control characters, no longer than
// eight times the English and 200 more, with the same printf and fmt places in the same order (so a translation can never
// make snprintf read a value that isn't there). `refused`: one line per entry that isn't used.
inline constexpr size_t kMaxFile = 2 * 1024 * 1024;
std::vector<Entry> ReadEntries(std::string_view file, std::vector<std::string>* refused = nullptr);
// The places for values of a text, in order: "%s", "%zu", "{}".
std::vector<std::string> Places(std::string_view text);
bool SamePlaces(std::string_view english, std::string_view text);

}  // namespace skylanders::texts
