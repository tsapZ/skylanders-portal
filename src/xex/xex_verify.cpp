#include "xex/xex_verify.h"

#include <crypto/sha256.h>

#include "xex/title_update.h"
#include "xex/xex_header.h"

#include <algorithm>
#include <cctype>
#include <fstream>
#include <utility>
#include <vector>

namespace skylanders::xex {

namespace {

constexpr size_t kChunkBytes = 64 * 1024;

std::optional<std::string> NormalizeHash(std::string_view s) {
  size_t begin = 0;
  size_t end = s.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  s = s.substr(begin, end - begin);
  if (s.size() != 64) return std::nullopt;
  std::string out;
  out.reserve(64);
  for (char c : s) {
    if (!std::isxdigit(static_cast<unsigned char>(c))) return std::nullopt;
    out.push_back(static_cast<char>(std::tolower(static_cast<unsigned char>(c))));
  }
  return out;
}

// A code pin ("82450000:" and a SHA-256), upper-case address, lower-case hash.
std::optional<std::string> NormalizePin(std::string_view s) {
  size_t begin = 0;
  size_t end = s.size();
  while (begin < end && std::isspace(static_cast<unsigned char>(s[begin]))) ++begin;
  while (end > begin && std::isspace(static_cast<unsigned char>(s[end - 1]))) --end;
  s = s.substr(begin, end - begin);
  if (s.size() != 9 + 64 || s[8] != ':') return std::nullopt;
  std::string out;
  for (size_t i = 0; i < 8; ++i) {
    if (!std::isxdigit(static_cast<unsigned char>(s[i]))) return std::nullopt;
    out.push_back(static_cast<char>(std::toupper(static_cast<unsigned char>(s[i]))));
  }
  const auto hash = NormalizeHash(s.substr(9));
  if (!hash) return std::nullopt;
  return out + ":" + *hash;
}

// The SHA-256 entries of an expected list, without the code pins, comma separated.
std::string ExpectedHashes(std::string_view list, size_t& count) {
  std::string out;
  count = 0;
  for (size_t start = 0;;) {
    const size_t comma = list.find(',', start);
    const auto hash = NormalizeHash(list.substr(start, comma == std::string_view::npos ? std::string_view::npos
                                                                                      : comma - start));
    if (hash) out += (count++ ? "," : "") + *hash;
    if (comma == std::string_view::npos) break;
    start = comma + 1;
  }
  return out;
}

struct HeaderFacts {
  std::string header;
  std::string code_pin;
};

// The XEX2 header of the file (up to 1 MB of it), described, and its code pin.
std::optional<HeaderFacts> ReadHeaderFacts(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  std::vector<uint8_t> head(64 * 1024);
  in.read(reinterpret_cast<char*>(head.data()), static_cast<std::streamsize>(head.size()));
  head.resize(static_cast<size_t>(in.gcount()));
  if (head.size() >= 12) {
    const size_t header_size = detail::Be32(head.data() + 8);
    if (header_size > head.size() && header_size <= (1u << 20)) {
      const size_t have = head.size();
      head.resize(header_size);
      in.read(reinterpret_cast<char*>(head.data() + have), static_cast<std::streamsize>(header_size - have));
      head.resize(have + static_cast<size_t>(in.gcount()));
    }
  }
  const auto h = ParseXexHeader(head.data(), head.size());
  if (!h) return std::nullopt;
  HeaderFacts facts{DescribeXexHeader(*h), {}};
  if (h->code_pages_size) {
    sha256::SHA256 hasher;
    hasher.add(head.data() + h->code_pages_offset, h->code_pages_size);
    facts.code_pin = CodePin(*h, hasher.getHash());
  }
  return facts;
}

}  // namespace

std::optional<std::string> XexCodePin(const std::filesystem::path& path) {
  const auto facts = ReadHeaderFacts(path);
  if (!facts || facts->code_pin.empty()) return std::nullopt;
  return facts->code_pin;
}

std::optional<std::string> Sha256File(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;

  sha256::SHA256 hasher;
  std::vector<char> buf(kChunkBytes);
  while (in) {
    in.read(buf.data(), static_cast<std::streamsize>(buf.size()));
    const std::streamsize n = in.gcount();
    if (n > 0) hasher.add(buf.data(), static_cast<size_t>(n));
  }
  if (in.bad()) return std::nullopt;

  return hasher.getHash();
}

XexCheckResult VerifyXex(const std::filesystem::path& xex, std::string_view expected_list) {
  // One hash per supported disc (docs/game/discs.md) and the code pins, comma separated.
  std::vector<std::string> expected;
  std::vector<std::string> pins;
  std::string own_code;  // "code=<pin>": the code this build is recompiled from (cmake/game_xex.cmake)
  std::vector<std::pair<std::string, std::string>> siblings;  // "sibling=<exe>@<pin>": {pin, exe}
  for (size_t start = 0;;) {
    const size_t comma = expected_list.find(',', start);
    auto entry = expected_list.substr(start, comma == std::string_view::npos ? std::string_view::npos : comma - start);
    while (!entry.empty() && std::isspace(static_cast<unsigned char>(entry.front()))) entry.remove_prefix(1);
    if (const auto hash = NormalizeHash(entry)) {
      expected.push_back(*hash);
    } else if (const auto pin = NormalizePin(entry)) {
      pins.push_back(*pin);
    } else if (entry.starts_with("code=") && NormalizePin(entry.substr(5))) {
      own_code = *NormalizePin(entry.substr(5));
    } else if (entry.starts_with("sibling=") && entry.find('@') != std::string_view::npos) {
      // An exe's file name only, next to this one: no folders, nothing empty.
      const auto rest = entry.substr(8);
      const auto at = rest.find('@');
      const auto exe = rest.substr(0, at);
      const auto pin = NormalizePin(rest.substr(at + 1));
      if (exe.empty() || !pin || exe.find_first_of("/\\:") != std::string_view::npos || exe == "." || exe == "..") {
        return {XexCheck::BadExpected, {}};
      }
      siblings.emplace_back(*pin, std::string(exe));
    } else if (entry.starts_with("update=") || entry.starts_with("own_update=")) {
      // A title update's exe and this build's own update: title_update.h reads them.
    } else {
      return {XexCheck::BadExpected, {}};
    }
    if (comma == std::string_view::npos) break;
    start = comma + 1;
  }
  const auto actual = Sha256File(xex);
  if (!actual) return {XexCheck::Unreadable, {}};
  XexCheckResult result{XexCheck::Mismatch, *actual};
  if (const auto facts = ReadHeaderFacts(xex)) {
    result.header = facts->header;
    result.code_pin = facts->code_pin;
  }
  for (const auto& hash : expected) {
    if (*actual == hash) result.status = XexCheck::Match;
  }
  if (result.status == XexCheck::Mismatch && !result.code_pin.empty()) {
    for (const auto& pin : pins) {
      if (result.code_pin == pin) result.status = XexCheck::SameCode;
    }
  }
  // A listed disc whose code isn't the code this build was recompiled from can't run here (Core of Light #135:
  // SuperChargers' French / Dutch disc, listed for builds made from it, crashed the download built from En/De).
  // (Only with a pin to compare: a listed file whose header can't be read keeps its Match.)
  if (!own_code.empty() && !result.code_pin.empty() && result.status != XexCheck::Mismatch &&
      result.code_pin != own_code) {
    result.status = XexCheck::Mismatch;
    result.other_build = true;
  }
  // The other build's own exe, when this one ships next to it: any file with that code, listed or not.
  if (!own_code.empty() && !result.code_pin.empty() && result.code_pin != own_code) {
    for (const auto& [pin, exe] : siblings) {
      if (pin != result.code_pin) continue;
      result.status = XexCheck::Mismatch;
      result.other_build = true;
      result.sibling_exe = exe;
      break;
    }
  }
  return result;
}

std::string Utf8(const std::filesystem::path& p) {
  const auto u = p.u8string();
  return std::string(reinterpret_cast<const char*>(u.data()), u.size());
}

std::string DescribeXexProblem(const std::filesystem::path& xex, const XexCheckResult& result,
                               std::string_view expected_sha256, std::string_view game, bool german) {
  switch (result.status) {
    case XexCheck::Match:
    case XexCheck::SameCode:
      // The disc is right; a title update's default.xexp beside it is not (title_update.h): the SDK applies it to
      // this exe, whose code is the disc's alone, and the game breaks (2026-12-15, all six games).
      return RomTitleUpdateProblem(xex.parent_path(), expected_sha256, german);
    case XexCheck::Unreadable:
      // The path is the one the game reads (rom\default.xex in the game's folder): saying "the game
      // folder" alone had people put the disc next to the exe (seen on a fresh Windows, 2026-11-01).
      if (german) {
        return "Kann " + Utf8(xex) +
               " nicht lesen.\nDie entpackte Disc von " + std::string(game) +
               " geh\xC3\xB6rt in den Ordner rom im Spielordner, mit default.xex direkt darin."
               "\nStarte das Setup noch einmal und w\xC3\xA4hle deine Disc, oder richte das Spiel in Core of Light ein.";
      }
      return "Cannot read " + Utf8(xex) +
             "\nThe extracted " + std::string(game) +
             " disc belongs in the rom folder in the game's folder, with default.xex directly in it."
             "\nRun the setup again and pick your disc, or set the game up in Core of Light.";
    case XexCheck::Mismatch: {
      // The game starts the sibling exe itself; this text is for when it isn't there (or the setup's check).
      if (german && result.other_build && !result.sibling_exe.empty()) {
        return "Diese Disc von " + std::string(game) + " ist eine andere Fassung des Spiels (" + result.header +
               "). Sie l\xC3\xA4uft mit " + result.sibling_exe + ". Diese Datei geh\xC3\xB6rt neben die exe des Spiels und fehlt dort.\n"
               "Starte das Setup noch einmal, oder aktualisiere das Spiel in Core of Light.";
      }
      if (german && result.other_build) {
        return "Diese Disc von " + std::string(game) + " ist eine andere Fassung des Spiels (" + result.header +
               "). Dieser Download ist aus einer anderen gemacht und kann sie nicht ausf\xC3\xBChren.\n"
               "Aus dem Quellcode mit dieser Disc gebaut l\xC3\xA4uft sie (docs/development.md).";
      }
      if (result.other_build && !result.sibling_exe.empty()) {
        return "This " + std::string(game) + " disc is another build of the game (" + result.header +
               "). It runs with " + result.sibling_exe + ", which belongs next to this game's exe but isn't "
               "there.\nRun the setup again, or update the game in Core of Light.";
      }
      if (result.other_build) {
        return "This " + std::string(game) + " disc is another build of the game (" + result.header +
               "): its code isn't the code this download was made from, so it can't run it.\n"
               "The port built from source with this disc runs it (docs/development.md).";
      }
      size_t count = 0;
      const std::string hashes = ExpectedHashes(expected_sha256, count);
      std::string text =
          german ? "default.xex ist keine Fassung, die hier l\xC3\xA4uft.\nErwartet, SHA-256" + std::string(count == 1 ? ": " : " (eine davon): ") +
                       hashes + "\nGefunden, SHA-256: " + result.actual_sha256
                 : "default.xex is not a supported build.\nExpected SHA-256" + std::string(count == 1 ? ": " : " (one of): ") +
                       hashes + "\nFound SHA-256:    " + result.actual_sha256;
      if (!result.header.empty() && german) {
        text += "\nGefunden: " + result.header + "\nDas ist nicht der Code der unterst\xC3\xBCtzten Disc, deshalb l\xC3\xA4uft das Spiel damit nicht.";
      } else if (!result.header.empty()) {
        text += "\nFound: " + result.header + "\nIts code isn't the supported disc's, so this port can't run it.";
      }
      return text;
    }
    case XexCheck::BadExpected:
      break;
  }
  return "Internal error: the pinned SHA-256 is malformed.";
}

namespace {

// Whether `dir` has the path `parts[i..]`, a "*" part matching any one folder.
bool HasRomPath(const std::filesystem::path& dir, const std::vector<std::string>& parts, size_t i) {
  std::error_code ec;
  if (i == parts.size()) return std::filesystem::exists(dir, ec);
  if (parts[i] != "*") {
    const std::u8string u8(reinterpret_cast<const char8_t*>(parts[i].data()), parts[i].size());
    return HasRomPath(dir / std::filesystem::path(u8), parts, i + 1);
  }
  for (std::filesystem::directory_iterator it(dir, ec), end; !ec && it != end; it.increment(ec)) {
    if (it->is_directory(ec) && HasRomPath(it->path(), parts, i + 1)) return true;
  }
  return false;
}

}  // namespace

std::string MissingRomFile(const std::filesystem::path& rom, std::string_view required) {
  while (!required.empty()) {
    const size_t comma = required.find(',');
    std::string_view entry = required.substr(0, comma);
    required = comma == std::string_view::npos ? std::string_view{} : required.substr(comma + 1);
    while (!entry.empty() && std::isspace(static_cast<unsigned char>(entry.front()))) entry.remove_prefix(1);
    while (!entry.empty() && std::isspace(static_cast<unsigned char>(entry.back()))) entry.remove_suffix(1);
    if (entry.empty()) continue;
    std::vector<std::string> parts;
    for (size_t start = 0; start <= entry.size();) {
      const size_t slash = std::min(entry.find('/', start), entry.size());
      if (slash > start) parts.emplace_back(entry.substr(start, slash - start));
      start = slash + 1;
    }
    if (!HasRomPath(rom, parts, 0)) return std::string(entry);
  }
  return {};
}

std::string DescribeMissingRomFile(const std::filesystem::path& rom, std::string_view missing,
                                   std::string_view game, bool german) {
  std::string shown(missing);
  for (char& c : shown) {
    if (c == '/') c = '\\';
  }
  const bool any_folder = shown.find('*') != std::string::npos;
  if (german) {
    return "Die Disc von " + std::string(game) + " in " + Utf8(rom) + " ist unvollst\xC3\xA4ndig: " + shown + " fehlt" +
           (any_folder ? " (* steht f\xC3\xBCr einen Sprachordner wie eng)." : ".") +
           "\nManche Programme lassen beim Entpacken Unterordner weg."
           "\nRichte die Disc noch einmal von der ISO ein: Starte das Setup des Spiels und w\xC3\xA4hle sie, oder nimm Core of Light.";
  }
  return "The " + std::string(game) + " disc in " + Utf8(rom) + " is incomplete: " +
         (any_folder ? "no " + shown + " (* is a language folder such as eng)." : shown + " is missing.") +
         "\nSome extraction tools leave out subfolders."
         "\nSet the disc up again from the ISO: run the game's setup again and pick it, or use Core of Light.";
}

}  // namespace skylanders::xex
