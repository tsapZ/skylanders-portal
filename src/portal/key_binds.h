#pragma once

// What a key row of F4 > Keyboard (and of the launcher's page) holds: the SDK's names with commas between them, "L,LMB".
// Pure functions without ImGui or the SDK, for both programs, unit-tested (tests/key_binds_test.cpp).
//
// A row keeps its keys and its mouse click side by side. A new key takes the place of the keys, a new click that of the click:
// with everything replaced, a left click on A cost the keyboard its A (Core of Light #344).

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

}  // namespace skylanders::portal::key_binds
