#pragma once

// The text of a short message at the top of the screen (portal_menu.cpp Toast): its lines and how long it stays. No drawing
// library here: the caller says how wide a text is.

#include <algorithm>
#include <cstddef>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::toast_text {

// The end of the letter that begins at `i`: its UTF-8 bytes stay together.
inline size_t LetterEnd(std::string_view text, size_t i) {
  ++i;
  while (i < text.size() && (static_cast<unsigned char>(text[i]) & 0xC0) == 0x80) ++i;
  return i;
}

inline size_t Letters(std::string_view text) {
  size_t letters = 0;
  for (size_t i = 0; i < text.size(); i = LetterEnd(text, i)) ++letters;
  return letters;
}

// `text` in lines no wider than `width`, broken at its spaces; a word wider than that alone (a file name) is broken
// between two letters. A line break in the text stays one, and a line that fits is kept as it is. `measure(string_view)`
// gives a text's width. An empty text is one empty line.
template <typename Measure>
std::vector<std::string> Lines(std::string_view text, float width, const Measure& measure) {
  std::vector<std::string> lines;
  const auto wrap = [&](std::string_view part) {
    if (part.empty() || measure(part) <= width) {
      lines.emplace_back(part);
      return;
    }
    const size_t before = lines.size();
    std::string line;
    for (size_t i = 0; i < part.size();) {
      if (part[i] == ' ') {
        ++i;
        continue;
      }
      std::string_view word = part.substr(i, part.find(' ', i) - i);
      i += word.size();
      if (!line.empty()) {
        if (measure(line + " " + std::string(word)) <= width) {
          line.append(" ").append(word);
          continue;
        }
        lines.push_back(std::move(line));
        line.clear();
      }
      while (measure(word) > width) {
        // One letter at least, however narrow the room is.
        size_t end = LetterEnd(word, 0);
        while (end < word.size() && measure(word.substr(0, LetterEnd(word, end))) <= width) end = LetterEnd(word, end);
        if (end >= word.size()) break;
        lines.emplace_back(word.substr(0, end));
        word.remove_prefix(end);
      }
      line = word;
    }
    if (!line.empty() || lines.size() == before) lines.push_back(std::move(line));  // nothing but spaces: an empty one
  };
  for (size_t from = 0;;) {
    const size_t to = text.find('\n', from);
    wrap(text.substr(from, to - from));
    if (to == std::string_view::npos) return lines;
    from = to + 1;
  }
}

// Where the message begins, in lines of a screen of 1080. Usually under the players' wishes (`under`, 60 without any). `edge`: at
// the very top, for what the player reads in a menu of the game: with one line it ends above the heading of the pause menu in all
// six (the highest one, SuperChargers' quest, begins at 84; Spyro's heading at 115). With wishes there it stays under them.
inline constexpr float kEdgeTop = 4.0f;
inline float Top(bool edge, bool wishes, float under) { return edge && !wishes ? kEdgeTop : under; }

// The seconds a text stays: 2.4 for up to 50 letters, longer ones more, up to 7. `least` is what the caller asks for.
inline float Seconds(std::string_view text, float least) {
  const float over = static_cast<float>(Letters(text)) - 50.0f;
  return std::max(least, std::clamp(2.4f + 0.045f * over, 2.4f, 7.0f));
}

}  // namespace skylanders::toast_text
