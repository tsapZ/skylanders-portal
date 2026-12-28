#pragma once

// How large the game draws, for the text of F4 > Graphics > Resolution and for a problem report (Core of Light #339: 4x on a
// laptop card with 4 GB and a 1366x768 screen, 3 FPS). No SDK here, for tests/picture_size_test.cpp.

#include <algorithm>
#include <cstdint>
#include <string>
#include <string_view>

namespace skylanders::portal {

struct PixelSize {
  int width = 0, height = 0;
  explicit operator bool() const { return width > 0 && height > 0; }
  bool operator==(const PixelSize&) const = default;
};

inline std::string SizeText(PixelSize size) { return std::to_string(size.width) + "x" + std::to_string(size.height); }

// The first "<width>x<height>" in a text: a setting's value ("1280x720") or its name in the menu ("Original (1040x620)").
// None in "" or "2x (1440p)".
inline PixelSize SizeIn(std::string_view text) {
  const auto digit = [&](size_t i) { return i < text.size() && text[i] >= '0' && text[i] <= '9'; };
  for (size_t x = text.find('x'); x != std::string_view::npos; x = text.find('x', x + 1)) {
    size_t from = x, to = x + 1;
    while (from > 0 && digit(from - 1)) --from;
    while (digit(to)) ++to;
    // Five digits are more than any picture has, and no int overflows.
    if (from == x || to == x + 1 || x - from > 5 || to - x - 1 > 5) continue;
    PixelSize size;
    for (size_t i = from; i < x; ++i) size.width = size.width * 10 + (text[i] - '0');
    for (size_t i = x + 1; i < to; ++i) size.height = size.height * 10 + (text[i] - '0');
    if (size) return size;
  }
  return {};
}

// What the 3D world is drawn at. `chosen`: scene_size, none for the console's own size, `console`. `larger_fits`: false with
// the standard Vulkan renderer, where a scene larger than the console's stays the console's (the games' scene_size_hook.cpp).
// To the pixel it can be a little less: the games draw 1280x720 as 1280x704.
inline PixelSize DrawnSize(PixelSize chosen, PixelSize console, bool larger_fits, int scale) {
  PixelSize scene = chosen ? chosen : console;
  if (console && !larger_fits && int64_t(scene.width) * scene.height > int64_t(console.width) * console.height) scene = console;
  scale = std::max(scale, 1);
  return {scene.width * scale, scene.height * scale};
}

// The graphics card's memory in bytes, as Windows counts it for this game.
struct CardMemory {
  uint64_t card = 0;    // on the card itself
  uint64_t used = 0;    // by the game, on the card (for one inside the processor: of the PC's memory)
  uint64_t budget = 0;  // what Windows lets the game have there right now; more than that is moved out and gets slow
  uint64_t shared = 0;  // the PC's memory the game uses for the card besides
};

// The report's line: "4096 MB on the card, 3900 MB used by the game (3300 MB allowed) and 1200 MB of the PC's; 3D scene 1280x720
// at 4x, picture 5120x2880, window 1366x768". What isn't known is left out.
inline std::string GraphicsMemoryText(const CardMemory& memory, std::string_view scene_size, std::string_view scale,
                                      PixelSize picture, PixelSize window) {
  const auto mb = [](uint64_t bytes) { return std::to_string(bytes >> 20) + " MB"; };
  std::string text;
  if (memory.used) {
    text = mb(memory.card) + " on the card, " + mb(memory.used) + " used by the game (" + mb(memory.budget) + " allowed) and " +
           mb(memory.shared) + " of the PC's; ";
  }
  text += "3D scene " + std::string(scene_size.empty() ? "of the console" : scene_size) + " at " + std::string(scale) + "x";
  if (picture) text += ", picture " + SizeText(picture);
  if (window) text += ", window " + SizeText(window);
  return text;
}

}  // namespace skylanders::portal
