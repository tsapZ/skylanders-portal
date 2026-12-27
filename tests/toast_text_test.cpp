// The lines of a short message and how long it stays (portal/toast_text.h).
#include "portal/toast_text.h"

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

namespace toast = skylanders::toast_text;

static int failures = 0;
static void Check(bool ok, const char* what) {
  if (ok) return;
  std::printf("FAILED: %s\n", what);
  ++failures;
}

// Every letter one wide.
static float Width(std::string_view text) { return float(toast::Letters(text)); }

static bool Is(std::string_view text, float width, const std::vector<std::string>& expected) {
  const std::vector<std::string> lines = toast::Lines(text, width, Width);
  if (lines == expected) return true;
  for (const std::string& line : lines) std::printf("  got \"%s\"\n", line.c_str());
  return false;
}

int main() {
  // What fits stays as it is, also its own spaces.
  Check(Is("Not enough coins.", 40, {"Not enough coins."}), "a short text");
  Check(Is("12345", 5, {"12345"}), "exactly as wide as the room");
  Check(Is("a  b ", 40, {"a  b "}), "the spaces of a text that fits");
  Check(Is("", 40, {""}), "an empty text is one empty line");

  // Broken at the spaces, none of them left at a line's end or beginning.
  Check(Is("one two three four", 9, {"one two", "three", "four"}), "at word borders");
  Check(Is("one two  three", 7, {"one two", "three"}), "two spaces at the break");
  Check(Is("one two three   ", 7, {"one two", "three"}), "spaces at the end");
  Check(Is("     ", 3, {""}), "nothing but spaces");
  Check(Is("one two three", 8, {"one two", "three"}), "the space itself doesn't fit");

  // The text's own line breaks.
  Check(Is("one\ntwo three", 40, {"one", "two three"}), "a line break stays");
  Check(Is("one two three\nfour", 7, {"one two", "three", "four"}), "and the lines round it wrap");
  Check(Is("one\n\ntwo\n", 40, {"one", "", "two", ""}), "empty lines stay");

  // A word wider than the room.
  Check(Is("abcdefghij", 4, {"abcd", "efgh", "ij"}), "a long word is broken");
  Check(Is("see abcdefghij now", 6, {"see", "abcdef", "ghij", "now"}), "a long word within a text");
  Check(Is("abcdefgh ij", 4, {"abcd", "efgh", "ij"}), "a long word that ends with its line");
  Check(Is("abc", 0, {"a", "b", "c"}), "no room at all: one letter a line");
  Check(Is("a b", 0, {"a", "b"}), "one letter that doesn't fit");

  // Umlauts (two bytes) and signs of three bytes stay whole.
  Check(Is("\xC3\xA4\xC3\xB6\xC3\xBC\xC3\x9F\xC3\x84", 2, {"\xC3\xA4\xC3\xB6", "\xC3\xBC\xC3\x9F", "\xC3\x84"}), "umlauts are not cut");
  Check(Is("\xE2\x80\x9E\xE2\x80\x9C\xE2\x80\x9E", 1, {"\xE2\x80\x9E", "\xE2\x80\x9C", "\xE2\x80\x9E"}), "nor quotation marks");
  Check(Is("Er h\xC3\xA4ngt \xC3\xBC" "ber", 8, {"Er h\xC3\xA4ngt", "\xC3\xBC" "ber"}), "umlauts count as one letter");

  // No line is wider than the room, and no letter gets lost.
  const std::string text =
      "Der Bericht liegt hier: Skylanders-problem-report-2026-12-24-2110-\xC3\xBC\xC3\xBC\xC3\xBC\xC3\xBC\xC3\xBC\xC3\xBC.txt und noch ein paar Worte";
  std::string all = text;
  std::erase(all, ' ');
  for (float width = 1; width < 130; ++width) {
    std::string joined;
    bool fits = true;
    for (const std::string& line : toast::Lines(text, width, Width)) {
      fits = fits && Width(line) <= width && !line.empty() && (static_cast<unsigned char>(line[0]) & 0xC0) != 0x80;
      joined += line;
    }
    std::erase(joined, ' ');
    Check(fits, "every line fits, begins with a whole letter and isn't empty");
    Check(joined == all, "nothing is lost");
  }

  // How long it stays.
  const auto near_to = [](float a, float b) { return std::abs(a - b) < 0.01f; };
  Check(near_to(toast::Seconds("", 2.4f), 2.4f) && near_to(toast::Seconds(std::string(50, 'a'), 2.4f), 2.4f), "short: 2.4 s");
  Check(toast::Seconds(std::string(90, 'a'), 2.4f) > 4.0f && toast::Seconds(std::string(90, 'a'), 2.4f) < 4.5f, "longer: more");
  Check(near_to(toast::Seconds(std::string(400, 'a'), 2.4f), 7.0f), "7 s at most");
  Check(near_to(toast::Seconds("short", 5.0f), 5.0f) && near_to(toast::Seconds(std::string(400, 'a'), 10.0f), 10.0f), "the caller's time is the least");
  std::string umlauts;
  for (int i = 0; i < 50; ++i) umlauts += "\xC3\xA4";
  Check(near_to(toast::Seconds(umlauts, 2.4f), 2.4f), "letters, not bytes");

  // Where it begins.
  Check(near_to(toast::Top(false, false, 60), 60) && near_to(toast::Top(false, true, 140), 140), "as always");
  Check(near_to(toast::Top(true, false, 60), toast::kEdgeTop), "over a menu of the game: at the edge");
  Check(near_to(toast::Top(true, true, 140), 140), "never over the wishes");

  std::printf(failures ? "%d failed\n" : "toast_text: all good\n", failures);
  return failures ? 1 : 0;
}
