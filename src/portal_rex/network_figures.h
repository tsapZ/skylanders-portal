// A co-op guest's own figure on the host's game (portal/network_figures.h has the block and the
// plain logic). The co-op add-on writes the guest's figure into "Local\SkylandersNetworkFigures";
// a thread here puts it on the software portal's first free slot (no source file: nothing is saved
// on the host) and takes it off when the add-on says so. The game's writes into it go back to the
// add-on from the software portal's write callback. Without the add-on the block isn't there and
// nothing happens; only Windows for now, like the network pad.

#pragma once

#include "portal/portal_device.h"

namespace skylanders {

// Starts the thread that watches for the add-on's block (once; nothing when coop_network_figures is
// off or on other systems).
void StartNetworkFigures();

// From the software portal's write callback, for a figure that has no source file: if it is the
// co-op guest's figure, the write goes back to the add-on. Any thread.
void NoteNetworkFigureWrite(const portal::FigureData& data);

}  // namespace skylanders
