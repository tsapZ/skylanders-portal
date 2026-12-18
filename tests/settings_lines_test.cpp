// settings_lines: one setting set in a settings file's lines, the rest of the file kept (portal_rex/settings_file.cpp's
// WriteSetting writes players' own settings files with it, so their comments and order must survive).

#include <string>
#include <vector>

#include "portal/settings_lines.h"
#include "test_util.h"

using namespace skylanders::portal;

int main() {
  // Keys: spaces around the name and the '=' don't count; comments, headers and lines without '=' have none.
  CHECK(SettingKeyOf("portal_mode = \"usb\"") == "portal_mode");
  CHECK(SettingKeyOf("  resolution_scale\t=2  # sharp") == "resolution_scale");
  CHECK(SettingKeyOf("# portal_mode = \"usb\"").empty());
  CHECK(SettingKeyOf("[\"Portal\"]").empty());
  CHECK(SettingKeyOf("just text").empty());
  CHECK(SettingKeyOf("").empty());

  // A comment starts at a '#' after the '=', outside quotes; an escaped quote doesn't end the string.
  CHECK(SettingCommentStart("a = 1 # one") == 6);
  CHECK(SettingCommentStart("a = \"#not\" # yes") == 11);
  CHECK(SettingCommentStart("a = \"x\\\"#still\" # c") == 16);
  CHECK(SettingCommentStart("a = \"plain\"") == std::string::npos);
  CHECK(SettingCommentStart("no equals # here") == std::string::npos);

  // The line of the setting is replaced in place, the comment kept in its column.
  {
    std::vector<std::string> lines = {"[\"Portal\"]", "portal_mode = \"usb\"         # the real portal", "x = 1"};
    SetSettingLine(lines, "Portal", "portal_mode", "\"software\"");
    CHECK(lines.size() == 3);
    CHECK(lines[1] == "portal_mode = \"software\"    # the real portal");
    CHECK(lines[0] == "[\"Portal\"]" && lines[2] == "x = 1");
  }
  // A new value longer than the comment's column: two spaces before the comment.
  {
    std::vector<std::string> lines = {"name = \"a\" # c"};
    SetSettingLine(lines, "Portal", "name", "\"a much longer value\"");
    CHECK(lines.size() == 1 && lines[0] == "name = \"a much longer value\"  # c");
  }
  // A setting not there yet goes right under its header, quoted or bare, trailing spaces after the header allowed.
  {
    std::vector<std::string> lines = {"[\"GPU\"]", "vsync = true", "", "[Portal]  ", "portal_mode = \"usb\""};
    SetSettingLine(lines, "Portal", "portal_menu_auto_open", "false");
    CHECK(lines.size() == 6);
    CHECK(lines.size() == 6 && lines[4] == "portal_menu_auto_open = false");
    CHECK(lines.size() == 6 && lines[5] == "portal_mode = \"usb\"");
  }
  // No header for it: a blank line, the header and the entry at the end.
  {
    std::vector<std::string> lines = {"[\"GPU\"]", "vsync = true"};
    SetSettingLine(lines, "Audio", "audio_mute", "true");
    CHECK(lines.size() == 5);
    CHECK(lines.size() == 5 && lines[2].empty() && lines[3] == "[\"Audio\"]" && lines[4] == "audio_mute = true");
  }
  // A commented-out line of the same name is left alone (it is no setting).
  {
    std::vector<std::string> lines = {"[\"Portal\"]", "# portal_mode = \"usb\""};
    SetSettingLine(lines, "Portal", "portal_mode", "\"software\"");
    CHECK(lines.size() == 3 && lines[1] == "portal_mode = \"software\"" && lines[2] == "# portal_mode = \"usb\"");
  }
  // A new file gets settings_version, an existing one never; nor does a write of settings_version itself.
  {
    std::vector<std::string> lines;
    SetSettingLine(lines, "GPU", "vsync", "false", 1);
    CHECK(lines.size() == 5);
    CHECK(lines.size() == 5 && lines[0] == "[\"GPU\"]" && lines[1] == "vsync = false" && lines[2].empty() &&
          lines[3] == "[\"Runtime\"]" && lines[4] == "settings_version = 1");
    std::vector<std::string> old = {"[\"GPU\"]", "vsync = true"};
    SetSettingLine(old, "GPU", "vsync", "false", 1);
    CHECK(old.size() == 2 && old[1] == "vsync = false");
    std::vector<std::string> version;
    SetSettingLine(version, "Runtime", "settings_version", "1", 1);
    CHECK(version.size() == 2 && version[1] == "settings_version = 1");
  }
  return Finish("settings_lines");
}
