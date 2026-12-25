#include "xex/title_update.h"

#include <cctype>
#include <optional>
#include <system_error>

#include "xex/xex_verify.h"

namespace skylanders::xex {
namespace {

namespace fs = std::filesystem;

std::string Lower(std::string_view s) {
  std::string out(s);
  for (char& c : out) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
  return out;
}

bool IsSha256(std::string_view s) {
  if (s.size() != 64) return false;
  for (const char c : s) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return false;
  }
  return true;
}

// The list's entries, comma separated, leading blanks dropped (as VerifyXex reads them).
template <typename Fn>
void ForEachEntry(std::string_view list, Fn&& fn) {
  for (size_t start = 0;;) {
    const size_t comma = list.find(',', start);
    auto entry = list.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
    while (!entry.empty() && std::isspace(static_cast<unsigned char>(entry.front()))) entry.remove_prefix(1);
    while (!entry.empty() && std::isspace(static_cast<unsigned char>(entry.back()))) entry.remove_suffix(1);
    fn(entry);
    if (comma == std::string_view::npos) break;
    start = comma + 1;
  }
}

std::string Short(std::string_view sha) { return std::string(sha.substr(0, 12)); }

bool SameExe(std::string_view a, std::string_view b) {
#if defined(_WIN32)
  return Lower(a) == Lower(b);
#else
  return a == b;
#endif
}

}  // namespace

std::vector<TitleUpdateEntry> TitleUpdates(std::string_view list) {
  std::vector<TitleUpdateEntry> out;
  ForEachEntry(list, [&](std::string_view entry) {
    if (!entry.starts_with("update=")) return;
    const auto rest = entry.substr(7);
    const size_t first = rest.find('@');
    if (first == std::string_view::npos) return;
    const size_t second = rest.find('@', first + 1);
    if (second == std::string_view::npos) return;
    const auto exe = rest.substr(0, first);
    const auto base = rest.substr(first + 1, second - first - 1);
    const auto update = rest.substr(second + 1);
    // An exe's file name only, beside this one: no folders, nothing empty (as "sibling=").
    if (exe.empty() || exe.find_first_of("/\\:") != std::string_view::npos || exe == "." || exe == "..") return;
    if (!IsSha256(base) || !IsSha256(update)) return;
    out.push_back({std::string(exe), Lower(base), Lower(update)});
  });
  return out;
}

std::string OwnTitleUpdate(std::string_view list) {
  std::string own;
  ForEachEntry(list, [&](std::string_view entry) {
    if (entry.starts_with("own_update=") && IsSha256(entry.substr(11))) own = Lower(entry.substr(11));
  });
  return own;
}

fs::path TitleUpdateFolder(const fs::path& rom) {
  std::error_code ec;
  fs::path absolute = fs::absolute(rom, ec);
  if (ec) absolute = rom;
  // "rom" and "rom\" alike: the folder beside it.
  absolute = absolute.lexically_normal();
  if (!absolute.has_filename()) absolute = absolute.parent_path();
  return absolute.parent_path() / "update";
}

