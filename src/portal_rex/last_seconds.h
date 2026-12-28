#pragma once

// The last 20 seconds of the game as small pictures, two a second, for a problem report (last_seconds.cpp; the setting
// report_last_seconds): a fault is often over when its report is written. Kept in memory only, written into a file only by a report.
// Nobody waits for the graphics card: the SDK scales and copies on the card, and a thread of its own fetches the copy a moment later.
// While one of our menus is open no pictures are taken, so opening the menu to report doesn't push the moment out.

#include <vector>

#include "portal/picture_ring.h"

namespace skylanders {

// UI thread, once the game has its window (RegisterProblemNote).
void StartLastSeconds();
// Before the picture's owner goes. UI thread.
void ShutdownLastSeconds();

// Whether this SDK can do it; without it there is no setting.
bool CanKeepLastSeconds();

// What is there now, the oldest first; empty with the setting off. Any thread.
std::vector<portal::PictureRing::Picture> LastSeconds();

}  // namespace skylanders
