#include "portal_rex/shared_progress_play.h"

#include <chrono>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <thread>
#include <utility>

#include <rex/logging.h>

#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_stats.h"
#include "portal/figures_folder_use.h"
#include "portal/shared_files.h"
#include "portal_rex/run_rules.h"

REXCVAR_DECLARE(std::string, portal_figures_dir);

REXCVAR_DEFINE_BOOL(portal_shared_progress, false, "Portal",
                    "Shared progress: all versions of a Skylander (Series 1 and 2, LightCore, Legendary ...) have the same "
                    "level, gold and upgrades. A figure file gets them when it goes on the portal (shared_progress.txt in the "
                    "figures folder); a copy from before its first change stays in Backups\\Shared progress. Pauses in a Soul "
                    "Gem or Nuzlocke run");

namespace skylanders {
namespace {

std::filesystem::path FiguresFolder() {
  const std::string dir = REXCVAR_GET(portal_figures_dir);
  return std::filesystem::path(std::u8string(dir.begin(), dir.end()));
}

struct Folder {
  std::mutex mutex;
  std::filesystem::path dir;
  std::unique_ptr<portal::FiguresFolderUse> use;
  bool told_other_game = false;
  bool told_damaged = false;

  // This game's place in the figures folder in use (the F6 window can change it); with `mutex` held.
  portal::FiguresFolderUse& Use() {
    const std::filesystem::path now = FiguresFolder();
    if (!use || now != dir) {
      use = std::make_unique<portal::FiguresFolderUse>(now);
      dir = now;
      if (!use->Joined()) REXLOG_WARN("Shared progress: the figures folder can't be locked, so nothing is shared there");
    } else if (!use->Joined() && use->Join(std::chrono::milliseconds(0))) {
      REXLOG_INFO("Shared progress: the figures folder is locked now");
    }
    return *use;
  }
};
// Never destroyed: the place in the folder lasts until the process ends.
Folder& F() {
  static Folder& folder = *new Folder;
  return folder;
}

unsigned LevelOf(const std::optional<portal::FigureData>& data) {
  const auto stats = data ? portal::ParseFigureStats(*data) : std::nullopt;
  return stats ? unsigned(stats->level) : 1;
}

}  // namespace

bool SharedProgressOn() { return REXCVAR_GET(portal_shared_progress) && !run::Active(); }

void StartSharedProgress() {
  Folder& f = F();
  bool joined = false;
  {
    std::lock_guard lock(f.mutex);
    joined = f.Use().Joined();
  }
  if (!joined) {
    // Another game was just changing a file for longer than that. With the setting off nothing else would ask again.
    std::thread([&f] {
      for (int i = 0; i < 60; ++i) {
        std::this_thread::sleep_for(std::chrono::seconds(1));
        std::lock_guard lock(f.mutex);
        if (f.Use().Joined()) return;
      }
    }).detach();
  }
  if (!REXCVAR_GET(portal_shared_progress)) return;
  // The first look at some hundred figure files takes a moment (a virus scanner reads along); done here, it isn't in the way
  // when the first figure goes on. LoadFigureFileKept remembers them.
  std::thread([dir = f.dir] {
    for (const portal::FigureCatalogEntry& entry : portal::ScanFigureCatalog(dir)) {
      portal::LoadFigureFileKept(entry.path, entry.mtime, entry.size);
    }
  }).detach();
}

std::optional<portal::FigureData> ShareBeforePlacing(const std::filesystem::path& file,
                                                     std::vector<std::filesystem::path> in_use) {
  if (!SharedProgressOn()) return std::nullopt;
  Folder& f = F();
  std::lock_guard lock(f.mutex);
  portal::FiguresFolderUse& use = f.Use();
  if (!use.Joined()) return std::nullopt;
  portal::ShareOptions options;
  options.figures_dir = f.dir;
  options.in_use = std::move(in_use);
  const unsigned level = LevelOf(portal::LoadFigureFile(file));
  const portal::ShareReport report = portal::ShareInto(file, use, options);
  // Which figure is in the lines around this one; players share their logs, so no path here.
  switch (report.result) {
    case portal::ShareResult::kChanged:
      REXLOG_INFO("Shared progress: level {} and {} gold from {} versions (it had level {} and {} gold)", LevelOf(report.written),
                  report.now->gold, report.versions, level, report.before ? report.before->gold : 0);
      return report.written;
    case portal::ShareResult::kUpToDate:
      REXLOG_INFO("Shared progress: the figure has everything of its {} versions", report.versions);
      break;
    case portal::ShareResult::kLeftOut:
      REXLOG_INFO("Shared progress: the figure was restored from a backup and keeps its own");
      break;
    case portal::ShareResult::kOtherGame:
      if (!f.told_other_game) REXLOG_WARN("Shared progress: pauses, another game uses the same figures");
      f.told_other_game = true;
      break;
    case portal::ShareResult::kNoCopy:
      REXLOG_WARN("Shared progress: no copy of the figure file could be made, so it stays as it is");
      break;
    case portal::ShareResult::kFailed:
      REXLOG_WARN("Shared progress: the figure file or shared_progress.txt couldn't be written, nothing changed");
      break;
    case portal::ShareResult::kNotesDamaged:
      REXLOG_WARN("Shared progress: shared_progress.txt in the figures folder is damaged, nothing is shared until it is deleted");
      if (!f.told_damaged) f.told_damaged = TellSharedNotesDamaged();
      break;
    case portal::ShareResult::kNothing:
    case portal::ShareResult::kInUse: break;
  }
  return std::nullopt;
}

RestoredFigure KeepRestoredFigure(const std::filesystem::path& file) {
  Folder& f = F();
  std::lock_guard lock(f.mutex);
  portal::FiguresFolderUse& use = f.Use();
  const bool on = REXCVAR_GET(portal_shared_progress);
  if (!portal::LeaveOutOfSharedProgress(file, use, f.dir, on)) {
    REXLOG_WARN("Shared progress: the restored figure could not be left out, it gets the shared progress again");
    return RestoredFigure::kNotKept;
  }
  if (!portal::IsLeftOutOfSharedProgress(file, f.dir)) return RestoredFigure::kNotShared;
  return on ? RestoredFigure::kKeepsItsOwn : RestoredFigure::kWouldKeepItsOwn;
}

bool FigureLeftOut(const std::filesystem::path& file) {
  return REXCVAR_GET(portal_shared_progress) && portal::IsLeftOutOfSharedProgress(file, FiguresFolder());
}

bool TakeFigureBack(const std::filesystem::path& file) {
  Folder& f = F();
  std::lock_guard lock(f.mutex);
  portal::FiguresFolderUse& use = f.Use();
  const bool done = portal::TakeBackIntoSharedProgress(file, use, f.dir);
  if (!done) REXLOG_WARN("Shared progress: the figure could not be taken back in, shared_progress.txt wasn't written");
  return done;
}

bool FigureCanLead(const std::filesystem::path& file) {
  return REXCVAR_GET(portal_shared_progress) && portal::IsSharedSkylander(file, FiguresFolder());
}

bool LeadSharedProgress(const std::filesystem::path& file) {
  Folder& f = F();
  std::lock_guard lock(f.mutex);
  portal::FiguresFolderUse& use = f.Use();
  const bool done = portal::ShareOnlyThis(file, use, f.dir);
  if (!done) REXLOG_WARN("Shared progress: the figure's progress could not be made the one for all versions");
  return done;
}

Setting SharedProgressSetting() {
  // portal::SharedRules has three switches these texts go by: the remakes, hat and nickname, and the path.
  return {"portal_shared_progress", "Shared progress", "Geteilter Fortschritt",
          "On: all versions of a Skylander (Series 1 and 2, LightCore, Legendary and so on) have the same level, gold, "
          "basic upgrades and finished Heroic Challenges. A figure gets them when you put it on.\n"
          "Each version picks its own path and buys its upgrades with the shared gold. The first time, the "
          "highest gold counts. Each figure keeps its hat and nickname, and each series its own Wow Pow. SuperChargers' remakes such as Super Shot Stealth Elf fight "
          "differently and count as Skylanders of their own.\n"
          "If you reset a figure in the game, it gets the progress back. If you restore one from a backup or reset it in "
          "Core of Light, it keeps that until you choose \"Share progress again\" in its list of backups. To start a "
          "Skylander over, "
          "choose \"Use this progress for all versions\" there, on the figure that should count.\n"
          "While this is on, don't swap or sync these figure files by hand. Restoring a backup in this menu or in Core of "
          "Light is safe.\n"
          "Real toys, Senseis and creation crystals never change. Pauses in a Soul Gem run, in Nuzlocke and while another "
          "Skylanders game is open.\n"
          "A copy from before the first change stays in Backups\\Shared progress, the last ten later ones in "
          "Backups\\Shared progress changes.",
          "An: Alle Versionen eines Skylanders (Serie 1 und 2, LightCore, Legend\xC3\xA4r usw.) haben dieselbe Stufe, "
          "dasselbe Gold, dieselben einfachen Verbesserungen und geschafften Heroischen Herausforderungen. "
          "Eine Figur bekommt sie, wenn du sie aufstellst.\n"
          "Jede Version w\xC3\xA4hlt ihren eigenen Pfad und kauft ihre Verbesserungen mit dem gemeinsamen Gold. Beim "
          "ersten Mal z\xC3\xA4hlt das meiste Gold. Jede Figur beh\xC3\xA4lt ihren "
          "Hut und Spitznamen, jede Serie ihr Wow Pow. Die Neuauflagen aus SuperChargers wie Super Shot Stealth "
          "Elf k\xC3\xA4mpfen anders und z\xC3\xA4hlen als eigene Skylander.\n"
          "Setzt du eine Figur im Spiel zur\xC3\xBC" "ck, bekommt sie den Fortschritt wieder. Holst du eine aus einer Sicherung "
          "zur\xC3\xBC" "ck oder setzt sie in Core of Light zur\xC3\xBC" "ck, beh\xC3\xA4lt sie diesen Stand, bis du bei "
          "ihren Sicherungen \xE2\x80\x9E" "Fortschritt wieder teilen\xE2\x80\x9C w\xC3\xA4hlst. Soll ein Skylander neu "
          "anfangen, w\xC3\xA4hle dort bei der Figur, die gelten soll, "
          "\xE2\x80\x9E" "Diesen Stand f\xC3\xBCr alle Versionen nehmen\xE2\x80\x9C.\n"
          "Solange das an ist, tausche oder synchronisiere diese Figurendateien nicht von Hand. Eine Sicherung hier im "
          "Men\xC3\xBC oder in Core of Light zur\xC3\xBC" "ckzuholen ist sicher.\n"
          "Echte Figuren, Sensei und Kreationskristalle \xC3\xA4ndern sich nie. Pausiert im Seelenstein-Durchlauf, in Nuzlocke "
          "und solange ein anderes Skylanders-Spiel offen ist.\n"
          "Eine Kopie vor der ersten \xC3\x84nderung bleibt in Backups\\Shared progress, die letzten zehn sp\xC3\xA4teren in "
          "Backups\\Shared progress changes."};
}

}  // namespace skylanders
