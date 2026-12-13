#pragma once

#include <filesystem>
#include <string_view>

namespace skylanders {

// One copy of the game per data folder (portal/one_copy.h), from UseSharedDataFolder once the folder is settled. A
// second copy brings the first one's window to the front and ends here, before it has opened a log, a save or the
// portal. A first copy that ends meanwhile (one still closing when the game is started again) lets it run instead;
// if neither happens within 30 s (Linux: 10 s, no window to look for), it says so in a message box and ends. Left
// alone: the launcher's helper runs (the settings pages, the picture and title music exports), which may run beside
// an open game. The copy F4's "Restart game" starts (--restart_wait_pid) waits for the old game to end first, as
// long as WaitForRestartedInstance would, and runs after that in any case, taking the folder once it is free.
void KeepOneCopy(const std::filesystem::path& data_folder, std::string_view game);

}  // namespace skylanders
