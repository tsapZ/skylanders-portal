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

}  // namespace

void WatchSoulGems(std::string (*skylander_of)(std::string_view path)) {
  g_skylander_of.store(skylander_of, std::memory_order_release);
  AddFileWatcher(&OnOpened);
}

void WatchSoulGemSaves(std::vector<std::filesystem::path> (*slots)(),
                       std::vector<std::string> (*finds)(std::span<const uint8_t> before,
                                                         std::span<const uint8_t> after),
                       bool (*valid)(std::span<const uint8_t> slot)) {
  if (!slots || !finds) return;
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
        if (s.based) {
          for (const std::string& name : finds(s.data, now)) Found(name, "save", true);
        }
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
