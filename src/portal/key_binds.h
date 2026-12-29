#pragma once

// What a key row of F4 > Keyboard (and of the launcher's page) holds: the SDK's names with commas between them, "L,LMB".
// Pure functions without ImGui or the SDK, for both programs, unit-tested (tests/key_binds_test.cpp).
//
// A row keeps its keys and its mouse click side by side. A new key takes the place of the keys, a new click that of the click:
// with everything replaced, a left click on A cost the keyboard its A (Core of Light #344).

#include <optional>
#include <string>
#include <string_view>
#include <vector>

namespace skylanders::portal::key_binds {

inline bool IsClick(std::string_view name) { return name == "LMB" || name == "RMB" || name == "MMB"; }

inline std::vector<std::string> Split(std::string_view value) {
  std::vector<std::string> names(1);
  for (char c : value) {
    if (c == ',') {
      names.emplace_back();
    } else if (c != ' ') {
      names.back().push_back(c);
    }
  }
  std::erase_if(names, [](const std::string& name) { return name.empty(); });
  return names;
}

inline std::string Join(const std::vector<std::string>& names) {
  std::string value;
  for (const std::string& name : names) value += (value.empty() ? "" : ",") + name;
  return value;
}

// The row after the player pressed `name` for it: a key replaces its keys, a click its click.
inline std::string With(std::string_view value, std::string_view name) {
  std::vector<std::string> names = Split(value);
  std::erase_if(names, [&](const std::string& old) { return IsClick(old) == IsClick(name); });
  names.insert(IsClick(name) ? names.end() : names.begin(), std::string(name));
  return Join(names);
}

// Another row after that: the same click no longer presses its button too. Empty when the row had nothing else.
inline std::string Without(std::string_view value, std::string_view click) {
  std::vector<std::string> names = Split(value);
  std::erase_if(names, [&](const std::string& old) { return old == click; });
  return Join(names);
}

// The keys of a row without its clicks, and its clicks alone.
inline std::string Part(std::string_view value, bool clicks) {
  std::vector<std::string> names = Split(value);
  std::erase_if(names, [&](const std::string& name) { return IsClick(name) != clicks; });
  return Join(names);
}

// The rows that attack. Spyro's Adventure attacks with A and X, the later games with X and Y, so its mouse buttons are on
// other rows than the SDK's (Core of Light #344).
struct AttackRows {
  std::optional<std::string> a, x, y;  // none: the settings file doesn't name the row
};
inline constexpr std::string_view kSpyroA = "Semicolon,Space,LMB", kSpyroX = "L,RMB", kSpyroY = "P";

// What the three rows are in Spyro's Adventure, with what the file says. A row the file doesn't name gets no click another
// one has already. A file from before that change with another key for A alone keeps the left click on X: nowhere else has it.
inline AttackRows SpyroRows(const AttackRows& file) {
  AttackRows out = file;
  const auto named = [&](std::string_view click) {
    for (const std::optional<std::string>* row : {&out.a, &out.x, &out.y}) {
      if (!*row) continue;
      for (const std::string& name : Split(**row)) {
        if (name == click) return true;
      }
    }
    return false;
  };
  if (!out.a) out.a = named("LMB") ? Without(kSpyroA, "LMB") : std::string(kSpyroA);
  if (!out.x) out.x = !named("LMB") ? "L,LMB" : named("RMB") ? Without(kSpyroX, "RMB") : std::string(kSpyroX);
  if (!out.y) out.y = named("RMB") ? std::string(kSpyroY) : std::string(kSpyroY) + ",RMB";
  return out;
}

}  // namespace skylanders::portal::key_binds
