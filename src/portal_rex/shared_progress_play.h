#pragma once
// "Shared progress" (portal_shared_progress, off by default) in a running game: all versions of a Skylander have the same
// level, gold and upgrades. What is shared and how is portal/shared_progress.h, the files are portal/shared_files.h.
//
// A figure file gets the others' progress as it goes on the portal (PlaceFigureFromFile), nothing else is ever changed; one
// only lifted in a level and put back stays as it is. A
// real toy on a real portal never comes this way, and neither does a co-op guest's figure. In a Soul Gem or Nuzlocke run and
// while another game runs on the same figures it pauses; what the figures gained by then counts afterwards.

#include <filesystem>
#include <optional>
#include <vector>

#include <rex/cvar.h>

#include "portal/portal_device.h"
#include "portal_rex/settings_menu.h"

REXCVAR_DECLARE(bool, portal_shared_progress);

namespace skylanders {

// Once, as soon as portal_figures_dir is known. Whatever the setting says: the other games have to know that this one runs.
void StartSharedProgress();

// The setting is on and no run pauses it.
bool SharedProgressOn();

// Right before `file` goes on the portal. `in_use`: the portal's files (SoftwarePortal::FilesInUse). When the file was
// changed, its new bytes: those go on the portal, as the ones read before would be saved over them.
std::optional<portal::FigureData> ShareBeforePlacing(const std::filesystem::path& file,
                                                     std::vector<std::filesystem::path> in_use);
// Tells the player that shared_progress.txt is damaged and nothing is shared. False: no message can be shown yet. Defined
// with the portal menu's messages.
bool TellSharedNotesDamaged();

// A figure was restored from a backup: it keeps what the backup had until the player takes it back in, in its list of backups.
enum class RestoredFigure {
  kNotShared,    // nothing to tell: it isn't a figure that shares, or the setting is off and nothing was shared here yet
  kKeepsItsOwn,
  kWouldKeepItsOwn,  // the setting is off now: it keeps its own once that is on again
  kNotKept,      // that couldn't be noted: it gets the shared progress again
};
RestoredFigure KeepRestoredFigure(const std::filesystem::path& file);
// The setting is on and the figure is left out after a restore.
bool FigureLeftOut(const std::filesystem::path& file);
bool TakeFigureBack(const std::filesystem::path& file);
// The setting is on and the figure's Skylander shares: what this figure has can be made the progress of all versions, also
// where it is less (portal::ShareOnlyThis).
bool FigureCanLead(const std::filesystem::path& file);
bool LeadSharedProgress(const std::filesystem::path& file);

// The F4 > Portal row, the same in every game.
Setting SharedProgressSetting();

}  // namespace skylanders
