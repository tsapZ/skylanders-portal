#include "portal/settings_lines.h"

namespace skylanders::portal {

size_t SettingCommentStart(const std::string& line) {
  const size_t eq = line.find('=');
  if (eq == std::string::npos) return std::string::npos;
  bool quoted = false;
  for (size_t i = eq + 1; i < line.size(); ++i) {
    if (line[i] == '\\' && quoted) {
      ++i;
    } else if (line[i] == '"') {
      quoted = !quoted;
    } else if (line[i] == '#' && !quoted) {
      return i;
    }
  }
  return std::string::npos;
}

std::string SettingKeyOf(const std::string& line) {
  const size_t start = line.find_first_not_of(" \t");
  if (start == std::string::npos || line[start] == '#' || line[start] == '[') return {};
  const size_t eq = line.find('=', start);
  if (eq == std::string::npos) return {};
  std::string key = line.substr(start, eq - start);
  key.erase(key.find_last_not_of(" \t") + 1);
  return key;
}

void SetSettingLine(std::vector<std::string>& lines, std::string_view category, std::string_view name,
                    const std::string& toml_value, int settings_version) {
  const bool new_file = lines.empty();
  const std::string entry = std::string(name) + " = " + toml_value;
  bool done = false;
  for (std::string& line : lines) {
    if (SettingKeyOf(line) == name) {
      // The comment after the value stays, in its column if the new value leaves room.
      const size_t comment = SettingCommentStart(line);
      std::string replaced = entry;
      if (comment != std::string::npos) {
        replaced.append(comment > replaced.size() + 1 ? comment - replaced.size() : 2, ' ');
        replaced += line.substr(comment);
      }
      line = replaced;
      done = true;
      break;
    }
  }
  if (!done) {
    const std::string quoted = "[\"" + std::string(category) + "\"]";
    const std::string bare = "[" + std::string(category) + "]";
    for (size_t i = 0; i < lines.size() && !done; ++i) {
      std::string header = lines[i];
      header.erase(header.find_last_not_of(" \t") + 1);
      if (header == quoted || header == bare) {
        lines.insert(lines.begin() + ptrdiff_t(i) + 1, entry);
        done = true;
      }
    }
  }
  if (!done) {
    if (!lines.empty() && !lines.back().empty()) lines.emplace_back();
    lines.push_back("[\"" + std::string(category) + "\"]");
    lines.push_back(entry);
  }
  if (new_file && settings_version > 0 && name != "settings_version") {
    lines.emplace_back();
    lines.push_back("[\"Runtime\"]");
    lines.push_back("settings_version = " + std::to_string(settings_version));
  }
}

}  // namespace skylanders::portal
