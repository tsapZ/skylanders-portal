#include "portal/run_code.h"

#include <algorithm>
#include <charconv>
#include <iterator>
#include <vector>

#include "portal/figure_crypto.h"

namespace skylanders::portal::run {

namespace {

// The code's bytes: kFormat, then number and value of each setting (both as Varint), then two bytes CRC-16 over all before.
constexpr uint8_t kFormat = 1;
constexpr uint32_t kSeedNumber = 1;

struct Setting {
  uint32_t number;  // never changed and never used again
  std::string_view name;
  uint32_t left_out;  // the value of a code that doesn't name it; never changed either, whatever the default becomes
  uint32_t most;      // 1: a switch, written "true" and "false" in the settings
};
constexpr Setting kSettings[] = {
    {2, "run_soul_gems", 0, 1},      {3, "run_nuzlocke", 0, 1},       {4, "run_level_random", 1, 1},
    {5, "run_level_pick", 0, 1},     {6, "run_shop", 0, 1},           {7, "run_redraw", 1, 3},
    {8, "run_team_size", 0, 6},      {9, "run_no_healing", 0, 1},     {10, "run_nuzlocke_gems", 0, 1},
    {11, "run_gem_random", 0, 1},    {12, "run_fall_here", 0, 1},     {13, "run_second_chance", 0, 1},
    {14, "run_versions_apart", 0, 1}, {15, "run_items_locked", 0, 1}, {16, "run_seller", 0, 1},
    {17, "run_shop_missed", 1, 1},    {18, "run_gem_finish", 0, 1},     {19, "run_shop_every", 1, 3},
    {20, "run_star_shards", 1, 1},   {21, "run_stars_more", 0, 1},    {22, "run_packs", 0, 3},
    {23, "run_gates_open", 0, 1},
};
static_assert(std::size(kSettings) == std::size(kModeSettings), "a new setting needs a number here");

// Crockford's 32 letters: no I, L, O and U, which are read or typed wrongly.
constexpr std::string_view kLetters = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
constexpr std::string_view kMark = "COL";
constexpr size_t kGroup = 5;
constexpr size_t kMostLetters = 200;

void PutVarint(std::vector<uint8_t>& out, uint32_t value) {
  for (; value >= 0x80; value >>= 7) out.push_back(uint8_t(value) | 0x80);
  out.push_back(uint8_t(value));
}

bool TakeVarint(const std::vector<uint8_t>& in, size_t end, size_t& at, uint32_t& value) {
  value = 0;
  for (int shift = 0; shift < 35; shift += 7) {
    if (at >= end) return false;
    const uint8_t byte = in[at++];
    if (shift == 28 && byte > 0x0F) return false;  // more than 32 bits
    value |= uint32_t(byte & 0x7F) << shift;
    if (!(byte & 0x80)) return true;
  }
  return false;
}

std::optional<uint32_t> ValueOf(const Setting& setting, std::string_view text) {
  if (text == "true") return 1;
  if (text == "false") return 0;
  uint32_t value = 0;
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), value);
  if (error != std::errc() || end != text.data() + text.size() || value > setting.most) return std::nullopt;
  return value;
}

std::string TextOf(const Setting& setting, uint32_t value) {
  if (setting.most == 1) return value ? "true" : "false";
  return std::to_string(value);
}

char Upper(char c) { return c >= 'a' && c <= 'z' ? char(c - 'a' + 'A') : c; }

// The letter's five bits; -1: none of them.
int Bits(char c) {
  c = Upper(c);
  if (c == 'O') c = '0';
  if (c == 'I' || c == 'L') c = '1';
  const size_t at = kLetters.find(c);
  return at == std::string_view::npos ? -1 : int(at);
}

std::optional<RunCode> Read(std::string_view letters) {
  std::vector<uint8_t> bytes;
  uint32_t held = 0;
  int bits = 0;
  for (const char c : letters) {
    if (c == '-') continue;
    held = held << 5 | uint32_t(Bits(c));
    bits += 5;
    if (bits >= 8) {
      bits -= 8;
      bytes.push_back(uint8_t(held >> bits));
      held &= (1u << bits) - 1;
    }
  }
  if (bits >= 5 || held != 0) return std::nullopt;  // a letter too many, or the last one says more than a code does
  if (bytes.size() < 3 || bytes[0] != kFormat) return std::nullopt;
  const size_t end = bytes.size() - 2;
  if (FigureCrc16(bytes.data(), end) != (bytes[end] << 8 | bytes[end + 1])) return std::nullopt;

  uint32_t values[std::size(kSettings)];
  for (size_t i = 0; i < std::size(kSettings); ++i) values[i] = kSettings[i].left_out;
  RunCode code;
  for (size_t at = 1; at < end;) {
    uint32_t number = 0, value = 0;
    if (!TakeVarint(bytes, end, at, number) || !TakeVarint(bytes, end, at, value)) return std::nullopt;
    if (number == kSeedNumber) {
      code.seed = value;
      continue;
    }
    const auto* setting = std::find_if(std::begin(kSettings), std::end(kSettings),
                                       [&](const Setting& s) { return s.number == number; });
    if (setting == std::end(kSettings) || value > setting->most) {
      ++code.unknown;  // a newer version's setting, or its new choice of one this version has
    } else {
      values[setting - kSettings] = value;
    }
  }
  for (size_t i = 0; i < std::size(kSettings); ++i) {
    code.values.emplace_back(std::string(kSettings[i].name), TextOf(kSettings[i], values[i]));
  }
  return code;
}

}  // namespace

std::string MakeRunCode(const ModeValues& values, uint32_t seed) {
  std::vector<uint8_t> bytes{kFormat};
  for (const Setting& setting : kSettings) {
    const auto it = std::find_if(values.begin(), values.end(), [&](const auto& value) { return value.first == setting.name; });
    if (it == values.end()) continue;
    const std::optional<uint32_t> value = ValueOf(setting, it->second);
    if (!value || *value == setting.left_out) continue;
    PutVarint(bytes, setting.number);
    PutVarint(bytes, *value);
  }
  if (seed) {
    PutVarint(bytes, kSeedNumber);
    PutVarint(bytes, seed);
  }
  const uint16_t check = FigureCrc16(bytes.data(), bytes.size());
  bytes.push_back(uint8_t(check >> 8));
  bytes.push_back(uint8_t(check));

  std::string code(kMark);
  size_t letters = 0;
  const auto put = [&](uint32_t five) {
    if (letters++ % kGroup == 0) code += '-';
    code += kLetters[five & 31];
  };
  uint32_t held = 0;
  int bits = 0;
  for (const uint8_t byte : bytes) {
    held = held << 8 | byte;
    bits += 8;
    while (bits >= 5) {
      bits -= 5;
      put(held >> bits);
    }
    held &= (1u << bits) - 1;
  }
  if (bits) put(held << (5 - bits));
  return code;
}

std::optional<RunCode> ReadRunCode(std::string_view text) {
  std::string upper(text);
  std::transform(upper.begin(), upper.end(), upper.begin(), Upper);
  // Every place that looks like the mark, so a sentence with "Colin" in front of the code does no harm.
  for (size_t mark = upper.find(kMark); mark != std::string::npos; mark = upper.find(kMark, mark + 1)) {
    std::string_view letters = std::string_view(upper).substr(mark + kMark.size());
    size_t size = 0;
    while (size < letters.size() && size < kMostLetters && (letters[size] == '-' || Bits(letters[size]) >= 0)) ++size;
    if (std::optional<RunCode> code = Read(letters.substr(0, size))) return code;
  }
  return std::nullopt;
}

}  // namespace skylanders::portal::run
