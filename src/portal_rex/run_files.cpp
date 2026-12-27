#include "portal_rex/run_files.h"

#include <fstream>
#include <iterator>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/whole_file.h"
#include "portal_rex/portal_menu.h"

REXCVAR_DECLARE(std::string, portal_figures_dir);

namespace skylanders::run {

std::filesystem::path ProfileFile(std::string_view name) {
  const std::string dir = REXCVAR_GET(portal_figures_dir);
  if (dir.empty()) return {};
  return std::filesystem::path(std::u8string(dir.begin(), dir.end())) / name;
}

std::optional<std::string> ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) return std::nullopt;
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

bool Replace(const std::filesystem::path& path, const std::string& text, int tries) {
  // Whole or not at all: a cut-off file would lose every Skylander freed in all six games.
  std::string why;
  if (portal::WriteWholeFile(path, text, &why, tries)) return true;
  REXLOG_WARN("Run: could not write {} next to the figures ({})", path.filename().string(), why);
  return false;
}

void TellWriting(ProgressFile file, portal::WriteWatch::Say say) {
  using Say = portal::WriteWatch::Say;
  if (say == Say::kNothing) return;
  const bool run = file == ProgressFile::kRun;
  if (say == Say::kSavedAgain) {
    REXLOG_INFO("Run: {} is written after all", run ? "the run file" : "the health file");
    PostPortalToast(run ? "Your run is saved now." : "Your Skylanders' health is saved now.",
                    run ? "Dein Run ist jetzt gespeichert." : "Die Gesundheit deiner Skylanders ist jetzt gespeichert.", 5.0f);
    return;
  }
  REXLOG_WARN("Run: {} can't be written, the player is told now", run ? "the run file" : "the health file");
  if (run) {
    PostPortalToast(
        "Your run isn't being saved: its file next to your figures can't be written.\n"
        "Is the drive full, or does an antivirus block the folder? The game keeps trying.",
        "Dein Run wird gerade nicht gespeichert: Seine Datei bei deinen Figuren l\xC3\xA4sst sich nicht schreiben.\n"
        "Ist das Laufwerk voll, oder sperrt ein Virenschutz den Ordner? Das Spiel versucht es weiter.",
        12.0f, true);
  } else {
    PostPortalToast(
        "No healing: your Skylanders' health isn't being saved, its file next to your figures can't be written.\n"
        "Is the drive full, or does an antivirus block the folder? The game keeps trying.",
        "Keine Heilung: Die Gesundheit deiner Skylanders wird gerade nicht gespeichert, ihre Datei bei deinen Figuren "
        "l\xC3\xA4sst sich nicht schreiben.\n"
        "Ist das Laufwerk voll, oder sperrt ein Virenschutz den Ordner? Das Spiel versucht es weiter.",
        12.0f, true);
  }
}

std::filesystem::path CopyOf(const std::filesystem::path& path) { return std::filesystem::path(path) += ".bak"; }

}  // namespace skylanders::run
