// The settings' symbols and headings (portal/setting_look.h).
#include "portal/setting_look.h"

#include <cstdio>
#include <string>
#include <vector>

namespace look = skylanders::setting_look;

static int failures = 0;
static void Check(bool ok, const char* what) {
  if (ok) return;
  std::printf("FAILED: %s\n", what);
  ++failures;
}

int main() {
  // Names, beginnings and rows without a setting.
  Check(look::LookOf("resolution_scale", "").heading == look::kPicture, "a setting by its name");
  Check(look::LookOf("resolution", "").heading == look::kWindow, "not by a part of it");
  Check(look::LookOf("skip_talks", "").symbol == std::string(look::kSkip), "skip_* by its beginning");
  Check(look::LookOf("free_camera_mouse", "").symbol == std::string(look::kMouse), "the exact name before the beginning");
  Check(look::LookOf("", "Quit the game").heading == look::kHelp, "a row without a setting by its English name");
  Check(look::LookOf("something_new", "").symbol == std::string(look::kDot), "an unknown one gets the dot");

  // Every symbol is made of strokes inside its field.
  for (const char* symbol :
       {look::kSliders, look::kScreenShape, look::kCube, look::kStar, look::kHills, look::kGrid, look::kSteps, look::kSun,
        look::kCorners, look::kGauge, look::kChip, look::kGlobe, look::kSkip, look::kSpeech, look::kPeople, look::kPerson,
        look::kSpeaker, look::kClock, look::kRing, look::kCards, look::kSwap, look::kWheelShape, look::kPad, look::kKeys,
        look::kMouse, look::kCamera, look::kHeart, look::kCoin, look::kBolt, look::kCup, look::kPaper, look::kFolder,
        look::kPower, look::kEye, look::kUpdate, look::kNote, look::kDot}) {
    int strokes = 0, parts = 1;
    bool inside = true;
    for (const char* c = symbol; *c; ++c) parts += *c == '|';
    const auto in = [](float v) { return v >= 0.0f && v <= 24.0f; };
    look::Strokes(
        symbol,
        [&](const float* xy, int points) {
          ++strokes;
          for (int i = 0; i < 2 * points; ++i) inside = inside && in(xy[i]);
        },
        [&](float x, float y, float r, bool) {
          ++strokes;
          inside = inside && in(x - r) && in(x + r) && in(y - r) && in(y + r);
        });
    Check(strokes == parts, symbol);
    Check(inside, symbol);
  }

  // Rows come together under their headings; one without a heading stays behind the row before it.
  std::vector<std::string> rows = {"language", "extra_players", "unknown", "game_volume", "skip_intro", "show_fps"};
  look::Arrange(rows, [](const std::string& r) { return look::LookOf(r, "").heading; });
  Check(rows == std::vector<std::string>{"language", "skip_intro", "extra_players", "unknown", "game_volume", "show_fps"},
        "arranged");
  const auto of = [&](size_t i) { return look::LookOf(rows[i], ""); };
  std::string heads;
  for (size_t i = 0; i < rows.size(); ++i) {
    const auto h = look::HeadingAbove(i, rows.size(), of);
    heads += h ? std::string(look::kHeadings[h].en) + ";" : "-;";
  }
  Check(heads == "Playing;-;More players;-;Sound;On the screen;", heads.c_str());
  const auto same = [](size_t) { return look::LookOf("vsync", ""); };
  Check(look::HeadingAbove(0, 2, same) == look::kNoHeading, "one heading only: none shown");

  // A list with headings: 5 rows of 10, two of them 15 with their heading.
  const std::vector<float> heights = {15, 10, 10, 15, 10};
  Check(look::RowsFitting(heights, 0, 35) == 3 && look::RowsFitting(heights, 0, 34) == 2, "rows that fit");
  Check(look::RowsFitting(heights, 3, 100) == 2 && look::RowsFitting(heights, 0, 5) == 1, "to the end, and never none");
  Check(look::FirstShowing(heights, 4, 35) == 2 && look::FirstShowing(heights, 4, 34) == 3, "the first row that shows the last");
  Check(look::FirstShowing(heights, 1, 100) == 0 && look::FirstShowing({}, 3, 10) == 0, "the top, and an empty list");

  std::printf(failures ? "%d failed\n" : "setting_look: all good\n", failures);
  return failures ? 1 : 0;
}
