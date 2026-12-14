// A co-op guest's own figure on the host's game (portal/network_figures.h has the block and the
// plain logic). The co-op add-on writes the guest's figure into "Local\SkylandersNetworkFigures";
// a thread here puts it on the software portal's first free slot (no source file: nothing is saved
// on the host) and takes it off when the add-on says so. The game's writes into it go back to the
// add-on from the software portal's write callback. Without the add-on the block isn't there and
// nothing happens; only Windows for now, like the network pad.

#pragma once

#include <cstdint>
#include <vector>

#include "portal/network_figures.h"
#include "portal/portal_device.h"

namespace skylanders {

// Starts the thread that watches for the add-on's block (once; nothing when coop_network_figures is
// off or on other systems).
void StartNetworkFigures();

// From the software portal's write callback, for a figure that has no source file: if it is the
// co-op guest's figure, the write goes back to the add-on. Any thread.
void NoteNetworkFigureWrite(const portal::FigureData& data);

// The guest's own figures for the guest's portal menu (none without the add-on or a list). Any thread.
std::vector<portal::NetworkGuestFigure> NetworkGuestFigures();
// The list index of the guest's figure on the portal, if it came from a pick; -1 otherwise. Any thread.
int32_t NetworkGuestFigureOn();
// The guest's pick from that list in the menu of `user`: the add-on asks the guest for that figure, and it goes
// on for `user`, on one of `slots` if free. UI thread.
void PickNetworkFigure(uint32_t user, int32_t index, const std::vector<int>& slots);

}  // namespace skylanders
