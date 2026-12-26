#include "portal_rex/soul_gems.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <fstream>
#include <iterator>
#include <map>
#include <mutex>
#include <set>
#include <thread>

#include <rex/logging.h>

#include "portal/soul_gem_cache.h"
#include "portal_rex/file_watch.h"

namespace skylanders {
namespace {

using SkylanderOf = std::string (*)(std::string_view);

std::atomic<SkylanderOf> g_skylander_of{nullptr};
std::atomic<void (*)(const std::string&, bool)> g_found{nullptr};
std::mutex g_mutex;
std::vector<std::string> g_seen;

// A Skylander's Soul Gem, from the movie or from a save: one log line per Skylander, the callback every
// time (a new run, or a run switched on later in the same session, must see a gem picked up again; the
// run counts each find once itself).
// `pickup`: a save or a script names a real pickup (also in a hub); a movie can be watched again.
void Found(const std::string& name, std::string_view source, bool pickup) {
  bool first = false;
  {
    std::lock_guard lock(g_mutex);
    if (std::find(g_seen.begin(), g_seen.end(), name) == g_seen.end()) {
      g_seen.push_back(name);
      first = true;
    }
  }
  if (first) REXLOG_INFO("Soul Gem {}: {}", source, name);
  if (const auto found = g_found.load(std::memory_order_acquire)) found(name, pickup);
}

void OnOpened(std::string_view path) {
  const SkylanderOf skylander_of = g_skylander_of.load(std::memory_order_acquire);
  if (!skylander_of) return;
  std::string name = skylander_of(path);
  if (name.empty()) return;
  // A movie can be opened more than once (its header, then the stream): Found keeps one line.
  Found(name, "movie (" + std::string(path) + ")", false);
}

std::vector<uint8_t> ReadAll(const std::filesystem::path& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return {};
  return std::vector<uint8_t>(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
}

// CacheSoulGems: set before WatchSoulGemSaves starts its thread, then used only on that thread.
struct GemCache {
  std::filesystem::path file;
  std::vector<std::string> all;
  SoulGemsInFile in_save = nullptr;
  std::map<std::string, std::vector<std::string>> slots;  // by the slot's folder name
  bool current = false;  // the file holds `slots`
  bool logged = false, warned = false;  // one log line each per session
};
GemCache g_cache;
// What the slot saves hold, for the in-game page (CurrentSoulGems): set on the watcher thread before the file is
// written (so also when the write fails: the page still shows the saves), read on the UI thread.
std::mutex g_snapshot_mutex;
std::optional<portal::SoulGemCache> g_snapshot;

// A good read of a slot: its gems into the cache file when they changed (or the file isn't written yet in this
// session). Written to a side file first, then put in place, so the launcher never reads half a file.
void NoteSlot(const std::filesystem::path& slot, std::span<const uint8_t> data) {
  if (!g_cache.in_save || g_cache.file.empty()) return;
  const std::u8string folder = slot.parent_path().filename().u8string();
  const std::string label(folder.begin(), folder.end());
  std::optional<std::vector<std::string>> found = g_cache.in_save(slot, data);
  if (!found) return;  // a file without Soul Gems (SuperChargers' slots)
  std::vector<std::string> gems = std::move(*found);
  auto it = g_cache.slots.find(label);
  if (it != g_cache.slots.end() && it->second == gems && g_cache.current) return;
  g_cache.slots[label] = std::move(gems);
  // Until the file is in place it doesn't hold what `slots` says: a failed write is tried again at the next read,
  // also of an unchanged save (code review 2026-12-08).
  g_cache.current = false;
  portal::SoulGemCache cache;
  cache.all = g_cache.all;
  for (const auto& [name, found] : g_cache.slots) cache.slots.push_back({name, found});
  const std::string text = portal::SoulGemCacheText(cache);
  {
    std::lock_guard lock(g_snapshot_mutex);
    g_snapshot = cache;
  }
  // UTF-8 for the log: path::string() throws for a name the ANSI code page can't hold (code review 2026-12-08).
  const std::u8string file8 = g_cache.file.u8string();
  const std::string file(file8.begin(), file8.end());
  std::error_code ec;
  std::filesystem::create_directories(g_cache.file.parent_path(), ec);
  std::filesystem::path side = g_cache.file;
  side += ".new";
  {
    std::ofstream out(side, std::ios::binary | std::ios::trunc);
    if (!out) return;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    if (!out) return;
  }
  std::filesystem::rename(side, g_cache.file, ec);
  if (ec) {
    if (!g_cache.warned) REXLOG_WARN("Soul Gem cache: {} not written ({})", file, ec.message());
    g_cache.warned = true;
    std::filesystem::remove(side, ec);
    return;
  }
  if (!g_cache.logged) REXLOG_INFO("Soul Gem cache: {} ({} slots)", file, cache.slots.size());
  g_cache.logged = true;
  g_cache.current = true;
}

StarsInFile g_stars_in = nullptr;  // set before the watcher's thread starts
std::atomic<void (*)(std::vector<portal::run::LevelStars>)> g_stars_saved{nullptr};

void NoteStars(std::span<const uint8_t> data) {
  const auto saved = g_stars_saved.load(std::memory_order_acquire);
  if (!g_stars_in || !saved) return;
  if (std::vector<portal::run::LevelStars> stars = g_stars_in(data); !stars.empty()) saved(std::move(stars));
}

}  // namespace

void WatchStarSaves(StarsInFile in_save) { g_stars_in = in_save; }

void OnStarsSaved(void (*saved)(std::vector<portal::run::LevelStars> stars)) {
  g_stars_saved.store(saved, std::memory_order_release);
}

void CacheSoulGems(std::filesystem::path file, std::vector<std::string> all, SoulGemsInFile in_save) {
  g_cache.file = std::move(file);
  g_cache.all = std::move(all);
  g_cache.in_save = in_save;
  std::lock_guard lock(g_snapshot_mutex);
  g_snapshot = portal::SoulGemCache{g_cache.all, {}};
}

std::optional<portal::SoulGemCache> CurrentSoulGems() {
  std::lock_guard lock(g_snapshot_mutex);
  return g_snapshot;
}

void WatchSoulGems(std::string (*skylander_of)(std::string_view path)) {
  g_skylander_of.store(skylander_of, std::memory_order_release);
  AddFileWatcher(&OnOpened);
}

void WatchSoulGemSaves(std::vector<std::filesystem::path> (*slots)(),
                       std::vector<std::string> (*finds)(std::span<const uint8_t> before,
                                                         std::span<const uint8_t> after),
                       bool (*valid)(std::span<const uint8_t> slot)) {
  if (!slots || (!finds && !g_stars_in)) return;
  std::thread([slots, finds, valid] {
    struct Slot {
      std::filesystem::file_time_type time{};     // of the bytes in `data`
      std::filesystem::file_time_type changed{};  // a newer time seen last tick, read when it holds
      std::filesystem::file_time_type refused{};  // a time whose read `valid` refused: not read again
      bool pending = false;
      bool based = false;  // `data` is a good read of this slot (or a new game's nothing)
      std::vector<uint8_t> data;
    };
    const auto good = [valid](const std::vector<uint8_t>& data) {
      return !data.empty() && (!valid || valid(data));
    };
    std::map<std::filesystem::path, Slot> known;
    std::set<std::filesystem::path> at_start;  // the slots there when the watch began
    bool first = true;
    for (;;) {
      for (const auto& path : slots()) {
        if (first) at_start.insert(path);
        std::error_code ec;
        const auto time = std::filesystem::last_write_time(path, ec);
        if (ec) continue;
        auto it = known.find(path);
        if (it == known.end()) {
          // A slot there at the start: its first good read is the baseline. One that appears later is a
          // new game: compared with nothing.
          Slot s;
          if (at_start.count(path)) {
            s.time = time;
            s.data = ReadAll(path);
            s.based = good(s.data);
            if (!s.based) s.data.clear();
            if (s.based) NoteSlot(path, s.data);
          } else {
            s.pending = true;
            s.changed = time;
            s.based = true;
          }
          known.emplace(path, std::move(s));
          continue;
        }
        Slot& s = it->second;
        if (time == s.time && s.based) continue;
        if (time == s.refused) continue;  // refused already; read again once the file changes
        if (!s.pending || time != s.changed) {  // still being written: wait a tick
          s.pending = true;
          s.changed = time;
          continue;
        }
        std::vector<uint8_t> now = ReadAll(path);
        if (!good(now)) {  // not a whole slot: neither compared nor kept, read again once its time changes
          s.refused = time;
          s.pending = false;
          continue;
        }
        if (s.based && finds) {
          for (const std::string& name : finds(s.data, now)) Found(name, "save", true);
        }
        NoteSlot(path, now);
        NoteStars(now);
        s.data = std::move(now);
        s.time = time;
        s.pending = false;
        s.based = true;
      }
      first = false;
      std::this_thread::sleep_for(std::chrono::seconds(1));
    }
  }).detach();
}

void SoulGemFromScript(const std::string& skylander) {
  if (!skylander.empty()) Found(skylander, "script", true);
}

void OnSoulGem(void (*found)(const std::string& skylander, bool from_save)) {
  g_found.store(found, std::memory_order_release);
}

std::vector<std::string> SoulGemsSeen() {
  std::lock_guard lock(g_mutex);
  return g_seen;
}

}  // namespace skylanders
