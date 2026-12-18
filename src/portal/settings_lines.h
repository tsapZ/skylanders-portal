#pragma once

// One setting set in the lines of a TOML settings file, everything else kept: the user's comments, the order, the
// line ends. Plain logic for portal_rex/settings_file.cpp (WriteSetting does the file and the log around it), here so
// the unit tests can reach it without the runtime (tests/settings_lines_test.cpp).

#include <string>
#include <string_view>
#include <vector>

namespace skylanders::portal {

// The setting a line assigns ("portal_mode" for `portal_mode = "usb"   # comment`), or empty for a comment, a
// [category] header or a line without '='.
std::string SettingKeyOf(const std::string& line);

// Where a line's comment starts (a '#' outside a quoted string after the '='), or npos.
size_t SettingCommentStart(const std::string& line);

// Sets `name` to `toml_value` (already a TOML value: "true", "2", "\"text\"") in `lines` (one entry per line, without
// line ends): the line that assigns it is replaced, its comment kept (in its column if the new value leaves room);
// else the entry goes under its [category] header (["Portal"] or [Portal]); else a header and the entry go at the end.
// `settings_version` > 0 is for a file that had no lines: it gets ["Runtime"] settings_version too (a new file has had
// every one-time update; settings_schema.h). Lines that end in '\r' must be stripped before (WriteSetting keeps the
// file's CRLF itself).
void SetSettingLine(std::vector<std::string>& lines, std::string_view category, std::string_view name,
                    const std::string& toml_value, int settings_version = 0);

}  // namespace skylanders::portal
