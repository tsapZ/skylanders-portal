#pragma once
// "Shared progress" (portal_shared_progress, off by default) in a running game: all versions of a Skylander have the same
// level, gold and upgrades. What is shared and how is portal/shared_progress.h, the files are portal/shared_files.h.
//
// A figure file gets the others' progress as it goes on the portal (PlaceFigureFromFile), nothing else is ever changed. A
// real toy on a real portal never comes this way, and neither does a co-op guest's figure. In a Soul Gem or Nuzlocke run and
// while another game runs on the same figures it pauses; what the figures gained by then counts afterwards.

#include <filesystem>
#include <functional>
#include <vector>

#include <rex/cvar.h>

#include "portal_rex/settings_menu.h"

REXCVAR_DECLARE(bool, portal_shared_progress);

namespace skylanders {

// Once, as soon as portal_figures_dir is known. Whatever the setting says: the other games have to know that this one runs.
void StartSharedProgress();

// The setting is on and no run pauses it.
bool SharedProgressOn();

// Right before `file` is read for the portal. `in_use`: the portal's files (SoftwarePortal::FilesInUse); `before_change`
// makes the usual backup. True when the file was changed.
bool ShareBeforePlacing(const std::filesystem::path& file, std::vector<std::filesystem::path> in_use,
                        std::function<void(const std::filesystem::path&)> before_change);

// A figure was restored from a backup: it keeps what the backup had until the player takes it back in, in its list of backups.
// True when that is worth telling them: the setting is on and it is a figure that shares.
bool KeepRestoredFigure(const std::filesystem::path& file);
// The setting is on and the figure is left out after a restore.
bool FigureLeftOut(const std::filesystem::path& file);
bool TakeFigureBack(const std::filesystem::path& file);

// The F4 > Portal row, the same in every game.
Setting SharedProgressSetting();

}  // namespace skylanders
