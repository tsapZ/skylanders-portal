#pragma once

// "Problem melden" in the game's settings menu (problem_note.cpp; the owner's wish, 2026-10-23:
// note what went wrong right where it happened). The game's picture as it is that moment, a kind
// of problem picked with the controller (Grafik, Ton, Steuerung, Portal, Absturz, Spielstand,
// Sonstiges) and a few words typed on the keyboard if there is one go into the game's logs folder,
// problem-<date>.txt and .png, with the game, how long it ran, the figures on the portal, the place
// and the settings that matter for the picture; the log gets a line at that moment. The Core of
// Light launcher's Problem melden takes the newest of them along. The report goes on the desktop as one ZIP
// (portal/report_zip.h): the text (problem_report.h), the picture, up to three pictures kept with F12 before, and the last seconds
// before each (last_seconds.h). Every note also finds out whether the picture is only old data on the graphics card
// (picture_check.h).

#include <chrono>
#include <string>

namespace rex::ui {
class ImGuiDrawer;
class WindowedAppContext;
}  // namespace rex::ui

namespace skylanders {

// Call from ReXApp::OnCreateDialogs (RegisterSettingsMenu does).
void RegisterProblemNote(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context);

// Opens the dialog (UI thread); the settings menu's "Problem melden" row does.
void OpenProblemNote();

// The quick note (F12, bind_quick_problem_note; UI thread): the picture, the place and the
// settings saved at once as a note of the kind "Picture or graphics", without the dialog and without
// stopping the game, for a player who sees something while moving (Core of Light #76,
// imafuturecorpse). Nothing over an open menu; one note per key press (held keys repeat).
void QuickProblemNote();

// The quick note's key as set (bind_quick_problem_note's first key, "F12" by default), for texts.
std::string QuickProblemNoteKey();

// A setting's value for the log: "<own>" for the player's own words, folders and files.
std::string SettingForLog(const std::string& name, const std::string& value);
void ShutdownProblemNote();

// The game closes: waits until a report and its pictures are written, at most `limit`. A report still waiting for something goes
// without it. True when there was nothing left. Any thread.
bool FinishProblemPictures(std::chrono::milliseconds limit);

}  // namespace skylanders
