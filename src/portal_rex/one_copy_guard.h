#pragma once

#include <filesystem>
#include <string_view>

namespace skylanders {

// One copy of the game per data folder (portal/one_copy.h), from UseSharedDataFolder once the folder is settled. A
// second copy brings the first one's window to the front and ends here, before it has opened a log, a save or the
// portal; if that window doesn't show within 5 s (a copy that hangs on its way out), it says so in a message box
// first. Left alone: the launcher's helper runs (the settings pages, the picture and title music exports), which
// may run beside an open game. The copy F4's "Restart game" starts (--restart_wait_pid) waits for the old game to
// end first, as long as WaitForRestartedInstance would, and runs after that in any case.
void KeepOneCopy(const std::filesystem::path& data_folder, std::string_view game);

}  // namespace skylanders
