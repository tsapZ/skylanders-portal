#include "portal_rex/no_healing.h"

#include <chrono>
#include <condition_variable>
#include <filesystem>
#include <mutex>
#include <system_error>
#include <thread>

#include <rex/logging.h>

#include "portal/health_ledger.h"
#include "portal_rex/run_files.h"

REXCVAR_DEFINE_BOOL(run_no_healing, false, "Portal",
                    "No healing: damage stays, from level to level. Food, level-ups and the start of a level give no health "
                    "back; at a level change whoever has less than a quarter gets a quarter (health_run.txt in the figures "
                    "folder, each game with values of its own). Only in games whose menu shows the row");

namespace skylanders::run {
namespace {

using portal::run::HealthLedger;

constexpr auto kWriteAfter = std::chrono::seconds(10);

struct Shared {
  std::mutex file_mutex;  // one writer at a time; taken before `mutex`

  std::mutex mutex;  // everything below
  std::condition_variable wake;
  HealthLedger ledger;
  std::string game;            // empty: this game doesn't offer the rule
  std::filesystem::path path;  // health_run.txt, once read
  bool read = false;
  bool unsaved = false;  // the file doesn't have everything of the ledger
  bool changed = false;  // since the writer looked last
  bool hurry = false;    // don't wait kWriteAfter
  bool writer = false;   // its thread runs
};

// Never destroyed: the writer's thread still uses it while the program ends.
Shared& S() {
  static Shared& shared = *new Shared;
  return shared;
}

// The file's text, or its copy's when the file is damaged; "" when there is neither. Nothing when it is there but can't be read
// right now.
std::optional<std::string> WholeText(const std::filesystem::path& path) {
  std::optional<std::string> text = ReadAll(path);
  if (!text) {
    std::error_code ec;
    if (std::filesystem::exists(path, ec) || ec) return std::nullopt;
    return std::string();
  }
  if (portal::run::IsWholeHealthText(*text)) return text;
  std::optional<std::string> copy = ReadAll(CopyOf(path));
  const bool use = copy && portal::run::IsWholeHealthText(*copy);
  REXLOG_WARN("No healing: {} is damaged, {}", path.filename().string(), use ? "its copy is used" : "it is ignored");
  return use ? std::move(*copy) : std::string();
}

// `text` as the file, and what was there before (when it was whole) as its copy. file_mutex held.
bool WriteText(const std::filesystem::path& path, const std::string& text) {
  if (const auto before = ReadAll(path); before && portal::run::IsWholeHealthText(*before)) {
    std::error_code ec;
    std::filesystem::copy_file(path, CopyOf(path), std::filesystem::copy_options::overwrite_existing, ec);
  }
  return Replace(path, text);
}

void Writer() {
  Shared& s = S();
  std::unique_lock lock(s.mutex);
  while (true) {
    s.wake.wait(lock, [&] { return s.changed; });
    s.wake.wait_for(lock, kWriteAfter, [&] { return s.hurry; });
    s.changed = s.hurry = false;
    lock.unlock();
    KeepHealth();
    lock.lock();
  }
}

// The ledger differs from the file now. `mutex` held.
void Changed(Shared& s, bool hurry) {
  s.unsaved = s.changed = true;
  s.hurry = s.hurry || hurry;
  if (!s.writer) {
    s.writer = true;
    std::thread(Writer).detach();
  }
  s.wake.notify_all();
}

// The ledger as the file has it, once. `mutex` held.
void ReadOnce(Shared& s) {
  if (s.read) return;
  s.read = true;
  s.path = ProfileFile("health_run.txt");
  if (s.path.empty()) return;  // no figures folder: it counts for this session
  const std::optional<std::string> text = WholeText(s.path);
  if (!text) REXLOG_WARN("No healing: {} can't be read, everybody starts healthy", s.path.filename().string());
  s.ledger.Load(text.value_or(std::string()), s.game);
  REXLOG_INFO("No healing: {} Skylanders with damage from before", s.ledger.size());
}

}  // namespace

void OfferNoHealing(std::string_view game) {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  s.game = game;
}

bool NoHealingOffered() {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  return !s.game.empty();
}

std::optional<double> HealthLeft(std::span<const uint32_t> serials) {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  ReadOnce(s);
  return s.ledger.Left(serials);
}

void HealthLost(std::span<const uint32_t> serials, double share) {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  ReadOnce(s);
  if (s.ledger.Lost(serials, share)) Changed(s, false);
}

void HealthBack(std::span<const uint32_t> serials) {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  ReadOnce(s);
  if (s.ledger.Back(serials)) Changed(s, false);
}

void HealthLevelChanged() {
  Shared& s = S();
  std::lock_guard lock(s.mutex);
  ReadOnce(s);
  const size_t raised = s.ledger.LevelChanged();
  REXLOG_INFO("No healing: level change, {} of {} Skylanders with damage back to a quarter", raised, s.ledger.size());
  if (raised || s.unsaved) Changed(s, true);
}

void HealthStartOver() {
  Shared& s = S();
  std::lock_guard file_lock(s.file_mutex);
  {
    std::lock_guard lock(s.mutex);
    s.ledger = {};
    s.read = true;
    s.unsaved = s.changed = false;
    s.path = ProfileFile("health_run.txt");
  }
  std::error_code ec;
  const std::filesystem::path path = ProfileFile("health_run.txt");
  if (path.empty() || !std::filesystem::exists(path, ec)) return;
  if (WriteText(path, HealthLedger().Save({}, {}))) REXLOG_INFO("No healing: everybody starts healthy");
}

void KeepHealth() {
  Shared& s = S();
  std::lock_guard file_lock(s.file_mutex);
  HealthLedger ledger;
  std::filesystem::path path;
  std::string game;
  {
    std::lock_guard lock(s.mutex);
    if (!s.unsaved || s.path.empty()) return;
    s.unsaved = false;
    ledger = s.ledger;
    path = s.path;
    game = s.game;
  }
  // The other games' lines as they are now, one of them may have run in between.
  const std::optional<std::string> before = WholeText(path);
  if (before && WriteText(path, ledger.Save(*before, game))) return;
  // Not kept: tried again with the next change and when the game closes.
  REXLOG_WARN("No healing: {} not written this time", path.filename().string());
  std::lock_guard lock(s.mutex);
  s.unsaved = true;
}

}  // namespace skylanders::run