TitleUpdateChoice ChooseTitleUpdate(const fs::path& update_folder, std::string_view xex_sha256, std::string_view list,
                                    std::string_view own_exe, bool mounted) {
  TitleUpdateChoice choice;
  const fs::path& folder = update_folder;
  const fs::path patch = folder / "default.xexp";
  std::error_code ec;
  if (!fs::is_regular_file(patch, ec)) return choice;
  const std::optional<std::string> actual = Sha256File(patch);
  if (!actual) {
    choice.note = "Title update: cannot read " + Utf8(patch) + "; playing without it";
    return choice;
  }
  const std::string update = Lower(*actual);
  const std::string disc = Lower(xex_sha256);
  bool known = false;
  for (const auto& entry : TitleUpdates(list)) {
    if (entry.update_sha256 != update) continue;
    known = true;
    if (entry.base_sha256 != disc || SameExe(entry.exe, own_exe)) continue;
    choice.exe = entry.exe;
    choice.note = "Title update " + Short(update) + " in " + Utf8(folder) + ": starting " + entry.exe;
    return choice;
  }
  choice.note = known ? "The title update in " + Utf8(folder) + " (" + Short(update) +
                            ") is made for another copy of the disc than this one (default.xex " + Short(disc) +
                            "); playing without it"
                      : Utf8(patch) + " is no title update this build knows (SHA-256 " + update +
                            "); playing without it";
  // Mounted as update:, the SDK would apply it to this exe all the same (user_module.cpp).
  if (mounted) {
    choice.problem = Utf8(patch) + (known ? " is a title update made for another copy of the disc."
                                         : " is a title update this build has no exe for.") +
                     "\nWith --update_data_root it would be applied to this exe and break the game: take the "
                     "setting away, or point it at the update this disc's update exe is made for.";
  }
  return choice;
}

std::string OwnTitleUpdateProblem(const fs::path& update_folder, std::string_view xex_sha256, std::string_view list,
                                  std::string_view game) {
  const std::string own = OwnTitleUpdate(list);
  if (own.empty()) return {};
  const fs::path& folder = update_folder;
  const fs::path patch = folder / "default.xexp";
  const std::string name(game);
  std::error_code ec;
  if (!fs::is_regular_file(patch, ec)) {
    return "This is " + name + " with its title update, and the update's files aren't there.\nPut them (default.xexp "
           "and the update's other files) into " + Utf8(folder) + ", or start the game's own exe to play without the "
           "update.";
  }
  const std::optional<std::string> actual = Sha256File(patch);
  if (!actual) return "Cannot read " + Utf8(patch) + ".";
  if (Lower(*actual) != own) {
    return Utf8(patch) + " is another title update than the one this exe is made for (SHA-256 " + Lower(*actual) +
           ", made for " + own + ").\nStart the game's own exe, or put the update this exe is made for there.";
  }
  // Its entry names the disc it is made for (CMake refuses a build without one; this is the run's own guard).
  bool listed = false;
  for (const auto& entry : TitleUpdates(list)) {
    if (entry.update_sha256 != own) continue;
    listed = true;
    if (entry.base_sha256 != Lower(xex_sha256)) {
      return "The title update runs only with the copy of the " + name + " disc it is made for, and this disc's "
             "default.xex is another one (SHA-256 " + Lower(xex_sha256) + ").\nStart the game's own exe to play "
             "this disc without the update.";
    }
  }
  if (!listed) return "This build's title update (SHA-256 " + own + ") has no entry naming its disc: a broken build.";
  return {};
}

std::string RomTitleUpdateProblem(const fs::path& rom, std::string_view list, bool german) {
  const fs::path patch = rom / "default.xexp";
  std::error_code ec;
  if (!fs::is_regular_file(patch, ec)) return {};
  const std::string own = OwnTitleUpdate(list);
  if (!own.empty()) {
    const std::optional<std::string> actual = Sha256File(patch);
    if (actual && Lower(*actual) == own) return {};
  }
  if (german) {
    return "Im Ordner des Spiels liegt ein Titel-Update (default.xexp): " + Utf8(rom) +
           ". Dort macht es das Spiel kaputt.\nVerschiebe es mit den anderen Dateien des Updates nach " + Utf8(TitleUpdateFolder(rom)) +
           ": Ein Spiel mit einer Fassung f\xC3\xBCr dieses Update startet es von dort, jedes andere l\xC3\xA4uft ohne.";
  }
  return "There is a title update (default.xexp) in the game's folder, " + Utf8(rom) +
         ". There it breaks the game.\nMove it, with the update's other files, into " + Utf8(TitleUpdateFolder(rom)) +
         ": a game that has a build for that update starts it from there, any other plays without it.";
}

}  // namespace skylanders::xex
