#include "portal_rex/mods.h"

#include <filesystem>
#include <string>
#include <system_error>
#include <vector>

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/mod_list.h"
#include "portal/mod_words.h"
#include "portal/texts.h"
#include "portal_rex/portal_rex.h"
#include "portal_rex/utf8_path.h"

#ifdef _WIN32
#include <windows.h>
#include <shellapi.h>
#else
#include <fcntl.h>
#include <sys/wait.h>
#include <unistd.h>
#endif

REXCVAR_DEFINE_STRING(mods, "", "Game",
                      "The mods switched on, by their folder names in the game's mods folder, in "
                      "order (a later one wins on the same file), separated by ; (F4 > Mods)")
    .lifecycle(rex::cvar::Lifecycle::kRequiresRestart);

namespace skylanders {

namespace {

namespace fs = std::filesystem;

fs::path ModsFolder() {
  const fs::path& root = SharedUserDataRoot();
  return root.empty() ? fs::path() : root / "mods";
}

}  // namespace

void ApplyMods(std::string_view game, std::string_view disc_pin) {
  const fs::path folder = ModsFolder();
  const std::string enabled = REXCVAR_GET(mods);
  std::vector<fs::path> overlay_roots;
  if (!folder.empty()) {
    const std::vector<portal::FoundMod> found = portal::FindMods(folder);
    if (!found.empty() || !enabled.empty()) {
      const portal::ModPlan plan = portal::PlanMods(found, enabled, game, disc_pin);
      REXLOG_INFO("Mods: {} in {}, {} switched on", found.size(), Utf8Path(folder),
                  portal::ModListIds(enabled).size());
      for (const std::string& line : plan.lines) REXLOG_INFO("Mods: {}", line);
      overlay_roots = plan.overlay_roots;
    }
  }
  // By name: an SDK without the overlay (older than feat/vfs-overlay) says so instead of failing
  // to link.
  if (!rex::cvar::GetFlagInfo("vfs_overlay_roots")) {
    if (!overlay_roots.empty()) {
      REXLOG_WARN("Mods: this build can't lay files over the disc (no vfs_overlay_roots); left out");
    }
    return;
  }
  // | between the folders: Windows doesn't allow it in a name, ; it does (the code review
  // 2026-11-12: a data folder with ; in its path split into wrong folders).
  std::string roots;
  for (const fs::path& root : overlay_roots) {
    if (!roots.empty()) roots += '|';
    roots += Utf8Path(root);
  }
  // The overlay list belongs to the mods: set at every start, empty when none is on, so a value
  // the settings file kept (the SDK's Save to config writes every changed setting) can't keep mods
  // on that were switched off, and a value from the command line is replaced, with a line saying so
  // (the code review 2026-11-12).
  const std::string before = rex::cvar::GetFlagByName("vfs_overlay_roots");
  if (!before.empty() && before != roots) {
    REXLOG_INFO("Mods: vfs_overlay_roots from the settings file or command line replaced by the mods' list");
  }
  rex::cvar::SetFlagByName("vfs_overlay_roots", roots);
}

SettingsPage ModsPage(std::string_view game) {
  SettingsPage page{"Mods", "Mods", {}};
  const fs::path folder = ModsFolder();
  const std::string game_key(game);
  const std::vector<portal::FoundMod> found = portal::FindMods(folder);
  const std::string enabled_now = rex::cvar::GetFlagByName("mods");
  for (const portal::FoundMod& mod : found) {
    const portal::ModManifest& m = mod.manifest;
    Setting s;
    s.en = m.name;
    s.de = m.name;
    std::string about;
    if (!m.version.empty()) about += "Version " + m.version + "\n";
    if (!m.author.empty()) about += "By " + m.author + "\n";
    if (!m.description.empty()) about += "\n" + m.description + "\n";
    std::string about_de;
    if (!m.version.empty()) about_de += "Version " + m.version + "\n";
    if (!m.author.empty()) about_de += "Von " + m.author + "\n";
    if (!m.description.empty()) about_de += "\n" + m.description + "\n";
    std::string problem = mod.problem;
    if (problem.empty() && !m.id.empty()) {
      // The start's own check with this one switched on (another game, no files folder, a mod it needs
      // that is off, one it can't run with): the row says what the log will (the code review
      // 2026-11-12). The disc pin is only known at the start.
      const portal::ModPlan plan =
          portal::PlanMods(found, portal::ModListWith(enabled_now, m.id, true), game, "");
      const std::string prefix = "mod " + m.id;
      for (const std::string& line : plan.lines) {
        const size_t at = line.find(": left out, ");
        if (line.rfind(prefix, 0) == 0 && at != std::string::npos &&
            (line.size() == prefix.size() || line[prefix.size()] == ' ' || line[prefix.size()] == ':')) {
          problem = line.substr(at + 12);
        }
      }
    }
    if (!problem.empty()) {
      // Shown, so its maker sees why; it can still be switched (the log says it's left out).
      s.help_en = about + "\n" + texts::T("Can't be used: ") + portal::ModProblemText(problem, false);
      s.help_de = about_de + "\nGeht nicht: " + portal::ModProblemText(problem, true);
    } else {
      s.help_en = about + "\nTakes effect at the next start.";
      s.help_de = about_de + "\nWirkt ab dem n\xC3\xA4" "chsten Start.";
    }
    s.options = {{"off", "Off", "Aus"}, {"on", "On", "An"}};
    s.restart = true;
    // Started by the launcher, the menu drops start-up settings (the launcher has them on its card);
    // it has no card for mods, so these rows stay.
    s.keep_when_launched = true;
    const std::string id = m.id;
    // The menu applies a change to the setting at once (saved with Y, put back if not), so the
    // list read here has the other rows' changes.
    s.current = [id] {
      return std::string(portal::ModListHas(rex::cvar::GetFlagByName("mods"), id) ? "on" : "off");
    };
    s.preset = [id](const std::string& value) {
      return std::vector<std::pair<std::string, std::string>>{
          {"mods", portal::ModListWith(rex::cvar::GetFlagByName("mods"), id, value == "on")}};
    };
    page.settings.push_back(std::move(s));
  }
  Setting open;
  open.en = "Open the mods folder";
  open.de = "Mods-Ordner \xC3\xB6" "ffnen";
  open.help_en = "A mod is a folder in here with a mod.toml and a files folder whose files take\n"
                 "the place of the disc's at the same path (as under rom).\n"
                 "\n"
                 "Mods come from players, not from this project: use the ones you trust.";
  open.help_de = "Ein Mod ist ein Ordner hier drin mit einer mod.toml und einem Ordner files,\n"
                 "dessen Dateien die der Disc am selben Pfad ersetzen (wie unter rom).\n"
                 "\n"
                 "Mods kommen von Spielern, nicht von diesem Projekt: Nimm die, denen du traust.";
  open.action = [folder] {
    if (folder.empty()) return;
    std::error_code ec;
    fs::create_directories(folder, ec);
#ifdef _WIN32
    ShellExecuteW(nullptr, L"open", folder.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    const std::string utf8 = Utf8Path(folder);
    const pid_t pid = fork();
    if (pid == 0) {
      if (fork() == 0) {
        setsid();
        const int devnull = ::open("/dev/null", O_RDWR);
        if (devnull >= 0) {
          dup2(devnull, STDIN_FILENO);
          dup2(devnull, STDOUT_FILENO);
          dup2(devnull, STDERR_FILENO);
          if (devnull > STDERR_FILENO) close(devnull);
        }
#ifdef __APPLE__
        execlp("open", "open", utf8.c_str(), nullptr);
#else
        execlp("xdg-open", "xdg-open", utf8.c_str(), nullptr);
#endif
        _exit(127);
      }
      _exit(0);
    }
    if (pid > 0) waitpid(pid, nullptr, 0);
#endif
  };
  page.settings.push_back(std::move(open));
  return page;
}

}  // namespace skylanders
