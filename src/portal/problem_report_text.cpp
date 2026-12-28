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
constexpr size_t kMaxNotes = 4;  // the report's own and the three pictures kept with F12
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

// A letter without its case, and how many bytes it takes: UTF-8, also a letter and its dots as two characters (a Mac writes an
// umlaut so), else a byte of Windows' own code page, in which some lines hold a path.
struct Letter {
  char32_t code = 0;
  size_t size = 0;
};
Letter LetterAt(std::string_view text, size_t pos) {
  const auto byte = [&](size_t at) { return at < text.size() ? static_cast<unsigned char>(text[at]) : 0u; };
  const auto more = [&](size_t at) { return (byte(at) & 0xC0) == 0x80; };
  Letter letter{byte(pos), 1};
  if (letter.code >= 0xC2 && letter.code < 0xE0 && more(pos + 1)) {
    letter = {(letter.code & 0x1F) << 6 | (byte(pos + 1) & 0x3F), 2};
  } else if (letter.code >= 0xE0 && letter.code < 0xF0 && more(pos + 1) && more(pos + 2)) {
    letter = {(letter.code & 0x0F) << 12 | (byte(pos + 1) & 0x3F) << 6 | (byte(pos + 2) & 0x3F), 3};
  } else if (letter.code >= 0xF0 && letter.code < 0xF5 && more(pos + 1) && more(pos + 2) && more(pos + 3)) {
    letter = {(letter.code & 0x07) << 18 | (byte(pos + 1) & 0x3F) << 12 | (byte(pos + 2) & 0x3F) << 6 | (byte(pos + 3) & 0x3F), 4};
  }
  char32_t& c = letter.code;
  if (c < 0x80) {
    c = static_cast<unsigned char>(LowerAscii(char(c)));
    // The marks behind it: grave, acute, circumflex, tilde, dots, ring, cedilla (U+0300 to U+0327, "CC xx").
    struct Joined {
      char base;
      unsigned char mark;
      char32_t code;
    };
    static constexpr Joined kJoined[] = {
        {'a', 0x80, 0xE0}, {'a', 0x81, 0xE1}, {'a', 0x82, 0xE2}, {'a', 0x83, 0xE3}, {'a', 0x88, 0xE4}, {'a', 0x8A, 0xE5}, {'c', 0xA7, 0xE7},
        {'e', 0x80, 0xE8}, {'e', 0x81, 0xE9}, {'e', 0x82, 0xEA}, {'e', 0x88, 0xEB}, {'i', 0x80, 0xEC}, {'i', 0x81, 0xED}, {'i', 0x82, 0xEE},
        {'i', 0x88, 0xEF}, {'n', 0x83, 0xF1}, {'o', 0x80, 0xF2}, {'o', 0x81, 0xF3}, {'o', 0x82, 0xF4}, {'o', 0x83, 0xF5}, {'o', 0x88, 0xF6},
        {'u', 0x80, 0xF9}, {'u', 0x81, 0xFA}, {'u', 0x82, 0xFB}, {'u', 0x88, 0xFC}, {'y', 0x81, 0xFD}, {'y', 0x88, 0xFF}};
    if (byte(pos + 1) == 0xCC) {
      for (const Joined& joined : kJoined) {
        if (char32_t(joined.base) == c && joined.mark == byte(pos + 2)) return {joined.code, 3};
      }
    }
  } else if ((c >= 0xC0 && c <= 0xDE && c != 0xD7) || (c >= 0x391 && c <= 0x3A9) || (c >= 0x410 && c <= 0x42F)) {
    c += 0x20;  // Western Europe, Greek, Cyrillic
  } else if (c >= 0x400 && c <= 0x40F) {
    c += 0x50;
  } else if ((c >= 0x100 && c <= 0x137) || (c >= 0x14A && c <= 0x177)) {
    c |= 1;  // the rest of Europe: the capital, then the small one
  } else if ((c >= 0x139 && c <= 0x148) || (c >= 0x179 && c <= 0x17E)) {
    c += c & 1;
  } else if (c == 0x178) {
    c = 0xFF;
  } else if (c == 0x1E9E) {
    c = 0xDF;
  }
  return letter;
}

