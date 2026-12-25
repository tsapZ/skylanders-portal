// A co-op guest's own figures as the portal menu's library takes them (network_figures.h has the list and what the
// figures hold): the plain part, for the unit tests. The menu builds the guest's tabs from this in place of the figure
// folder, so it has the same elements, versions and details as the host's.

#pragma once

#include <cstdint>
#include <optional>
#include <vector>

#include "portal/figure_catalog.h"
#include "portal/figure_stats.h"
#include "portal/network_figures.h"

namespace skylanders::portal {

struct GuestLibraryFigure {
  NetworkGuestFigure figure;           // the list's entry: a pick names its place there
  const SkylanderInfo* sky = nullptr;  // the catalog's entry; a chase figure's where the file is named like one
  // How many of the same `sky` come before it in the list. Each file is a figure of its own with its own progress, so
  // the second Spyro is a version beside the first and never stands behind it.
  uint32_t copy = 0;
};

// The listed figures the catalog knows, in the list's order. An unknown type is left out.
std::vector<GuestLibraryFigure> GuestLibraryOf(const std::vector<NetworkGuestFigure>& list);

// When the figure was last played, in minutes that only count for the order; 0 without a date (or without its data).
// The guest's files have no time here, and the cards show the one played last.
int64_t PlayedOrder(const std::optional<FigureStats>& stats);

}  // namespace skylanders::portal
