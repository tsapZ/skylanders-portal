#include "portal_rex/last_seconds.h"

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <string>
#include <thread>
#include <utility>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <rex/cvar.h>
#include <rex/logging.h>

#include "portal/jpeg_file.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_menu_input.h"

// On by default: no cost to measure on a laptop with an Iris Xe (2026-12-28, Spyro at 39 and 45 FPS, 16 times 15 s off and on in turn).
REXCVAR_DEFINE_BOOL(report_last_seconds, true, "General",
                    "Keep the last 20 seconds as small pictures in memory, for a problem report");

namespace skylanders {
namespace {

using Clock = portal::PictureRing::Clock;

constexpr std::chrono::milliseconds kApart{500};      // between two pictures
constexpr std::chrono::milliseconds kCardNeeds{100};  // after that the copy is looked for, else with the next picture
constexpr int kWidth = 640, kQuality = 70;            // 30 to 60 KB a picture
constexpr size_t kPictures = 40;                      // 20 seconds
// The report's and those of the three pictures kept with F12 together: 20 MB at the very most.
constexpr size_t kMostBytes = 5 * 1024 * 1024;

// Never destroyed: a game that ends without tidying up would destroy them while the thread still runs.
portal::PictureRing& g_ring = *new portal::PictureRing(kPictures, kMostBytes);
std::thread& g_thread = *new std::thread;  // UI thread
std::mutex& g_stop_mutex = *new std::mutex;
std::condition_variable& g_stop_wanted = *new std::condition_variable;
bool g_stop = false;

// Sleeps; true when it is to end.
bool Stopped(std::chrono::milliseconds time) {
  std::unique_lock lock(g_stop_mutex);
  return g_stop_wanted.wait_for(lock, time, [] { return g_stop; });
}

void Run() {
#ifdef _WIN32
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL);  // the game's threads first
#endif
  Clock::time_point asked{};  // when the copy under way was asked for
  std::chrono::duration<double, std::milli> packing{};
  size_t packed = 0;
  bool said = false, kept = false;
  while (!Stopped(kApart - kCardNeeds)) {
    if (!REXCVAR_GET(report_last_seconds)) {
      if (std::exchange(kept, false)) g_ring.Clear();
      continue;
    }
    kept = true;
    if (!menu_input::MenuOpen() && StartSmallGamePicture(kWidth)) asked = Clock::now();
    if (Stopped(kCardNeeds)) return;
    int width = 0, height = 0;
    std::vector<uint8_t> rgba;
    if (!TakeSmallGamePicture(width, height, rgba)) continue;
    const Clock::time_point begin = Clock::now();
    g_ring.Add(asked, portal::EncodeJpeg(width, height, rgba, kQuality));
    packing += Clock::now() - begin;
    if (++packed == kPictures && !std::exchange(said, true)) {
      REXLOG_INFO("Last seconds: {} pictures of {}x{} in {} KB, {:.1f} ms each to pack", packed, width, height, g_ring.bytes() / 1024,
                  packing.count() / double(packed));
    }
  }
}

}  // namespace

void StartLastSeconds() {
  if (g_thread.joinable() || !CanKeepLastSeconds()) return;
  g_thread = std::thread(Run);
}

void ShutdownLastSeconds() {
  {
    std::lock_guard lock(g_stop_mutex);
    g_stop = true;
  }
  g_stop_wanted.notify_all();
  if (g_thread.joinable()) g_thread.join();
}

bool CanKeepLastSeconds() { return HasSmallGamePictures(); }

std::vector<portal::PictureRing::Picture> LastSeconds() { return g_ring.Take(); }

}  // namespace skylanders
