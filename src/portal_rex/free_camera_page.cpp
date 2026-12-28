// The F4 > Camera page of the shared free camera: the settings most worth changing; the rest are in the settings file.

#include "portal_rex/free_camera_page.h"

#include <cstdio>
#include <initializer_list>
#include <string>
#include <utility>
#include <vector>

namespace skylanders::free_camera {

SettingsPage CameraPage(bool can_strafe) {
  SettingsPage page{"Camera", "Kamera", {}};
  auto add = [&page](const char* cvar, const char* en, const char* de, const char* help_en, const char* help_de,
                     std::vector<SettingOption> options = {}) {
    Setting setting{cvar, en, de, help_en, help_de, std::move(options)};
    if (std::string(cvar) != "free_camera") setting.enabled_by = "free_camera";
    page.settings.push_back(std::move(setting));
  };
  auto numbers = [](std::initializer_list<double> values, const char* unit) {
    std::vector<SettingOption> options;
    for (const double v : values) {
      char value[32];
      std::snprintf(value, sizeof(value), "%g", v);
      const std::string label = std::string(value) + unit;
      options.push_back({value, label, label});
    }
    return options;
  };
  add("free_camera", "Free camera (experimental)", "Freie Kamera (experimentell)",
      "More cameras besides the game's own: pick one below. When the game shows something itself, it takes its camera "
      "back. This is new and only tried in the first levels: if the camera gets stuck, switch it off here, and please "
      "report where.",
      "Weitere Kameras neben der des Spiels: unten zu w\xC3\xA4hlen. Wenn das Spiel selbst etwas zeigt, nimmt es seine "
      "Kamera zur\xC3\xBC" "ck. Das ist neu und nur in den ersten Leveln ausprobiert: Wenn die Kamera h\xC3\xA4ngt, schalte "
      "sie hier aus und melde bitte, wo.");
  {
    std::string en = "Third person: behind your Skylander, turning with it.\nTurned: you turn it with the right stick (or "
                     "the right mouse button), and it keeps its direction while you walk.";
    std::string de = "Verfolger: hinter deinem Skylander, dreht sich mit ihm.\nGedreht: du drehst sie mit dem rechten "
                     "Stick (oder der rechten Maustaste), und sie beh\xC3\xA4lt ihre Richtung, w\xC3\xA4hrend du "
                     "l\xC3\xA4" "ufst.";
    std::vector<SettingOption> modes{{"0", "The game's", "Die des Spiels"},
                                     {"1", "Third person", "Verfolger"},
                                     {"2", "Turned", "Gedreht"}};
    if (can_strafe) {
      en += "\nThird person strafing: the left stick moves your Skylander without turning it, the right stick turns it.";
      de += "\nVerfolger seitw\xC3\xA4rts: der linke Stick bewegt deinen Skylander, ohne ihn zu drehen, der rechte dreht ihn.";
      modes.push_back({"3", "Third person strafing", "Verfolger seitw\xC3\xA4rts"});
    }
    add("free_camera_mode", "Camera", "Kamera", en.c_str(), de.c_str(), std::move(modes));
  }
  {
    std::vector<SettingOption> fov{{"0", "Original", "Original"}};
    for (auto& o : numbers({60, 70, 80, 90, 100, 110, 120, 130}, "\xC2\xB0")) fov.push_back(o);
    add("free_camera_fov", "Field of view", "Sichtfeld",
        "How much you see at once with the added cameras. Higher shows more to the sides. The game's own camera stays "
        "as it is.",
        "Wie viel du mit den zus\xC3\xA4tzlichen Kameras auf einmal siehst. H\xC3\xB6her zeigt an den Seiten mehr. Die "
        "Kamera des Spiels bleibt, wie sie ist.",
        std::move(fov));
  }
  add("free_camera_speed", "Turning speed", "Drehgeschwindigkeit", "How fast the right stick turns the camera.",
      "Wie schnell der rechte Stick die Kamera dreht.", numbers({0.5, 0.75, 1, 1.25, 1.5, 2}, "x"));
  add("free_camera_invert_x", "Invert left / right", "Links / rechts umkehren",
      "Right on the right stick (or the mouse) turns the camera the other way.",
      "Rechts am rechten Stick (oder der Maus) dreht die Kamera andersherum.");
  add("free_camera_invert_y", "Invert up / down", "Oben / unten umkehren",
      "Up on the right stick (or the mouse) turns the camera the other way.",
      "Oben am rechten Stick (oder der Maus) dreht die Kamera andersherum.");
  add("free_camera_mouse", "Mouse look", "Mit der Maus umsehen",
      "Hold the right mouse button and move the mouse to turn the camera.",
      "Mit gehaltener rechter Maustaste dreht die Maus die Kamera.");
  add("free_camera_chase_distance", "Third person: distance", "Verfolgerkamera: Abstand",
      "How far the third-person camera stays behind your Skylander.",
      "Wie weit die Verfolgerkamera hinter deinem Skylander bleibt.", numbers({6, 8, 10, 12, 15, 20}, ""));
  add("free_camera_chase_elevation", "Third person: camera angle", "Verfolgerkamera: Winkel",
      "How far the third-person camera looks down at your Skylander, in degrees.",
      "Wie steil die Verfolgerkamera auf deinen Skylander herabblickt, in Grad.",
      numbers({0, 10, 15, 20, 25, 30, 40}, "\xC2\xB0"));
  return page;
}

}  // namespace skylanders::free_camera
