#pragma once

#include <cstdint>
#include <filesystem>
#include <functional>
#include <vector>
#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>

#include <rex/cvar.h>

#include "portal/figure_catalog.h"  // for portal::SkylanderInfo
#include "portal/figure_file.h"     // for portal::SaveFailure
#include "portal/hybrid/toy_gate.h"  // for portal::RealToy
#include "portal/trap_villain.h"   // for portal::TrapVillain
#include "portal/usb/usb_portal.h"  // for portal::FigureData

namespace rex::ui {
class ImGuiDrawer;
}  // namespace rex::ui

namespace skylanders::portal {
class SoftwarePortal;
class UsbPortal;
}  // namespace skylanders::portal

// So other translation units (the overlay) can read the folder the figure picker searches.
REXCVAR_DECLARE(std::string, portal_figures_dir);

// So the overlay can distinguish "portal_mode is usb but no device was found" from "portal_mode
// isn't usb at all" -- both show GetUsbPortal() == nullptr, and those need different messages.
REXCVAR_DECLARE(std::string, portal_mode);

namespace skylanders {

// Creates the portal selected by the `portal_mode` cvar and routes the game's portal reads and
// writes to it. With no portal (mode `none` or an unknown value) the game keeps its own path and
// shows "Can't find the Portal of Power". The portal lives for the whole process, because game
// threads may still call into it while the app shuts down.
//
// If the `portal_figures_dir` cvar is empty, it is set to `default_figures_dir` (which is created
// if it doesn't exist yet) so the overlay has somewhere to look without the user passing a flag.
void InstallPortal(const std::filesystem::path& default_figures_dir);

// For a game's OnConfigurePaths: its user data in the one data folder of every game
// (portal/data_folder.h), <data folder>\<game> ("Spyro's Adventure", ...), unless --user_data_root
// names a folder. The first time, the game's old folder in Documents (what `user_data_root` holds on
// the way in, Documents\ssarecomp) is copied there and keeps a note; if that fails the old folder
// stays in use. The shader cache goes along unless --cache_root names one. Logging starts after
// OnConfigurePaths: SharedFiguresDir logs what this did. Then the folder is claimed for this copy of
// the game: a second copy on the same folder brings the first to the front and ends here
// (one_copy_guard.h).
void UseSharedDataFolder(std::filesystem::path& user_data_root, std::filesystem::path& cache_root,
                         std::string_view game);
// The same for a title update's own exe (xex/title_update.h, 2026-12-14): <data folder>\<game> is its own folder
// ("Imaginators Update"), as a save the update changed doesn't load without it (the update says so itself). The
// first time, the game's own folder <data folder>\<copy_from> is copied in; that one stays in use and gets no note.
// With --user_data_root (Core of Light's profiles, portable data, a moved Documents) the update's folder is the one
// beside it, "<that folder> Update", filled from it the same way.
void UseSharedDataFolder(std::filesystem::path& user_data_root, std::filesystem::path& cache_root,
                         std::string_view game, std::string_view copy_from);
// Why the data folder can't be used (a title update's folder whose first copy failed), as a message for the player;
// empty when all is right. The game shows it and stops.
const std::string& DataFolderProblem();
// The user data folder UseSharedDataFolder settled on (--user_data_root's if given); empty before
// it ran, or when the launcher only asked for the settings pages. The mods folder is in it.
const std::filesystem::path& SharedUserDataRoot();

// The figure folder every game shares, as the real figures lie next to the portal whichever game
// runs: Figures in the data folder (Documents\Skylanders\Giants -> Documents\Skylanders\Figures),
// or for an old per-game folder "Skylanders\Figures" next to it (portal/data_folder.h SharedBase). A
// run with a copied --user_data_root gets its own one next to the copy, so tests never touch the
// real figures. The first time a game uses it, the files of its old
// per-game folder (<user_data_root>\figures) are copied in, never over a file the shared folder
// already has, and a note is left in the old folder, which then stays as a backup and is no longer
// used. Pass the result to InstallPortal.
std::filesystem::path SharedFiguresDir(const std::filesystem::path& user_data_root);

// Loads the figure at `path` and places it in `slot`; future writes to that slot save back to
// `path`, replacing any earlier file that slot saved to. Returns false, and changes nothing, if
// there is no active software portal or `path` cannot be loaded as a figure.
// `share`: with Shared progress on, the file gets the other versions' progress first; not for a figure put back after it was
// only lifted.
bool PlaceFigureFromFile(int slot, const std::filesystem::path& path, bool share = true);

// The same for several figures (slot, file) that belong together, a Swapper's halves: all are read and made ready first, then
// they go on right after each other. Returns the slots that got theirs.
std::vector<int> PlaceFiguresFromFiles(const std::vector<std::pair<int, std::filesystem::path>>& figures, bool share = true);

// From any thread: whether saving a figure's changes back to `file` worked. The first failure since
// the file last saved fine shows a message with the reason, so a file that can't be written doesn't
// lose progress unnoticed (Core of Light #60, #298). Defined with the portal menu's messages.
void NoteFigureSave(const std::filesystem::path& file, portal::SaveFailure failure);
// From any thread: a second game or another program changed this figure's file while the game had the figure. Both states are kept
// (portal/figure_saver.h); shows where. Defined with the portal menu's messages.
void NoteFigureChangedElsewhere(const std::filesystem::path& file);
// Closing the game: a save a figure's file didn't take gets a last try, and what was saved is on the disk.
void SaveFigureFilesNow();

// The settings menu closed: the portal mode chosen in it takes effect now, once. At every step through its choices the
// real portal was closed and another one started. Nothing to do when the mode is the one that runs. With progress the game hasn't
// written yet for a figure from the menu it takes effect when that is done, 2 seconds later as a rule and 10 at most.
void ApplyPortalMode();
// Whether this figure file's last save failed (then the next one doesn't wait for the file: the game stands meanwhile).
bool FigureSaveFailing(const std::filesystem::path& file);

// From any thread: a real toy was left out in hybrid mode because its backup file is already on the
// portal through the menu (Core of Light #62); shows a message. Defined with the portal menu's
// messages.
void NoteRealToyLeftOut(const std::string& name);
// Says that a toy on the real portal goes without its last save (or has it now, after all).
void NoteRealToySave(const std::string& name, bool saved);

// From any thread: a portal is plugged in with a driver the game can't open (`driver`, named as
// skylanders::portal::UnusablePortalDriver names it); shows how to switch it. False while there
// is no screen to show it on yet. Defined with the portal menu's messages.
bool NotePortalDriverUnusable(const char* driver);

// Removes the figure from `slot`, if any, and forgets what file it was saving to. Returns false if
// there is no active software portal or the slot was already empty.
bool RemoveFigureFromSlot(int slot);

// When the game closes (FinishBeforeClosing, closing.h): a toy being written gets that save area whole (Automatic
// mode, at most 3 seconds, 7 while its blocks still arrive and there is no hurry). Nothing without a real portal.
void FinishRealToySaves(bool hurry);
// And after that: a real USB portal gets every light the game set turned off,
// as a console leaves it, so a Trap Team trap light doesn't stay on in the next game (Core of Light
// #153). Nothing without a real portal.
void TurnRealPortalLightsOff();

// The figure RemoveFigureFromSlot last took off `slot`, with the file it was saving to, so it can
// go back when the game wants that one back (portal_menu.h PlayerSkylanderWantedBack). `order`
// grows with every figure taken off, so the newest of several slots can be told. Any thread.
struct TakenOffFigure {
  int slot = -1;
  uint64_t order = 0;
  std::optional<std::filesystem::path> path;
  portal::FigureData data;
};
std::optional<TakenOffFigure> TakenOffFrom(int slot);

// Creates a new blank figure for `sky` under portal_figures_dir/<game>/<name>.dump (creating the
// game subfolder if needed; an existing file of that name is never overwritten -- a " (2)", " (3)"
// suffix is added instead), then places it into `slot` exactly like PlaceFigureFromFile. Returns
// false, and creates nothing, if there is no active software portal, portal_figures_dir is unset,
// or the folder can't be created. A Spyro's Adventure chase twin starts at level 5 with 2100 gold
// (CreateFigureFile).
bool CreateAndPlaceFigure(int slot, const portal::SkylanderInfo& sky);

// Creates a new blank figure file for `sky` like CreateAndPlaceFigure, without placing it. A Spyro's
// Adventure chase twin's file comes with a first save area instead: level 5 and 2100 gold, as the toy
// (Core of Light #215). Returns its path, or nullopt if portal_figures_dir is unset or the file can't be written.
std::optional<std::filesystem::path> CreateFigureFile(const portal::SkylanderInfo& sky);

// A new Trap Team trap file of the given shape (figure id + variant) holding `villain`, as a real trap looks after
// capturing it, saved as "<villain>.dump" (" (2)" and on when taken) under the "Trap Team" folder. nullopt if
// portal_figures_dir is unset, the villain isn't of this trap's element, or the file can't be written. For the portal
// menu's villain list (Core of Light discussion #79).
std::optional<std::filesystem::path> CreateVillainTrapFile(uint16_t trap_id, uint16_t trap_variant,
                                                           const portal::TrapVillain& villain);

// Like CreateAndPlaceFigure, but a Trap Team trap holding `villain`: the first crystal trap shape
// of the villain's element (CreateVillainTrapFile).
bool CreateAndPlaceVillainTrap(int slot, const portal::TrapVillain& villain);

// The active software portal, for read-only status queries (HasFigure/Figure) from the overlay.
// nullptr if portal_mode is not "software".
portal::SoftwarePortal* GetSoftwarePortal();

// How loud the portal speaker plays on the PC right now, 0..1 (software mode with portal_audio on;
// 0 otherwise), for speaker_overlay.h.
float PortalSpeakerLevel();

// portal_mode "hybrid": the UIDs of the figures standing on the real portal now (each has a copy
// in the emulated portal), and whether an emulated slot holds such a copy. Empty / false in the
// other modes. Any thread.
std::vector<uint32_t> RealPortalUids();
bool IsRealPortalCopy(int slot);
// Whether the toy with this UID stands there but a run's rules keep it from the game. Its file can't be played meanwhile:
// the toy comes in with its own data once it is allowed.
bool RealPortalHoldsBack(uint32_t uid);
// Called on the bridge's thread when a figure from the real portal arrived in an emulated slot,
// e.g. so the portal menu can give it to a player.
void SetRealFigureArrivedHandler(std::function<void(int slot)> handler);
// The rules for the toys on the real portal (RealPortalBridge::Options gate_on and on_toys, both on the bridge's thread),
// and what they say (any thread).
void SetRealToyRules(std::function<bool()> on, std::function<void(const std::vector<portal::RealToy>& toys)> judge);
void AnswerRealToys(const std::vector<portal::ToyVerdict>& verdicts);

// The active USB portal, for read-only status queries (FigurePresent/DetectedIdVariant) from the
// overlay. nullptr if portal_mode is not "usb" or no device was found.
portal::UsbPortal* GetUsbPortal();

// Whether a real portal of any kind (HID, or the Xbox 360 one on WinUSB) is in use right now.
bool RealPortalConnected();

// Best-effort figure data for a real figure in `slot`, assembled passively from whatever the
// game's own portal polling has already read (see UsbPortal::CachedFigureData) -- never an
// active read, cheap enough to call every frame. Returns nullopt if there's no active USB
// portal, no figure in `slot`, or not enough of it has been observed yet.
std::optional<portal::FigureData> ReadRealFigureBlocks(int slot);

// Dumps the real figure in `slot` (see UsbPortal::DumpFigure -- the game briefly sees that slot
// as empty while this runs) and saves it under portal_figures_dir, grouped by game and named
// like CreateAndPlaceFigure's own figures ("<name>.dump", " (2).dump" on collision; an
// unrecognized id/variant falls back to "Unknown id<N> variant<N>" at the folder root). On
// success, `saved_path` (if given) is set to where it was written. Returns false -- with a
// reason in `error`, if given -- if there's no active USB portal, portal_figures_dir is unset,
// the dump itself fails, or the file can't be saved.
bool DumpRealFigureToFile(int slot, std::filesystem::path* saved_path = nullptr,
                          std::string* error = nullptr);

// For a game-specific hook that has the portal speaker audio before the game encodes it (8 kHz
// mono PCM): the software portal then plays these samples, which sound cleaner than decoding the
// encoded stream (G.726 adds noise). Once called, the encoded stream is no longer played in
// software mode; a real USB portal keeps getting the encoded stream either way.
void SubmitSpeakerPcm(std::span<const int16_t> pcm);

// Binds F6 to toggle the portal figure picker overlay. Call from ReXApp::OnCreateDialogs.
void RegisterPortalOverlay(rex::ui::ImGuiDrawer* drawer);

}  // namespace skylanders
