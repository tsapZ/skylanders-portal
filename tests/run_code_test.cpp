// run_code: a run's settings as a code to share.

#include <algorithm>
#include <cctype>
#include <iterator>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "portal/figure_crypto.h"
#include "portal/run_code.h"
#include "portal/run_logic.h"
#include "test_util.h"

using namespace skylanders::portal;
using namespace skylanders::portal::run;

namespace {

std::string ValueIn(const RunCode& code, std::string_view name) {
  for (const auto& [key, value] : code.values) {
    if (key == name) return value;
  }
  return "missing";
}

// A Soul Gem run with the shop, coins and one of three to pick.
const ModeValues kShopRun = {{"run_soul_gems", "true"}, {"run_level_random", "false"}, {"run_level_pick", "true"},
                             {"run_shop", "true"},      {"run_redraw", "1"},           {"run_team_size", "0"}};

void TestThereAndBack() {
  const std::string code = MakeRunCode(kShopRun);
  CHECK(code.starts_with("COL-") && code.size() <= 32);
  const auto read = ReadRunCode(code);
  CHECK(read && read->unknown == 0 && read->seed == 0);
  if (!read) return;
  CHECK(read->values.size() == std::size(kModeSettings));
  for (const std::string_view name : kModeSettings) CHECK(ValueIn(*read, name) != "missing");
  for (const auto& [name, value] : kShopRun) CHECK(ValueIn(*read, name) == value);
  CHECK(ValueIn(*read, "run_nuzlocke") == "false" && ValueIn(*read, "run_items_locked") == "false");
  CHECK(ModeOf(read->values) == Mode::kSoulGems);
  CHECK(MakeRunCode(read->values) == code);

  // The same luck.
  for (const uint32_t seed : {1u, 127u, 128u, 0x12345678u, 0xFFFFFFFFu}) {
    const auto lucky = ReadRunCode(MakeRunCode(kShopRun, seed));
    CHECK(lucky && lucky->seed == seed && lucky->values == read->values);
  }
}

// Every setting on its own, each value it can have.
void TestEverySetting() {
  for (const std::string_view name : kModeSettings) {
    const bool number = name == "run_redraw" || name == "run_team_size" || name == "run_shop_every" || name == "run_packs";
    const int least = name == "run_shop_every" ? 1 : 0;
    const int most = name == "run_redraw" || name == "run_shop_every" || name == "run_packs" ? 3 : name == "run_team_size" ? 6 : 1;
    for (int value = least; value <= most; ++value) {
      const std::string text = number ? std::to_string(value) : value ? "true" : "false";
      const auto read = ReadRunCode(MakeRunCode({{std::string(name), text}}));
      CHECK(read && ValueIn(*read, name) == text);
    }
  }
  // A value no version has, or a setting that isn't one of a run, doesn't come into the code.
  CHECK(MakeRunCode({{"run_team_size", "7"}, {"run_redraw", "x"}, {"frame_rate_limit", "30"}}) == MakeRunCode({}));
  const auto plain = ReadRunCode(MakeRunCode({}));
  CHECK(plain && ModeOf(plain->values) == Mode::kNormal);
}

// The code of a version with more settings: `bytes` with their check, as MakeRunCode writes them.
std::string CodeOf(std::vector<uint8_t> bytes) {
  const uint16_t check = FigureCrc16(bytes.data(), bytes.size());
  bytes.push_back(uint8_t(check >> 8));
  bytes.push_back(uint8_t(check));
  std::string code = "COL-";
  uint64_t held = 0;
  int bits = 0;
  for (const uint8_t byte : bytes) {
    held = held << 8 | byte;
    for (bits += 8; bits >= 5; bits -= 5) code += "0123456789ABCDEFGHJKMNPQRSTVWXYZ"[held >> (bits - 5) & 31];
  }
  if (bits) code += "0123456789ABCDEFGHJKMNPQRSTVWXYZ"[held << (5 - bits) & 31];
  return code;
}

void TestNewer() {
  CHECK(CodeOf({1, 2, 1, 6, 1}) == "COL-" + [] {
    std::string bare = MakeRunCode({{"run_soul_gems", "true"}, {"run_shop", "true"}}).substr(4);
    std::erase(bare, '-');
    return bare;
  }());
  // A code from before the elemental gates' switch (number 23): shut.
  const auto before = ReadRunCode(CodeOf({1, 2, 1, 6, 1}));
  CHECK(before && before->unknown == 0 && ValueIn(*before, "run_gates_open") == "false");
  const auto gates = ReadRunCode(CodeOf({1, 2, 1, 23, 1}));
  CHECK(gates && gates->unknown == 0 && ValueIn(*gates, "run_gates_open") == "true");
  // Setting 300 with the value 1000, and a limit of 9 Skylanders: the rest is read, the two are counted.
  const auto read = ReadRunCode(CodeOf({1, 2, 1, 0xAC, 0x02, 0xE8, 0x07, 8, 9, 6, 1}));
  CHECK(read && read->unknown == 2 && ValueIn(*read, "run_soul_gems") == "true" && ValueIn(*read, "run_shop") == "true");
  CHECK(read && ValueIn(*read, "run_team_size") == "0");
  CHECK(!ReadRunCode(CodeOf({2, 2, 1})));                                // another format
  CHECK(!ReadRunCode(CodeOf({1, 2})));                                   // a setting without its value
  CHECK(!ReadRunCode(CodeOf({1, 2, 0xFF, 0xFF, 0xFF, 0xFF, 0x7F})));     // more than 32 bits
}

// As it comes out of a chat.
void TestTyped() {
  const std::string code = MakeRunCode(kShopRun, 77);
  std::string small = code;
  std::transform(small.begin(), small.end(), small.begin(), [](char c) { return char(std::tolower(static_cast<unsigned char>(c))); });
  std::string bare = code;
  std::erase(bare, '-');
  std::string letters = code;
  for (size_t i = 4; i < letters.size(); ++i) {
    if (letters[i] == '0') letters[i] = 'o';
    if (letters[i] == '1') letters[i] = 'l';
  }
  for (const std::string& text : {small, bare, letters, "  `" + code + "`", "Colin's run: " + code + " have fun", code + "."}) {
    const auto read = ReadRunCode(text);
    CHECK(read && read->seed == 77 && ValueIn(*read, "run_shop") == "true");
  }
  for (const char* text : {"", "COL", "COL-", "col", "hello", "COL-00000", "COL-UUUUU"}) CHECK(!ReadRunCode(text));
}

// One wrong letter, or two in the wrong order, is never another run.
void TestMistakes() {
  const std::string code = MakeRunCode(kShopRun, 0xABCDEF);
  constexpr std::string_view kAll = "0123456789ABCDEFGHJKMNPQRSTVWXYZ";
  for (size_t i = 4; i < code.size(); ++i) {
    if (code[i] == '-') continue;
    for (const char c : kAll) {
      std::string wrong = code;
      if (wrong[i] == c) continue;
      wrong[i] = c;
      CHECK(!ReadRunCode(wrong));
    }
    if (i + 1 < code.size() && code[i + 1] != '-' && code[i + 1] != code[i]) {
      std::string swapped = code;
      std::swap(swapped[i], swapped[i + 1]);
      CHECK(!ReadRunCode(swapped));
    }
  }
  for (size_t size = 4; size < code.size(); ++size) CHECK(!ReadRunCode(std::string_view(code).substr(0, size)));
}

}  // namespace

int main() {
  TestThereAndBack();
  TestEverySetting();
  TestNewer();
  TestTyped();
  TestMistakes();
  return Finish("run_code");
}