// How many bytes of `text` at `pos` are `word`, whatever the case; 0 when it isn't there.
size_t MatchLength(std::string_view text, size_t pos, std::string_view word) {
  size_t at = pos;
  for (size_t i = 0; i < word.size();) {
    if (at >= text.size()) return 0;
    const Letter wanted = LetterAt(word, i), there = LetterAt(text, at);
    if (wanted.code != there.code) return 0;
    i += wanted.size;
    at += there.size;
  }
  return at - pos;
}

// Whether what is at `pos` to `end` stands on its own there: no letter or digit right before or after it, at the ends where it
// starts or ends with one itself. Without this a short name went out inside ordinary words, and the words gave it away: a
// computer named "tim" turned the log's "frame time" into "frame %COMPUTERNAME%e".
bool StandsAlone(std::string_view text, size_t pos, size_t end) {
  if (WordByte(text[pos]) && pos > 0 && WordByte(text[pos - 1])) return false;
  return !WordByte(text[end - 1]) || end >= text.size() || !WordByte(text[end]);
}

// A user or a computer called like one of these isn't told by the word, but by a gap where everybody knows it: "%USERNAME%'s
// Adventure", "--%USERNAME%_data_root". No first names, also not the games' own (Hugo, Flynn, Tessa): those go out.
bool OurWord(std::string_view word) {
  constexpr std::string_view kWords[] = {
      "admin",  "administrator", "computer", "deck",     "default",    "desktop",    "game",    "gamer",   "games", "gaming",
      "giants", "guest",         "home",     "imaginators", "kaos",    "laptop",     "linux",   "owner",   "player", "portal",
      "root",   "skylander",     "skylanders", "spyro",  "steam",      "steamdeck",  "superchargers", "test", "user", "users",
      "windows", "xbox"};
  return std::any_of(std::begin(kWords), std::end(kWords), [&](std::string_view ours) { return SameIgnoringAsciiCase(word, ours); });
}

