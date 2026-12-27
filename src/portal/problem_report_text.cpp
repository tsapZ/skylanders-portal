#include "portal_rex/problem_report.h"

#include <algorithm>
#include <cstdint>
#include <deque>
#include <fstream>
#include <iterator>
#include <string_view>
#include <system_error>
#include <unordered_map>

namespace skylanders {
namespace fs = std::filesystem;
namespace {

// The report keeps the newest few logs and notes, and only the end of a log, so a long session
// still makes a report a player can attach.
constexpr size_t kMaxLogs = 4;
constexpr size_t kMaxNotes = 3;
constexpr std::uintmax_t kMaxLogBytes = 512 * 1024;
// So much of a log is read before its repeated lines are collapsed.
constexpr std::uintmax_t kMaxLogRead = 4 * 1024 * 1024;
// The sessions before the newest: their start (PC, version, settings) and their end.
constexpr size_t kOlderLogStart = 32 * 1024;
constexpr size_t kOlderLogEnd = 96 * 1024;

enum class FileKind { kToml, kLog, kNote };

struct DatedFile {
  fs::path path;
  fs::file_time_type time;
};

char LowerAscii(char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; }

bool SameIgnoringAsciiCase(std::string_view a, std::string_view b) {
  if (a.size() != b.size()) return false;
  for (size_t i = 0; i < a.size(); ++i) {
    if (LowerAscii(a[i]) != LowerAscii(b[i])) return false;
  }
  return true;
}

bool StartsWithIgnoringAsciiCase(std::string_view text, std::string_view prefix) {
  return text.size() >= prefix.size() && SameIgnoringAsciiCase(text.substr(0, prefix.size()), prefix);
}

bool EndsWithIgnoringAsciiCase(std::string_view text, std::string_view suffix) {
  return text.size() >= suffix.size() &&
         SameIgnoringAsciiCase(text.substr(text.size() - suffix.size()), suffix);
}

// UTF-8 form of a path. Unlike path::string(), never throws for characters outside the ANSI code
// page.
std::string Utf8(const fs::path& path) {
  const std::u8string text = path.u8string();
  return std::string(reinterpret_cast<const char*>(text.data()), text.size());
}

// A letter, a digit or a byte of a UTF-8 character: what a name is made of.
bool WordByte(char c) {
  const auto u = static_cast<unsigned char>(c);
  return (u >= 'a' && u <= 'z') || (u >= 'A' && u <= 'Z') || (u >= '0' && u <= '9') || u >= 0x80;
}

// Whether `word` (found at `pos`) stands on its own there: no letter or digit right before or after
// it, at the ends where the word itself starts or ends with one. Without this a short name went
// out inside ordinary words, and the words gave it away: a computer named "tim" turned the log's
// "frame time" into "frame %COMPUTERNAME%e".
bool StandsAlone(std::string_view text, size_t pos, std::string_view word) {
  if (WordByte(word.front()) && pos > 0 && WordByte(text[pos - 1])) return false;
  const size_t end = pos + word.size();
  if (WordByte(word.back()) && end < text.size() && WordByte(text[end])) return false;
  return true;
}

std::string Private(const std::string& text,
                    const std::vector<std::pair<std::string, std::string>>& words) {
  std::string out;
  out.reserve(text.size());
  size_t pos = 0;
  while (pos < text.size()) {
    const std::pair<std::string, std::string>* match = nullptr;
    for (const auto& word : words) {
      if (word.first.empty() || word.first.size() > text.size() - pos) continue;
      if (SameIgnoringAsciiCase(std::string_view(text).substr(pos, word.first.size()), word.first) &&
          StandsAlone(text, pos, word.first) && (!match || word.first.size() > match->first.size())) {
        match = &word;
      }
    }
    if (match) {
      out += match->second;
      pos += match->first.size();
    } else {
      out += text[pos++];
    }
  }
  return out;
}

std::string ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// The last `max_bytes` of a file: a log's end says what just went wrong, its start usually doesn't.
std::string ReadTail(const fs::path& path, std::uintmax_t max_bytes) {
  std::ifstream in(path, std::ios::binary | std::ios::ate);
  if (!in) return {};
  const std::streamoff size = in.tellg();
  if (size <= 0) return {};
  const std::streamoff start = size > std::streamoff(max_bytes) ? size - std::streamoff(max_bytes) : 0;
  in.seekg(start, std::ios::beg);
  if (!in) return {};
  std::string text(size_t(size - start), '\0');
  in.read(text.data(), std::streamsize(text.size()));
  text.resize(size_t(in.gcount()));
  return text;
}

bool OneOf(char c, std::string_view set) { return set.find(c) != std::string_view::npos; }

// A path in the player's own folder, whose name Private() has put a word in place of. What follows stays ("OneDrive" in it
// explains a lost save), but not a figure's name.
bool HomeStart(std::string_view text) { return text.starts_with("%USERPROFILE%") || text.starts_with("$HOME/"); }

// The game's own disc in the SDK's lines: its folders are the same for everybody, and they say which file was missing.
bool DiscPath(std::string_view text, size_t pos) {
  for (std::string_view before : {"path='", "VFS: '", "ResolvePath("}) {
    if (text.substr(0, pos).ends_with(before)) return true;
  }
  return false;
}

// Where an absolute path starts at `pos`: "C:\..." or "C:/..." (a drive letter on its own, so neither "game:\" nor
// "https://"), a network folder ("\\NAS\..."), Windows' long form ("\\?\C:\..."), or a Linux drive's folder.
bool PathStart(std::string_view text, size_t pos) {
  if (pos > 0 && (WordByte(text[pos - 1]) || OneOf(text[pos - 1], "/\\:"))) return false;
  const std::string_view rest = text.substr(pos);
  // The others begin with a slash, which also stands in the middle of a path: "C:/Games (2)/data/a.iso" is one, not two.
  const bool at_word = pos == 0 || OneOf(text[pos - 1], " \t\r\n\"'=(,|");
  if (at_word && rest.size() > 3 && OneOf(rest[0], "/\\") && rest[1] == rest[0]) {
    const size_t name = rest.find_first_not_of(rest[0]);
    if (name != std::string_view::npos && !rest.substr(name).starts_with("Device") &&
        (WordByte(rest[name]) || (rest[0] == '\\' && rest.substr(name).starts_with("?\\")))) {
      return true;
    }
  }
  if (rest.size() > 3 && LowerAscii(rest[0]) >= 'a' && LowerAscii(rest[0]) <= 'z' && rest[1] == ':' &&
      OneOf(rest[2], "/\\")) {
    return true;
  }
  for (std::string_view folder : {"/run/media/", "/run/user/", "/media/", "/mnt/", "/home/", "/var/home/", "/root/", "/data/",
                                  "/srv/", "/opt/"}) {
    if (at_word && rest.starts_with(folder)) return true;
  }
  return false;
}

// Folders say who somebody is and how their PC is laid out, and no report needs them: only a path's last part stays, and of
// a figure's file only its type (a creation crystal is named after its player).
std::string WithoutFolders(const std::string& text) {
  std::string out;
  out.reserve(text.size());
  size_t pos = 0;
  while (pos < text.size()) {
    const bool home = HomeStart(std::string_view(text).substr(pos));
    if (!home && (!PathStart(text, pos) || DiscPath(text, pos))) {
      out += text[pos++];
      continue;
    }
    // An apostrophe ends only a path that began behind one, and only where no word goes on: "Spyro's Adventure" and
    // "Somebody's Knight.dump" are names (code review 2026-12-22: the rest of such a path stayed in the report).
    const bool quoted = pos > 0 && text[pos - 1] == '\'';
    const auto ends = [&](size_t at) {
      if (text[at] == '\'') return quoted && (at + 1 >= text.size() || !WordByte(text[at + 1]));
      // Words the SDK's log and the launcher's have put in place of a name don't end the path they stand in.
      const std::string_view here = std::string_view(text).substr(at);
      if (here.starts_with("<user>") || here.starts_with("<computer>")) return false;
      if (text[at] == '>' && (std::string_view(text).substr(0, at + 1).ends_with("<user>") ||
                              std::string_view(text).substr(0, at + 1).ends_with("<computer>"))) {
        return false;
      }
      if (text[at] == '?' && at - pos < 5 && text[at - 1] == '\\') return false;  // "\\?\"
      return OneOf(text[at], "\"<>|*?\r\n\t") || PathStart(text, at) || HomeStart(here);
    };
    size_t end = pos + 1;
    while (end < text.size() && !ends(end)) ++end;
    const std::string_view path = std::string_view(text).substr(pos, end - pos);
    const size_t cut = path.find_last_of("/\\");
    if (cut == std::string_view::npos) {
      out += path;
      pos = end;
      continue;
    }
    size_t from = cut;
    while (from > 0 && OneOf(path[from - 1], "/\\")) --from;  // "\\" in a settings file stays "\\"
    std::string_view last = path.substr(cut + 1);
    if (!home) out += "<path>";
    out += home ? path.substr(0, cut + 1) : path.substr(from, cut + 1 - from);
    for (std::string_view type : {".dump", ".dmp", ".bin", ".sky", ".nfc"}) {
      size_t dot = 0;
      while (dot + type.size() <= last.size() && !SameIgnoringAsciiCase(last.substr(dot, type.size()), type)) ++dot;
      if (dot + type.size() > last.size()) continue;
      out += "<figure>";
      last = last.substr(dot);
      break;
    }
    out += last;
    pos = end;
  }
  return out;
}

// Lines the games write hundreds of times and that say the same each time. Only these are collapsed: a place, a frame rate or a
// wait is worth reading every time.
constexpr std::string_view kRepeats[] = {
    "saved changes back to slot", "Creating graphics pipeline state", "Content: ", "[NtCreateFile] FAILED",
    "XGIUserWriteAchievements",   "the game fades a light",           "Too few processor cores"};

// The first three of such a line stay, and the last one with the number of all.
std::string WithoutRepeats(const std::string& text) {
  const auto key_of = [](std::string_view line) {
    std::string key;
    for (std::string_view repeat : kRepeats) {
      const size_t at = line.find(repeat);
      if (at == std::string_view::npos) continue;
      for (char c : line.substr(at)) {
        if (!(c >= '0' && c <= '9')) key += c;
      }
      break;
    }
    return key;
  };
  std::vector<std::pair<std::string_view, std::string>> lines;
  std::unordered_map<std::string, size_t> all;
  for (size_t pos = 0; pos < text.size();) {
    const size_t end = std::min(text.find('\n', pos), text.size());
    const std::string_view line = std::string_view(text).substr(pos, end - pos);
    lines.emplace_back(line, key_of(line));
    if (!lines.back().second.empty()) ++all[lines.back().second];
    pos = end + 1;
  }
  std::unordered_map<std::string, size_t> seen;
  std::string out;
  out.reserve(text.size());
  for (const auto& [line, key] : lines) {
    const size_t count = key.empty() ? 0 : all[key];
    const size_t n = key.empty() ? 0 : ++seen[key];
    if (count > 4 && n > 3 && n < count) continue;
    out += line;
    if (count > 4 && n == count) {
      if (!out.empty() && out.back() == '\r') out.pop_back();
      out += " (" + std::to_string(count) + " of these in all)";
    }
    out += '\n';
  }
  return out;
}

// A log as it goes into the report: the newest one long, the ones before it with their start and end.
std::string LogText(const fs::path& path, bool newest) {
  std::string text = WithoutRepeats(ReadTail(path, kMaxLogRead));
  if (newest) {
    if (text.size() > kMaxLogBytes) text.erase(0, text.size() - size_t(kMaxLogBytes));
  } else if (text.size() > kOlderLogStart + kOlderLogEnd) {
    text = text.substr(0, kOlderLogStart) + "\n[... left out ...]\n" + text.substr(text.size() - kOlderLogEnd);
  }
  return text;
}

// The launcher asks each game for its list of settings now and then; that start writes a log of three lines, and four of those
// pushed the real sessions out of the report (61 % of the log places in the reports up to 2026-12-22).
bool SettingsProbe(const fs::path& path) {
  std::error_code ec;
  const std::uintmax_t size = fs::file_size(path, ec);
  return !ec && size < 16 * 1024 && ReadFile(path).find("Settings schema written") != std::string::npos;
}

// The logs folder in the working folder and in the game's folder, unless they are the same one.
std::vector<fs::path> LogFolders(const fs::path& work_dir, const fs::path& exe_dir) {
  std::vector<fs::path> folders{work_dir / "logs"};
  const fs::path exe_logs = exe_dir / "logs";
  std::error_code ec;
  const bool same = folders.front().lexically_normal() == exe_logs.lexically_normal() ||
                    (fs::exists(folders.front(), ec) && fs::exists(exe_logs, ec) &&
                     fs::equivalent(folders.front(), exe_logs, ec));
  if (!same) folders.push_back(exe_logs);
  return folders;
}

std::vector<DatedFile> FindFiles(const std::vector<fs::path>& folders, FileKind kind) {
  std::vector<DatedFile> files;
  for (const fs::path& folder : folders) {
    std::error_code ec;
    for (fs::directory_iterator it(folder, ec), end; !ec && it != end; it.increment(ec)) {
      std::error_code file_ec;
      if (!it->is_regular_file(file_ec)) continue;
      const fs::path& path = it->path();
      const std::string name = Utf8(path.filename());
      const bool wanted =
          kind == FileKind::kToml
              ? EndsWithIgnoringAsciiCase(name, ".toml")
              : kind == FileKind::kLog
                    ? EndsWithIgnoringAsciiCase(name, ".log")
                    : StartsWithIgnoringAsciiCase(name, "problem-") &&
                          EndsWithIgnoringAsciiCase(name, ".txt");
      if (!wanted) continue;
      std::error_code time_ec;
      const fs::file_time_type time = fs::last_write_time(path, time_ec);
      files.push_back({path, time_ec ? fs::file_time_type::min() : time});
    }
  }
  return files;
}

void SortByName(std::vector<DatedFile>& files) {
  std::sort(files.begin(), files.end(), [](const DatedFile& a, const DatedFile& b) {
    return Utf8(a.path.filename()) < Utf8(b.path.filename());
  });
}

// Newest first, keeping at most `max` of them.
void KeepNewest(std::vector<DatedFile>& files, size_t max) {
  std::sort(files.begin(), files.end(), [](const DatedFile& a, const DatedFile& b) {
    if (a.time != b.time) return a.time > b.time;
    return Utf8(a.path.filename()) < Utf8(b.path.filename());
  });
  if (files.size() > max) files.resize(max);
}

// The start of a file (the PC and the settings) and its end, for the summary.
std::string ReadEnds(const fs::path& path) {
  constexpr std::uintmax_t kStart = 64 * 1024;
  std::error_code ec;
  if (const std::uintmax_t size = fs::file_size(path, ec); ec || size <= kStart + kMaxLogRead) return ReadFile(path);
  std::string start(size_t(kStart), '\0');
  std::ifstream in(path, std::ios::binary);
  in.read(start.data(), std::streamsize(start.size()));
  start.resize(size_t(in.gcount()));
  return start + "\n" + ReadTail(path, kMaxLogRead);
}

// A log line's text without "[time] [level] [part] [thread] ".
std::string_view LineText(std::string_view line) {
  for (int i = 0; i < 4 && !line.empty() && line.front() == '['; ++i) {
    const size_t end = line.find("] ");
    if (end == std::string_view::npos) break;
    line.remove_prefix(end + 2);
  }
  while (!line.empty() && (line.back() == '\r' || line.back() == ' ')) line.remove_suffix(1);
  return line;
}

std::string_view LineAt(std::string_view text, size_t pos) {
  const size_t before = text.rfind('\n', pos);
  const size_t begin = before == std::string_view::npos ? 0 : before + 1;
  return text.substr(begin, std::min(text.find('\n', pos), text.size()) - begin);
}

// The text of the first or the last line holding `what`; empty without one.
std::string FirstWith(std::string_view text, std::string_view what) {
  const size_t pos = text.find(what);
  return pos == std::string_view::npos ? std::string() : std::string(LineText(LineAt(text, pos)));
}
std::string LastWith(std::string_view text, std::string_view what) {
  const size_t pos = text.rfind(what);
  return pos == std::string_view::npos ? std::string() : std::string(LineText(LineAt(text, pos)));
}
std::string After(const std::string& line, std::string_view what) {
  const size_t pos = line.find(what);
  return pos == std::string::npos ? std::string() : line.substr(pos + what.size());
}

// "0.11.0-beta.9" from "Skylanders: Giants 0.11.0-beta.9 (build ...)".
std::string VersionOf(std::string_view log) {
  std::string line = FirstWith(log, "Skylanders: ");
  const size_t end = line.find(" (build ");
  if (end == std::string::npos) return {};
  line.resize(end);
  const size_t space = line.rfind(' ');
  return space == std::string::npos ? std::string() : line.substr(space + 1);
}

// A crash as its exception and the two game functions it happened in, without their offsets: the same in every report of
// the same crash and the same build. Empty without a crash.
std::string CrashSignature(std::string_view log) {
  const std::string line = LastWith(log, "Crash: ");
  std::string crash = LastWith(log, "Crash: exception ");
  std::string code;
  if (!crash.empty()) {
    code = After(crash, "Crash: exception ").substr(0, 8);
  } else if (crash = LastWith(log, "Crash: abort "); !crash.empty()) {
    code = "abort";
  } else {
    return line.empty() ? std::string() : "crash";
  }
  std::string signature = "crash|" + code;
  size_t pos = 0;
  for (int i = 0; i < 2 && (pos = crash.find("sub_", pos)) != std::string::npos; ++i, pos += 12) {
    signature += "|" + crash.substr(pos, 12);
  }
  return signature;
}

std::string HowItEnded(std::string_view log) {
  if (const std::string crash = CrashSignature(log); !crash.empty()) return crash;
  // Closing the window ends the process in the SDK (ReXApp::OnClosing), before "Session: closed" is written: its last line
  // counts too. Until 2026-12-26 every report said "stopped without closing".
  for (const std::string_view closed : {"Session: closed", "Title terminated; hard-exiting process"}) {
    if (log.find(closed) != std::string_view::npos) return "closed normally";
  }
  return "stopped without closing (a hang, a crash without a trace, or ended from outside)";
}

// "a=1 (0), b=2 (1)" as its parts, for what changed between two sessions.
std::vector<std::string> Parts(const std::string& list) {
  std::vector<std::string> parts;
  for (size_t pos = 0; pos < list.size();) {
    const size_t end = std::min(list.find(", ", pos), list.size());
    parts.push_back(list.substr(pos, end - pos));
    pos = end + 2;
  }
  return parts;
}

// The sound device's name can hold its owner's ("Tim's AirPods"): only that there is one matters.
std::string WithoutDeviceNames(std::string text) {
  constexpr std::string_view kEndpoint = "audio endpoint '";
  for (size_t pos = 0; (pos = text.find(kEndpoint, pos)) != std::string::npos;) {
    pos += kEndpoint.size();
    const size_t line = std::min(text.find('\n', pos), text.size());
    const size_t end = text.find("': ", pos);
    if (end == std::string::npos || end > line) continue;
    text.replace(pos, end - pos, "<name>");
  }
  return text;
}

// The folder of any user: a name behind "\Users\" or "/home/" is somebody's, also the short form Windows makes of a long one
// ("C:\Users\TIMBEI~1\AppData", in every setup's log), which no private word matches.
std::string WithoutUserFolders(std::string text) {
  constexpr std::string_view kFolders[] = {"users", "home"};
  for (size_t pos = 1; pos < text.size(); ++pos) {
    if (!OneOf(text[pos - 1], "/\\")) continue;
    size_t name = 0;
    for (std::string_view folder : kFolders) {
      const std::string_view rest = std::string_view(text).substr(pos);
      if (StartsWithIgnoringAsciiCase(rest, folder) && rest.size() > folder.size() && OneOf(rest[folder.size()], "/\\")) {
        name = pos + folder.size();
      }
    }
    if (!name) continue;
    while (name < text.size() && OneOf(text[name], "/\\")) ++name;  // doubled in a settings file
    size_t end = name;
    while (end < text.size() && !OneOf(text[end], "/\\\"'<>|*?:;,\r\n\t")) ++end;
    if (end == name) continue;  // "<user>" already
    const std::string_view who = std::string_view(text).substr(name, end - name);
    if (who.starts_with("%") || who == "Public" || who == "Default" || who == "All Users") continue;
    text.replace(name, end - name, "<user>");
  }
  return text;
}

// "OneDrive - Somewhere Ltd": where somebody works or learns.
std::string WithoutCompany(std::string text) {
  constexpr std::string_view kDrive = "OneDrive - ";
  for (size_t pos = 0; (pos = text.find(kDrive, pos)) != std::string::npos;) {
    pos += kDrive.size();
    size_t end = pos;
    while (end < text.size() && !OneOf(text[end], "/\\\"'<>|*?\r\n\t")) ++end;
    if (end > pos) text.replace(pos, end - pos, "<name>");
  }
  return text;
}

// The profile's name the launcher starts a game with, which older versions also kept in the settings file.
std::string WithoutOwnName(std::string text) {
  constexpr std::string_view kSetting = "user_name";
  for (size_t pos = 0; (pos = text.find(kSetting, pos)) != std::string::npos;) {
    pos += kSetting.size();
    size_t value = pos;
    while (value < text.size() && text[value] == ' ') ++value;
    if (value >= text.size() || text[value] != '=') continue;
    ++value;
    while (value < text.size() && text[value] == ' ') ++value;
    const size_t line = std::min(text.find_first_of("\r\n", value), text.size());
    size_t end = line;
    if (value < line && text[value] == '"') {
      end = std::min(text.find('"', ++value), line);
    } else {
      for (std::string_view next : {" --", "\"", ", ", " ("}) end = std::min(end, text.find(next, value));
    }
    if (end > value) text.replace(value, end - value, "<own>");
    pos = value;
  }
  return text;
}

// What the player did last, a line each with its time ("  12:37:40 Movie: skipped at frame 46 of 1032"): levels, skipped
// movies, figures, controllers, changed settings. All of it is in the log, spread over thousands of lines. The level only
// when it is another one than before.
std::string LastEvents(std::string_view log) {
  constexpr size_t kMaxEvents = 20;
  constexpr std::string_view kStarts[] = {"Movie: skipped",      "Skipping movie ", "Skip talks: ",    "Portal menu: opened",
                                          "Portal menu: player", "Input: ",         "Settings menu: ", "Portal: usb",
                                          "Portal: Xbox 360"};
  std::deque<std::string> events;
  std::string level;
  for (size_t pos = 0; pos < log.size();) {
    const size_t end = std::min(log.find('\n', pos), log.size());
    const std::string_view line = log.substr(pos, end - pos);
    pos = end + 1;
    std::string text(LineText(line));
    if (text.starts_with("Where: ") || text.starts_with("Where (")) {
      const size_t colon = text.find(": ");
      if (colon == std::string::npos) continue;
      std::string now = text.substr(colon + 2);
      now.resize(std::min(now.find(" at "), now.size()));
      if (now == level) continue;
      level = now;
      text = "Level: " + now;
    } else if (std::none_of(std::begin(kStarts), std::end(kStarts),
                            [&](std::string_view start) { return text.starts_with(start); })) {
      continue;
    }
    // "[2026-12-22 23:12:57.109] ...": the time of day alone.
    const bool timed = line.size() > 20 && line.front() == '[' && line[11] == ' ' && line[14] == ':';
    events.push_back("  " + (timed ? std::string(line.substr(12, 8)) + " " : std::string()) + text);
    if (events.size() > kMaxEvents) events.pop_front();
  }
  std::string out;
  for (const std::string& event : events) out += event + "\n";
  return out;
}

void AddPart(std::string& report, const std::string& name, const std::string& text,
             const std::vector<std::pair<std::string, std::string>>& private_words) {
  report += "===== " + name + " =====\n";
  const std::string private_text = CleanReportText(Private(text, private_words));
  report += private_text;
  if (!private_text.empty() && private_text.back() != '\n') report += '\n';
}

}  // namespace

std::string CleanReportText(const std::string& text) {
  return WithoutDeviceNames(WithoutFolders(WithoutCompany(WithoutUserFolders(WithoutOwnName(text)))));
}

std::string SessionSummary(const std::string& program, const std::vector<std::string>& logs, const std::string& note) {
  if (logs.empty()) return {};
  const std::string& log = logs.front();
  std::string out;
  const auto add = [&out](const char* name, const std::string& value) {
    if (!value.empty()) out += std::string(name) + ": " + value + "\n";
  };
  add("Version", After(FirstWith(log, "Skylanders: "), "Skylanders: "));
  const std::string version = VersionOf(log);
  for (size_t i = 1; i < logs.size(); ++i) {
    if (const std::string before = VersionOf(logs[i]); !before.empty() && before != version) {
      add("Version before", before);
      break;
    }
  }
  std::string card = After(FirstWith(log, "DXGI adapter: "), "DXGI adapter: ");
  if (card.empty()) card = FirstWith(log, "Vulkan device '");
  add("Graphics card", card);
  add("Render path", After(LastWith(log, " render target cache: "), " render target cache: "));
  add("Vulkan features missing", After(FirstWith(log, "Vulkan features missing: "), "Vulkan features missing: "));
  add("Screens", After(LastWith(log, "Screens: "), "Screens: "));
  // Every controller with its USB id, how it is connected and whether it was left out (portal_menu_input.cpp).
  add("Controllers", After(LastWith(log, "Input: controllers: "), "Input: controllers: "));
  // "Where: <level> at x y z", or "Where (problem note): ..." when a note or a crash asked for it.
  const size_t place = log.rfind("] Where (") + 1 > log.rfind("] Where: ") + 1 ? log.rfind("] Where (") : log.rfind("] Where: ");
  const std::string where = place == std::string::npos ? std::string() : std::string(LineText(LineAt(log, place)));
  add("Where", After(where, ": "));
  add("Speed", LastWith(log, " FPS over "));
  add("Slow frames", LastWith(log, ": 1 % low "));
  // A drop of a few seconds (the SDK, frame_pacing.h SlowDips) hides in both averages above.
  add("Last drop", LastWith(log, ": a drop of "));
  const std::string kChanged = "Settings that differ from the defaults: ";
  const std::string changed = After(FirstWith(log, kChanged), kChanged);
  add("Settings that differ (default)", changed);
  if (logs.size() > 1 && logs[1].find(kChanged) != std::string::npos && !changed.empty()) {
    const std::vector<std::string> now = Parts(changed);
    const std::vector<std::string> then = Parts(After(FirstWith(logs[1], kChanged), kChanged));
    std::string text;
    for (const std::string& part : now) {
      if (std::find(then.begin(), then.end(), part) == then.end()) text += (text.empty() ? "now " : ", now ") + part;
    }
    for (const std::string& part : then) {
      if (std::find(now.begin(), now.end(), part) == now.end()) text += (text.empty() ? "was " : ", was ") + part;
    }
    add("Changed since the session before", text.empty() ? "nothing" : text);
  }
  add("Crash in this session", CrashSignature(log));
  if (logs.size() > 1) add("The session before", HowItEnded(logs[1]));

  // The signature: a crash by where it was, anything else by what the player chose and the level.
  std::string signature = CrashSignature(log);
  if (signature.empty()) {
    const std::string kind = After(FirstWith(note, "Kind: "), "Kind: ");
    std::string level = After(where, ": ");
    level = level.substr(0, std::min(level.find(' '), level.size()));
    signature = (kind.empty() ? "no note" : kind.substr(0, std::min(kind.find(" ("), kind.size()))) + "|" + level;
  }
  add("Signature", program + "|" + signature);
  if (const std::string events = LastEvents(log); !events.empty()) out += "Last events:\n" + events;
  return out;
}

std::string ReadSessionLog(const fs::path& log) { return ReadEnds(log); }

std::string BuildGameReport(const fs::path& work_dir, const fs::path& exe_dir,
                            const std::string& program,
                            const std::vector<std::pair<std::string, std::string>>& private_words) {
  std::string report;
  AddPart(report, "info",
          "Game: " + program + "\nMade by the game's Report a problem (without Core of Light)",
          private_words);

  // The summary, what the player noted, then the session it is about, then the rest.
  const std::vector<fs::path> log_folders = LogFolders(work_dir, exe_dir);
  std::vector<DatedFile> notes = FindFiles(log_folders, FileKind::kNote);
  KeepNewest(notes, kMaxNotes);
  std::vector<DatedFile> logs = FindFiles(log_folders, FileKind::kLog);
  std::erase_if(logs, [](const DatedFile& file) { return SettingsProbe(file.path); });
  KeepNewest(logs, kMaxLogs);
  std::vector<std::string> sessions;
  for (const DatedFile& file : logs) sessions.push_back(ReadEnds(file.path));
  if (const std::string summary =
          SessionSummary(program, sessions, notes.empty() ? std::string() : ReadFile(notes.front().path));
      !summary.empty()) {
    AddPart(report, "summary", summary, private_words);
  }
  sessions.clear();
  for (const DatedFile& file : notes) {
    AddPart(report, program + "/notes/" + Utf8(file.path.filename()), ReadFile(file.path),
            private_words);
  }

  for (size_t i = 0; i < logs.size(); ++i) {
    AddPart(report, program + "/logs/" + Utf8(logs[i].path.filename()), LogText(logs[i].path, i == 0), private_words);
  }

  // The game's settings file sits next to the executable.
  std::vector<DatedFile> settings = FindFiles({exe_dir}, FileKind::kToml);
  SortByName(settings);
  for (const DatedFile& file : settings) {
    AddPart(report, program + "/" + Utf8(file.path.filename()), ReadFile(file.path), private_words);
  }
  return report;
}

std::vector<std::pair<std::string, std::string>> PosixPrivateWords(std::string home,
                                                                   const std::string& user,
                                                                   const std::string& host) {
  std::vector<std::pair<std::string, std::string>> words;
  while (home.size() > 1 && home.back() == '/') home.pop_back();
  if (home.size() >= 3) words.emplace_back(home, "$HOME");
  if (user.size() >= 3) words.emplace_back(user, "$USER");
  if (host.size() >= 3) {
    words.emplace_back(host, "$HOSTNAME");
    const std::string label = host.substr(0, host.find('.'));
    if (label != host && label.size() >= 3) words.emplace_back(label, "$HOSTNAME");
  }
  return words;
}

}  // namespace skylanders
