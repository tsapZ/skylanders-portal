// The picture presets (portal/picture_preset.h): what they set, and the name the menu shows for the settings in the file.
#include "portal/picture_preset.h"

#include <cstdio>
#include <string>

using skylanders::Picture;
using skylanders::PresetOfPicture;

static int failures = 0;
static void Check(bool ok, const char* what) {
  if (ok) return;
  std::printf("FAILED: %s\n", what);
  ++failures;
}

int main() {
  for (const char* small : {"960x544", "1024x576"}) {
    // Every preset is recognised from its own settings, also at 30 FPS.
    for (const char* name : {"fastest", "performance", "fullhd", "quality", "best"}) {
      const Picture p = skylanders::PictureOfPreset(name, small);
      Check(PresetOfPicture(p, "60", small) == name, name);
      Check(PresetOfPicture(p, "30", small) == name, name);
      Check(skylanders::SettingsOfPreset(name, small).size() == 3, "scale, sharpening and scene size");
    }
    const Picture console = skylanders::PictureOfPreset("console", small);
    Check(PresetOfPicture(console, "30", small) == "console", "as on the console, with its 30 FPS");
    Check(PresetOfPicture(console, "60", small).empty(), "its picture at 60 FPS is nobody's preset");

    // The old default of a new setup at 1x: not Performance, and nothing else either.
    Check(PresetOfPicture({"1", "fsr", "1280x720"}, "60", small).empty(), "1x with the 720p scene is Custom");
    // Performance is the console's scene size.
    Check(PresetOfPicture({"1", "fsr", ""}, "60", small) == "performance", "1x at the console's size is Performance");
    // A new setup at 2x (no scene_size in the file: the games start with 1280x720).
    Check(PresetOfPicture({"2", "fsr", "1280x720"}, "60", small) == "quality", "2x is Quality");
    Check(PresetOfPicture({"2", "fsr", small}, "60", small) == "fullhd", "2x with the small scene is Full HD");
    // One setting changed by hand.
    Check(PresetOfPicture({"2", "fsr", ""}, "60", small).empty(), "2x at the console's size is Custom");
    Check(PresetOfPicture({"2", "cas", "1280x720"}, "60", small).empty(), "Quality with other sharpening is Custom");
    Check(PresetOfPicture({"4", "fsr", "1280x720"}, "60", small).empty(), "4x is Custom");
    Check(PresetOfPicture({"1", "fsr", small}, "60", small).empty(), "the small scene with sharpening is Custom");
  }
  // Another game's small scene isn't this game's Fastest or Full HD.
  Check(PresetOfPicture({"2", "fsr", "960x544"}, "60", "1024x576").empty(), "another small scene at 2x is Custom");
  Check(PresetOfPicture({"1", "bilinear", "960x544"}, "60", "1024x576").empty(), "another small scene is Custom");
  Check(skylanders::SettingsOfPreset("", "960x544").empty() && skylanders::SettingsOfPreset("ultra", "960x544").empty(),
        "no settings for an unknown name");

  std::printf(failures ? "%d failed\n" : "picture_preset: all good\n", failures);
  return failures ? 1 : 0;
}