std::string ReadFile(const fs::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  return std::string(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// A text cut out of a longer one doesn't begin in the middle of a line: half a name there is none the report knows. A line of
// more than 4 KB is no line of ours and stays.
void DropPartialLine(std::string& text) {
  if (const size_t line = text.find('\n'); line < 4096 && line + 1 < text.size()) text.erase(0, line + 1);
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
  if (start > 0) DropPartialLine(text);
  return text;
}

bool OneOf(char c, std::string_view set) { return set.find(c) != std::string_view::npos; }
bool Digit(char c) { return c >= '0' && c <= '9'; }

// A path in the player's own folder, whose name Private() has put a word in place of. What follows stays where it is a folder
// every PC has ("OneDrive" in it explains a lost save), but not a folder of the player's own or a figure's name.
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
  const std::string_view rest = text.substr(pos);
  const bool drive = rest.size() > 2 && LowerAscii(rest[0]) >= 'a' && LowerAscii(rest[0]) <= 'z' && rest[1] == ':' &&
                     OneOf(rest[2], "/\\");
  // "file:D:\..." and "file:///D:/...": what is before the letter belongs to no path.
  if (drive && pos > 0 && (text[pos - 1] == ':' || text.substr(0, pos).ends_with("file:///"))) return true;
  const bool file_url = text.substr(0, pos).ends_with("file://");  // "file:///media/..."
  if (pos > 0 && !file_url && (WordByte(text[pos - 1]) || OneOf(text[pos - 1], "/\\:"))) return false;
  // The others begin with a slash, which also stands in the middle of a path: "C:/Games (2)/data/a.iso" is one, not two.
  const bool at_word = pos == 0 || file_url || OneOf(text[pos - 1], " \t\r\n\"'=(,|[;");
  if (at_word && rest.size() > 3 && OneOf(rest[0], "/\\") && rest[1] == rest[0]) {
    const size_t name = rest.find_first_not_of(rest[0]);
    if (name != std::string_view::npos && !rest.substr(name).starts_with("Device") &&
        (WordByte(rest[name]) || (rest[0] == '\\' && rest.substr(name).starts_with("?\\")))) {
      return true;
    }
  }
  if (drive) return true;
  for (std::string_view folder : {"/run/media/", "/run/user/", "/media/", "/mnt/", "/home/", "/var/home/", "/root/", "/data/",
                                  "/srv/", "/opt/"}) {
    if (at_word && rest.starts_with(folder)) return true;
  }
  return false;
}

// --- What of a path stays, and where the text behind it goes on. A path without quotes doesn't say where it ends, and a folder's
// name can have spaces, commas and brackets. So when it isn't sure, too much goes out rather than too little.

// The words this file or the SDK's log put in place of a name. They stand in a path and don't end it.
constexpr std::string_view kPlaceholders[] = {"<user>", "<computer>", "<name>", "<figure>", "<own>"};
size_t PlaceholderAt(std::string_view text, size_t pos) {
  for (std::string_view word : kPlaceholders) {
    if (text.substr(pos).starts_with(word)) return word.size();
  }
  return 0;
}

// Whether `list`, words with a space on either side, has this one (ASCII, any case).
bool Lists(std::string_view list, std::string_view word) {
  std::string wanted = " ";
  for (char c : word) wanted += LowerAscii(c);
  wanted += ' ';
  return list.find(wanted) != std::string_view::npos;
}

// The file types in the games', the launcher's and the setups' lines. Another one goes out like a folder's name: "Lena.Beispiel"
// is no file.
constexpr std::string_view kFileTypes =
    " arc bak bat bik bin bk2 bld bmp bnk bundle c cci cfg chd cmd cpp cso csv cur dat db dds dll dmp dump exe flac gz h hkx html "
    "igz ini iso jpeg jpg json lnk log lxb md mov mp3 new nfc ogg old otf pak pcache pdb pkg pkgb png py rar sav save sh sky so spv "
    "sys tar tga tmp toml ttf txt unsaved wav wua wud xex xma xml xpso xsh xzp zip ";
constexpr std::string_view kFigureTypes = " dump dmp bin sky nfc ";

// Behind the file type at `dot` (".iso") when a name can end there; 0 else. "a.iso.part" and "a.iso-2" go on.
size_t TypeEnd(std::string_view text, size_t dot, std::string_view types) {
  if (text[dot] != '.') return 0;
  size_t end = dot + 1;
  while (end < text.size() && WordByte(text[end])) ++end;
  if (end == dot + 1 || !Lists(types, text.substr(dot + 1, end - dot - 1))) return 0;
  if (end < text.size() && OneOf(text[end], "/\\")) return 0;
  if (end + 1 < text.size() && OneOf(text[end], ".-_") && WordByte(text[end + 1])) return 0;
  return end;
}
size_t FirstFileEnd(std::string_view text) {
  for (size_t dot = 0; dot < text.size(); ++dot) {
    if (const size_t end = TypeEnd(text, dot, kFileTypes)) return end;
  }
  return 0;
}

bool EndsAsFile(std::string_view text) {
  const size_t dot = text.rfind('.');
  return dot != std::string_view::npos && TypeEnd(text, dot, kFileTypes) == text.size();
}

// Whether the slash at `i` can divide folders, and not "3/5 frames", "30 MB/s" or "this / that".
bool DividesFolders(std::string_view text, size_t i) {
  if (text[i] != '/') return true;
  const auto at = [&](size_t pos) { return pos < text.size() ? text[pos] : ' '; };
  const char before = i > 0 ? text[i - 1] : ' ';
  if (before == ' ' && at(i + 1) == ' ') return false;
  const bool ends = !WordByte(at(i + 2)) && !OneOf(at(i + 2), "/\\") && !(at(i + 2) == '.' && WordByte(at(i + 3)));
  if (i > 2 && OneOf(before, "Bb") && OneOf(text[i - 2], "KMGk") && OneOf(text[i - 3], " 0123456789") && at(i + 1) == 's' && ends) {
    return false;
  }
  size_t from = i, to = i + 1;
  while (from > 0 && Digit(text[from - 1])) --from;
  while (Digit(at(to))) ++to;
  if (from == i || to == i + 1 || (from > 0 && !OneOf(text[from - 1], " ("))) return true;
  return WordByte(at(to)) || OneOf(at(to), "/\\") || (at(to) == '.' && WordByte(at(to + 1)));
}
// The last slash that divides folders; npos without one. A web address has none.
size_t LastDivider(std::string_view text) {
  size_t last = std::string_view::npos;
  for (size_t i = 0; i < text.size(); ++i) {
    if (text.substr(i).starts_with("://")) {
      while (i < text.size() && text[i] != ' ') ++i;
    } else if (OneOf(text[i], "/\\") && DividesFolders(text, i)) {
      last = i;
    }
  }
  return last;
}

// Whether the text a line has behind a folder begins at `pos`: only what our lines say there, as "D:/Lena and Tim" and
// "D:/Beispiel, Lena" are folders too.
bool TextStart(std::string_view text, size_t pos) {
  const std::string_view rest = text.substr(pos);
  for (std::string_view says :
       {": ", "; ", " -> ", " => ", " (version ", " (own build", " (refused", " (from ", " (--", " (error", ", disc ", ", error",
        ", not ", ", version ", " could not ", " couldn't ", " cannot ", " can't ", " is ", " isn't ", " was ", " wasn't ", " has ",
        " doesn't ", " does not ", " did not ", " didn't ", " not found", " not there", " failed", " error"}) {
    if (rest.starts_with(says)) return true;
  }
  if (rest == ":" || rest == ";") return true;
  // " (4 GB free)", but not the "(2)" of "Lena (2) more".
  if (rest.size() < 3 || !rest.starts_with(" (") || !Digit(rest[2])) return false;
  const size_t close = rest.find(')');
  return close == std::string_view::npos || close + 1 == rest.size() || OneOf(rest[close + 1], ",.;:");
}
size_t FindTextStart(std::string_view text) {
  size_t pos = 0;
  while (pos < text.size() && !TextStart(text, pos)) ++pos;
  return pos;
}
// A name's length without the word that joins the next path to it ("D:/one to E:/two").
size_t WithoutJoin(std::string_view name) {
  for (std::string_view join : {" -> ", " => ", " to ", " and ", " or ", " -", " =", ", ", "; ", " (", ",", ";", " "}) {
    if (name.ends_with(join)) return name.size() - join.size();
  }
  return name.size();
}

// A folder's name that says nothing about anybody: of our folders' and Windows' own words alone, with any numbers.
bool NobodysFolder(std::string_view name) {
  constexpr std::string_view kWords =
      " adventure and appdata app apps backup backups beta bilder bin bureau c cache captures common compatdata config copy core "
      "coreoflight crash d data dateien default desktop disc discs documentos documents documenti dokumente downloads dumps "
      "eigene escritorio figures files flatpak game games giants giantsrecomp home imaginators imaginatorsrecomp installed "
      "isos iso libraries light local locallow logs mods movies music my new of old onedrive p pfx pictures portable problem profiles "
      "program programme programs public real recomp release reports roaming rom roms s saved saves screenshots setup share "
      "skylander skylanders spiele spyro spyros ssarecomp steam steamapps superchargers superchargersrecomp swap swapforce "
      "swapforcerecomp swapper team temp textures the tools trap trapteam trapteamrecomp update updates user users v videos wiiu "
      "win windows x xbox ";
  for (size_t pos = 0; pos < name.size();) {
    if (const size_t placeholder = PlaceholderAt(name, pos)) {
      pos += placeholder;
      continue;
    }
    size_t end = pos;
    while (end < name.size() && WordByte(name[end]) && !Digit(name[end])) ++end;
    if (end > pos && !Lists(kWords, name.substr(pos, end - pos))) return false;
    pos = std::max(end, pos + 1);
  }
  return true;
}

// The path's last part into `out`: a file with its name, of a figure's file only the type (a creation crystal is named after its
// player), of a folder the name only when it is nobody's. `whole`: quotes said where the path ends, else text may follow.
void AddLastPart(std::string& out, std::string_view last, bool whole) {
  size_t figure = std::string_view::npos;
  for (size_t dot = 0; dot < last.size(); ++dot) {
    if (TypeEnd(last, dot, kFigureTypes)) figure = dot;  // the last one: "Lena.bin Tim.dump" is one name
  }
  if (figure != std::string_view::npos) {
    out += "<figure>";
    out += last.substr(figure);
    return;
  }
  // A file, perhaps with text behind it.
  if (const size_t file = FirstFileEnd(last); file && (!whole || file == last.size())) {
    out += last;
    return;
  }
  const size_t text = whole ? last.size() : FindTextStart(last);
  const size_t name = whole || text < last.size() ? text : WithoutJoin(last);
  if (last.substr(0, name).find_first_not_of(' ') == std::string_view::npos || NobodysFolder(last.substr(0, name))) {
    out += last.substr(0, name);
  } else {
    out += "<name>";
  }
  out += last.substr(name);
}

// Folders say who somebody is and how their PC is laid out, and no report needs them: only a path's last part stays.
std::string WithoutFolders(const std::string& text) {
  const std::string_view all = text;
  std::string out;
  out.reserve(text.size());
  size_t pos = 0;
  while (pos < text.size()) {
    const bool home = HomeStart(all.substr(pos));
    if (!home && (!PathStart(all, pos) || DiscPath(all, pos))) {
      out += text[pos++];
      continue;
    }
    const char opened = pos > 0 ? text[pos - 1] : ' ';
    const bool quoted = opened == '\'' || opened == '"';
    // A colon can't be in a name on Windows; on Linux it can.
    const bool windows = home ? text[pos] == '%' : text[pos] == '\\' || text[pos + 1] == ':' || text[pos + 1] == text[pos];
    // An apostrophe ends only a path that began behind one, and only where no word goes on: "Spyro's Adventure" and
    // "Somebody's Knight.dump" are names (code review 2026-12-22: the rest of such a path stayed in the report). "Hans' Toys/a.iso'"
    // goes on too: a folder divides before the next closing one.
    const auto closes = [&](size_t at) {
      const auto closing = [&](size_t i) { return text[i] == '\'' && (i + 1 >= text.size() || !WordByte(text[i + 1])); };
      if (!closing(at)) return false;
      if (EndsAsFile(all.substr(pos, at - pos))) return true;
      size_t next = at + 1;
      while (next < text.size() && !closing(next)) {
        if (OneOf(text[next], "\"<>|*?\r\n\t:") || PathStart(all, next)) return true;
        ++next;
      }
      return next >= text.size() || LastDivider(all.substr(at + 1, next - at - 1)) == std::string_view::npos;
    };
    const auto ends = [&](size_t at) {
      if (text[at] == '\'') return opened == '\'' && closes(at);
      if (text[at] == '?' && at - pos < 5 && text[at - 1] == '\\') return false;  // "\\?\"
      if (text[at] == ':' && windows) {
        const bool drive = at + 1 < text.size() && OneOf(text[at + 1], "/\\") && (at == pos + 1 || OneOf(text[at - 2], "/\\"));
        // The port in "\\NAS:8080\..." isn't an end either.
        return !drive && (at + 1 >= text.size() || !Digit(text[at + 1]) || text[pos + 1] == ':');
      }
      return OneOf(text[at], "\"<>|*?\r\n\t") || PathStart(all, at) || HomeStart(all.substr(at));
    };
    size_t end = pos + 1;
    while (end < text.size()) {
      if (const size_t placeholder = PlaceholderAt(all, end)) {
        end += placeholder;
      } else if (ends(end)) {
        break;
      } else {
        ++end;
      }
    }
    std::string_view path = all.substr(pos, end - pos), after;
    // "(D:/one) and more": the bracket the path stands in closes.
    if (opened == '(') {
      int open = 0;
      for (size_t i = 0; i < path.size(); ++i) {
        open += path[i] == '(' ? 1 : path[i] == ')' ? -1 : 0;
        if (open < 0) {
          if (LastDivider(path.substr(i)) == std::string_view::npos) {
            after = path.substr(i);
            path = path.substr(0, i);
          }
          break;
        }
      }
    }
    // Without quotes: behind the first file is text. Only when a folder divides in it, it may have been the path that went on.
    std::string_view more;
    if (!quoted) {
      const size_t file = FirstFileEnd(path);
      if (file && LastDivider(path.substr(file)) != std::string_view::npos) {
        more = path.substr(file);
        path = path.substr(0, file);
      }
    }
    // Where the last part begins: not behind the slash of "3/5" in the text, unless that is a file's name.
    const size_t file = quoted ? 0 : FirstFileEnd(path);
    const size_t cut = file ? path.substr(0, file).find_last_of("/\\") : LastDivider(path);
    if (cut == std::string_view::npos) {
      out += path;
      out += more;
      out += after;
      pos = end;
      continue;
    }
    const auto run = [](std::string_view of, size_t slash) {  // "\\" in a settings file stays "\\"
      while (slash > 0 && OneOf(of[slash - 1], "/\\")) --slash;
      return slash;
    };
    if (!home) {
      out += "<path>";
      out += path.substr(run(path, cut), cut + 1 - run(path, cut));
    } else {
      for (size_t part = 0; part <= cut;) {
        const size_t slash = path.find_first_of("/\\", part);
        const std::string_view name = path.substr(part, slash - part);
        const size_t word = part ? 0 : std::min(name.size(), text[pos] == '%' ? size_t(13) : size_t(5));  // "%USERPROFILE%", "$HOME"
        out += name.substr(0, word);
        out += NobodysFolder(name.substr(word)) ? name.substr(word) : std::string_view(word ? " <name>" : "<name>");
        part = path.find_first_not_of("/\\", slash);
        if (part == std::string_view::npos) part = path.size();
        part = std::min(part, cut + 1);
        out += path.substr(slash, part - slash);
      }
    }
    AddLastPart(out, path.substr(cut + 1), quoted);
    if (!more.empty()) {
      const size_t slash = LastDivider(more);
      out += " <path>";
      out += more.substr(run(more, slash), slash + 1 - run(more, slash));
      AddLastPart(out, more.substr(slash + 1), false);
    }
    out += after;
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
    if (text.size() > kMaxLogBytes) {
      text.erase(0, text.size() - size_t(kMaxLogBytes));
      DropPartialLine(text);
    }
  } else if (text.size() > kOlderLogStart + kOlderLogEnd) {
    std::string start = text.substr(0, kOlderLogStart), end = text.substr(text.size() - kOlderLogEnd);
    if (const size_t line = start.rfind('\n'); line != std::string::npos && start.size() - line < 4096) start.resize(line);
    DropPartialLine(end);
    text = start + "\n[... left out ...]\n" + end;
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
    // "O'Beispiel" is one name; a path that ends with the name has its text behind it.
    const std::string_view all = text;
    size_t end = name;
    bool folder = false;
    for (; end < text.size(); ++end) {
      if (end > name && (PathStart(all, end) || HomeStart(all.substr(end)))) break;  // the next path: its slash isn't this one's
      if (OneOf(text[end], "\\\"<>|*?:;\r\n\t") || (text[end] == '/' && DividesFolders(all, end))) {
        folder = OneOf(text[end], "/\\");
        break;
      }
      if (text[end] == '\'' && (end + 1 >= text.size() || !WordByte(text[end + 1]))) break;
    }
    if (!folder) {
      const std::string_view tail = all.substr(name, end - name);
      const size_t said = FindTextStart(tail);
      end = name + (said < tail.size() ? said : WithoutJoin(tail));
    }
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
    while (end < text.size() && !OneOf(text[end], "/\\\"<>|*?\r\n\t") &&
           (text[end] != '\'' || (end + 1 < text.size() && WordByte(text[end + 1])))) {
      ++end;
    }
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
  const std::string private_text = CleanReportText(WithoutPrivateWords(text, private_words));
  report += private_text;
  if (!private_text.empty() && private_text.back() != '\n') report += '\n';
}

}  // namespace

std::string WithoutPrivateWords(const std::string& text, const std::vector<std::pair<std::string, std::string>>& words) {
  struct Wanted {
    const std::pair<std::string, std::string>* word;
    char32_t first;
  };
  std::vector<Wanted> wanted;
  for (const auto& word : words) {
    if (!word.first.empty() && !OurWord(word.first)) wanted.push_back({&word, LetterAt(word.first, 0).code});
  }
  std::string out;
  out.reserve(text.size());
  size_t pos = 0;
  while (pos < text.size()) {
    const std::pair<std::string, std::string>* match = nullptr;
    size_t length = 0;
    const char32_t here = LetterAt(text, pos).code;
    for (const Wanted& w : wanted) {
      if (w.first != here || (match && w.word->first.size() <= match->first.size())) continue;
      const size_t found = MatchLength(text, pos, w.word->first);
      if (found && StandsAlone(text, pos, pos + found)) {
        match = w.word;
        length = found;
      }
    }
    if (match) {
      out += match->second;
      pos += length;
    } else {
      out += text[pos++];
    }
  }
  return out;
}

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
  // From the start of the game; a note has the same line of its own moment.
  add("Graphics memory at the start", After(LastWith(log, "Graphics memory: "), "Graphics memory: "));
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
          "Game: " + program + "\nMade by the game's Report a problem (without Core of Light)\nAttached to a GitHub issue, everybody can open this file. It holds this text and pictures of the game, no game files.",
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
