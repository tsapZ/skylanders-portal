#pragma once

// The achievements, as the games show them: an Xbox 360-style pop-up when one unlocks (bottom
// middle, the round icon opening into a bar with "Achievement unlocked" and "20G - name", no
// sound) and a list of every achievement in the menus' style, steered with a controller or the
// keyboard. Both replace the SDK's built-in ones (ReXApp::CreateAchievementNotificationDialog,
// CreateAchievementsOverlay).

#include <filesystem>
#include <functional>
#include <memory>

#include "portal_rex/settings_menu.h"

namespace rex {
class Runtime;
}  // namespace rex
namespace rex::system {
class AchievementManager;
}  // namespace rex::system
namespace rex::ui {
class AchievementNotificationDialog;
class ImGuiDrawer;
class ImmediateDrawer;
class WindowedAppContext;
}  // namespace rex::ui

namespace skylanders {

// For ReXApp::CreateAchievementNotificationDialog.
std::unique_ptr<rex::ui::AchievementNotificationDialog> CreateAchievementToast(
    rex::ui::ImGuiDrawer* drawer, rex::ui::ImmediateDrawer* immediate_drawer,
    rex::Runtime* runtime);

// The list. Call once the runtime exists (ReXApp::OnPostSetup); `manager` is asked each time the
// list opens (the app's achievements(), which needs the kernel).
void RegisterAchievementsMenu(rex::ui::ImGuiDrawer* drawer,
                              rex::ui::ImmediateDrawer* immediate_drawer,
                              rex::ui::WindowedAppContext* app_context, rex::Runtime* runtime,
                              std::function<rex::system::AchievementManager*()> manager);

// Opens the list, or closes it when it is open. From ReXApp::CreateAchievementsOverlay (F7, return
// nullptr there) and the settings menu's "Achievements" row. UI thread only.
void ToggleAchievementsMenu();

// Closes the list and frees its icons; call from ReXApp::OnShutdown.
void ShutdownAchievementsMenu();

// The achievements for the Core of Light launcher, which shows each profile's progress without a
// game running: in `dir` (the game's picture folder, SharedPicturesDir) achievements.txt and the
// title's own pictures, ach-<image id>.png (the PNG files of its XDBF as they are). The first line
// is "title<TAB><title id in hex>", then one line per achievement: id, gamerscore, picture file,
// name, the text once unlocked, the text before. On a background thread once the game's list is
// there (RegisterAchievementsMenu); StartFigurePictureCache starts it.
void StartAchievementCache(std::filesystem::path dir);

// The settings menu row that opens the list (for a page of the game's settings menu), so the
// achievements can be seen with a controller too.
Setting AchievementsSetting();

// A row of a game's Extras page that makes the game easier (a bool cvar, or one with options whose
// first is off): while any such row is on, achievements don't unlock
// (AchievementManager::SetUnlocksHeld), so an unlocked one still means it was earned (the owner's
// wish, 2026-10-31). Its help text gets a line saying so.
Setting CheatSetting(Setting setting);
// Whether a figure from Core of Light's figure editor (portal/edited_figures.h) stands on the software portal: it counts as a
// cheat that is on, whatever show_cheats says.
void SetEditedFigureOnPortal(bool there);

// The same row in every game's Extras page: cheat_full_gold (portal_rex.cpp FillGold), a Skylander
// put on from a figure file comes with full gold.
Setting FullGoldCheatSetting();

// Rows for the games with a hook where a Skylander earns gold or XP: off, x2, x3, x5, x10. The
// hooks scale the amount by CheatGoldMultiplier() / CheatXpMultiplier() (1 while off or while
// show_cheats is off).
Setting GoldMultiplierCheatSetting();
Setting XpMultiplierCheatSetting();
int CheatGoldMultiplier();
int CheatXpMultiplier();

// The same for the Gearbits of SuperChargers and Imaginators (a pickup's value, before it goes into the save's count).
// Always 1 in a Soul Gem or Nuzlocke run (run::Active), whatever the row says.
Setting GearbitMultiplierCheatSetting();
int CheatGearbitMultiplier();

// The Extras page's first row: show_cheats. Off, every CheatSetting row is left off the page (from
// the menu's next opening; greyed right away) and switched off, so achievements unlock again.
Setting ShowCheatsSetting();

// The Extras page's row after it: cheats_pause_achievements, on by default (the owner's choice, 2026-11-03: while a
// cheat is on, achievements don't unlock). Off, they unlock with cheats on too (Core of Light Discussion #79: they are
// only local; the owner 2026-11-30 kept the default and wanted the option). Behind show_cheats like the cheats.
Setting CheatsPauseAchievementsSetting();

}  // namespace skylanders
