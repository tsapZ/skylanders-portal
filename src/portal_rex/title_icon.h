#pragma once

// The game's window takes the game's 360 icon from the player's own exe (title_icon.cpp, Core of Light #211).

namespace rex {
class Runtime;
namespace ui {
class WindowedAppContext;
}  // namespace ui
}  // namespace rex

namespace skylanders {

// Once the game's module is loaded, its title image (the XDBF title icon, a PNG) becomes the icon of the game's
// window: title bar, taskbar, Alt+Tab. RegisterAchievementsMenu starts it, the one call every game makes with the
// runtime and the app context, so no game needs a change of its own. Once per process.
void StartTitleIcon(rex::Runtime* runtime, rex::ui::WindowedAppContext* app_context);

// At shutdown, on the UI thread, while the app context still exists (ShutdownAchievementsMenu): nothing is posted to
// the UI thread after this returns, and a try already posted does nothing.
void StopTitleIcon();

}  // namespace skylanders
