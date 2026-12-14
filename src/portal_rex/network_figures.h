// A co-op guest's own figure on the host's game (portal/network_figures.h has the block and the
// plain logic). One block per guest slot (portal/network_pad_block.h's slots, plan step 5 of SkylandersCoop
// docs/multi-guest-plan.md): slot 0's "Local\SkylandersNetworkFigures", then ...Figures2 and ...Figures3. The co-op
// add-on of each guest writes that guest's figure into its block;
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

// From the software portal's write callback, for a figure that has no source file on portal slot `slot`: if it is a
// co-op guest's figure, the write goes back to that guest's add-on. Any thread.
void NoteNetworkFigureWrite(int slot, const portal::FigureData& data);

// Guest slot `guest`'s own figures for that guest's portal menu (none without the add-on or a list). Any thread.
std::vector<portal::NetworkGuestFigure> NetworkGuestFigures(int guest);
// The list index of guest `guest`'s figure on the portal, if it came from a pick; -1 otherwise. Any thread.
int32_t NetworkGuestFigureOn(int guest);
// Guest `guest`'s pick from that list in the menu of `user`: the add-on asks the guest for that figure, and it goes
// on for `user`, on one of `slots` if free. The figure is looked up in the list as it is now (its type, variant
// and file name; the add-on gets a new list when the guest joins again). UI thread.
void PickNetworkFigure(int guest, uint32_t user, const portal::NetworkGuestFigure& figure,
                       const std::vector<int>& slots);

// The guest slot whose figure this is as it is on now (the same tag), -1 for none. The guest whose figure went on
// portal slot `portal_slot` first: two guests may play copies of one figure. Any thread.
int NetworkGuestFigureSlot(int portal_slot, const portal::FigureData& data);
// Any guest's figure as it is on now. Any thread.
bool IsNetworkGuestFigure(const portal::FigureData& data);
// A figure the add-on put on that is no longer the guest's (it took it off, the guest left): one the portal menu
// held meanwhile does not go back on, it has no file and nobody gets its progress. Any thread.
bool IsGoneNetworkFigure(const portal::FigureData& data);
// The portal menu lifted guest `guest`'s figure and puts another one on: it is off. The add-on hears so too, unless
// another of that guest's own figures was picked and comes instead. UI thread.
void NetworkGuestFigureStaysOff(int guest, bool another_comes);

}  // namespace skylanders
