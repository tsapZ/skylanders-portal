#include "portal_rex/settings_file.h"

#include <algorithm>
#include <fstream>
#include <string>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/settings_lines.h"
#include "portal/whole_file.h"

namespace skylanders {
namespace {

std::string PathUtf8(const std::filesystem::path& path) {
  const std::u8string u8 = path.u8string();
  return std::string(u8.begin(), u8.end());
}

}  // namespace

void WriteSetting(const std::filesystem::path& path, std::string_view category,
                  std::string_view name, const std::string& toml_value) {
  std::vector<std::string> lines;
  {
    std::ifstream in(path, std::ios::binary);
    std::error_code ec;
    if (!in && std::filesystem::exists(path, ec)) {  // held by another program: written now, every other setting would go
      REXLOG_WARN("Settings: cannot read {}, {} is not kept", PathUtf8(path), name);
      return;
    }
    std::string line;
    while (std::getline(in, line)) lines.push_back(line);
  }
  const bool crlf = !lines.empty() && !lines[0].empty() && lines[0].back() == '\r';
  for (std::string& line : lines) {
    if (!line.empty() && line.back() == '\r') line.pop_back();
  }
  // The lines themselves: portal/settings_lines.cpp (unit tested). A file with nothing in it yet (no setup made it)
  // gets settings_version: a new file has had every one-time update, else a Fast render path chosen into it would
  // count as an older setup's at the next start (settings_schema.h: UpdateOldSettings).
  portal::SetSettingLine(lines, category, name, toml_value, kSettingsVersion);
  std::string text;
  for (const std::string& line : lines) text += line + (crlf ? "\r\n" : "\n");
  if (std::string why; !portal::WriteWholeFile(path, text, &why)) REXLOG_WARN("Settings: cannot write {}: {}", PathUtf8(path), why);
}

bool StoreSetting(const std::filesystem::path& path, std::string_view name,
                  const std::string& value) {
  const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(name);
  if (!info) {
    REXLOG_WARN("Settings: no setting {}", name);
    return false;
  }
  // Copied out: the pointer is only valid until the registry changes.
  const std::string category = info->category;
  const rex::cvar::FlagType type = info->type;
  const rex::cvar::Lifecycle lifecycle = info->lifecycle;
  const std::vector<std::string> allowed = info->constraints.allowed_values;
  if (!allowed.empty() && std::find(allowed.begin(), allowed.end(), value) == allowed.end()) {
    REXLOG_WARN("Settings: {} does not take '{}'", name, value);
    return false;
  }
  // Start-up-only settings refuse a new value while running; they go into the file only.
  if (!rex::cvar::SetFlagByName(name, value) && lifecycle != rex::cvar::Lifecycle::kInitOnly) {
    REXLOG_WARN("Settings: {} rejected '{}'", name, value);
    return false;
  }
  REXLOG_INFO("Settings: {} = {}", name, value);
  if (path.empty()) return true;
  std::string toml = value;
  if (type == rex::cvar::FlagType::String) {
    toml.clear();
    for (char c : value) {
      if (c == '"' || c == '\\') toml += '\\';
      toml += c;
    }
    toml = "\"" + toml + "\"";
  }
  WriteSetting(path, category, name, toml);
  return true;
}

}  // namespace skylanders
