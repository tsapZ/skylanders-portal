// The end of the game. Its window's close ends in the SDK's hard exit (ReXApp::OnClosing), which reaches no OnShutdown, so
// what has to be finished is finished before it.
#pragma once

namespace skylanders {

// Every game's OnWindowCloseRequested calls this, on the way of every ordinary end: the window's X, Alt+F4, F4's rows
// that quit and restart the game, the script command `close`, a polite end by another program or the system. A toy being written
// gets that save area whole, the game writes the gold and experience it still keeps for a figure, the real portal's lights go
// off, and the health of "No healing" is kept. Once, whoever calls it first; at most 8.5 seconds (`hurry`: 4.5), about one
// when the game had something left to write, and a few milliseconds with nothing to do. Any thread. `why` is for the log.
void FinishBeforeClosing(const char* why, bool hurry = false);

// Windows shutting down or the user signing out closes no window, the program is just ended: does the same then. From
// InstallPortal, once.
void WatchForWindowsShutdown();

}  // namespace skylanders
