#pragma once

// Which figures somebody gave a level, gold or upgrades in Core of Light's figure editor: a line per figure in
// edited_figures.txt beside the figure files. A game treats such a figure on the portal like a cheat that is on, so no
// achievement unlocks meanwhile (the setting "No achievements with cheats"). Kept by the toy's own number, so a renamed or
// copied file stays the same figure. Hat and nickname alone don't count.

#include <filesystem>
#include <set>
#include <string>

#include "portal/figure_edit.h"
#include "portal/portal_device.h"

namespace skylanders::portal {

// Whether the edit changes what a player otherwise has to play for.
bool EditsProgress(const FigureEdit& before, const FigureEdit& after);

// The figure's line; "" for one without a header.
std::string EditedFigureKey(const FigureData& data);
std::set<std::string> ReadEditedFigures(const std::filesystem::path& figures_dir);
// Puts the figure on the list or takes it off. False when the list couldn't be written.
bool SetFigureEdited(const std::filesystem::path& figures_dir, const FigureData& data, bool edited);

}  // namespace skylanders::portal
