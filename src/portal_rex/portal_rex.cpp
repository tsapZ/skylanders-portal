#include "portal_rex/portal_rex.h"

#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <condition_variable>
#include <cstring>
#include <memory>
#include <mutex>
#include <span>
#include <chrono>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <string_view>
#include <thread>
#include <vector>

#include <rex/cvar.h>
#include <rex/kernel/xam/noncontroller.h>
#include <rex/ui/keybinds.h>
#include <rex/logging.h>
#include <rex/runtime.h>

#include "portal/data_folder.h"
#include "portal/edited_figures.h"
#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_saver.h"
#include "portal/figure_stats.h"
#include "portal_rex/achievements_ui.h"
#include "portal_rex/closing.h"
#include "portal_rex/network_figures.h"
#include "portal_rex/shared_progress_play.h"
#include "portal_rex/one_copy_guard.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/settings_menu.h"
#include "portal_rex/settings_schema.h"
#include "portal/hybrid/real_portal_bridge.h"
#include "portal/portal_device.h"
#include "portal/portal_mode.h"
#include "portal/traffic_log.h"
#include "portal/xbox_frame.h"
#include "portal/software/software_portal.h"
#include "portal/usb/usb_portal.h"
#include "portal/usb/xbox360_portal.h"
#include "portal/xam_bridge.h"
#include "portal/xbox_frame.h"
#include "portal_rex/portal_overlay_dialog.h"
#include "portal_rex/sdl_audio_sink.h"
#include "portal_rex/utf8_path.h"

REXCVAR_DEFINE_STRING(portal_mode, "hybrid", "Portal",
                      "Portal backend: 'hybrid' (the default: the portal menu, and a real Portal of "
                      "Power over USB as soon as one is plugged in), 'software' (the menu only), "
                      "'usb' (a real portal only -- no driver changes needed), or 'none'")
    .allowed({"software", "usb", "hybrid", "none"});
REXCVAR_DEFINE_STRING(portal_audio, "auto", "Portal",
                      "Portal speaker audio: 'auto' (the real portal's speaker in usb mode, PC "
                      "speakers with the menu and in hybrid mode), 'pc' (always the PC's speakers, "
                      "also with a real portal in usb mode) or 'off'")
    .allowed({"auto", "pc", "off"});
// Core of Light #153: a Trap Team portal's trap light. On an Xbox 360 it is on while the villain talks and dark otherwise:
// the game sets it white once and lets the portal light it by the sound ('V', RealPortalBridge::OnLightModulation). The
// Wii U and Xbox One versions fade it in and out and also flash it when the villain is summoned; 'wiiu' does that with
// the voice and the 360 game's own side light flashes (RealPortalBridge, hybrid mode).
REXCVAR_DEFINE_STRING(portal_trap_light, "x360", "Portal",
                      "A real Trap Team portal's trap light (Automatic mode): 'x360' on while the villain "
                      "talks, as on an Xbox 360, 'wiiu' fading in and out with his voice and flashing when he is "
                      "summoned, as on the Wii U and Xbox One")
    .allowed({"x360", "wiiu"});
REXCVAR_DEFINE_DOUBLE(portal_speaker_volume, 1.0, "Portal",
                      "Volume of the portal speaker audio, 0.0 to 1.0: on the PC's speakers (taken when "
                      "the game starts) and on a real HID portal's own speaker (at once)");
REXCVAR_DEFINE_INT32(portal_speaker_pacing, 0, "Portal",
                     "Real HID portal's speaker: 0 sends the sound as it comes; N (2 to 8) starts each sound "
                     "with N x 4 ms sent at once, then paces it at 4 ms a packet (try it if the portal's "
                     "speaker stutters)")
    .range(0, 16);
REXCVAR_DEFINE_BOOL(portal_speaker_hid_split, false, "Portal",
                    "Real portal's speaker on Windows' HID driver: send each 64-byte sound packet as two "
                    "32-byte reports from the start (the game switches to this by itself when the driver "
                    "takes only half a packet, Core of Light #154; no effect on WinUSB)");
REXCVAR_DEFINE_BOOL(portal_speaker_report, false, "Portal",
                    "Log the game's portal speaker stream every 5 seconds: frames, sizes, samples a "
                    "second (8000 is real time) and how evenly the frames come (for speaker problems)");
REXCVAR_DEFINE_BOOL(portal_test_figure, false, "Portal",
                    "Development: put an all-zero figure on the portal (the game reports it as a "
                    "problem toy)");
REXCVAR_DEFINE_STRING(portal_figure, "", "Portal",
                      "Path to a raw 1024-byte figure dump to put on the portal (slot 0) at "
                      "startup. Changes the game makes to it are saved back to this file.");
REXCVAR_DEFINE_STRING(portal_figures_dir, "", "Portal",
                      "Folder to search for .dump figure files for the in-game figure picker "
                      "(F6). Searched recursively; only used by the overlay.");
// F4 > Extras > Max gold (each game's ExtrasPage, FullGoldCheatSetting): a cheat, so it holds the
// achievement unlocks while on. Applied in PlaceFigureFromFile, see FillGold there.
REXCVAR_DEFINE_BOOL(cheat_full_gold, false, "Extras",
                    "Every Skylander put on the emulated portal from a figure file comes with full "
                    "gold (65000); the game saves it to the file like any gold it earns");

namespace {

std::atomic<skylanders::portal::PortalDevice*> g_portal{nullptr};
std::atomic<skylanders::portal::SoftwarePortal*> g_software_portal{nullptr};
std::atomic<skylanders::portal::UsbPortal*> g_usb_portal{nullptr};
// A real Xbox 360 portal on WinUSB (portal/usb/xbox360_portal.h), set by the USB mode when no HID
// portal opens: the game's frames then go to it unchanged, bypassing g_portal and the bridge.
std::atomic<skylanders::portal::Xbox360Portal*> g_xbox360{nullptr};
// The hybrid bridge has a real portal of either kind (RealPortalConnected).
std::atomic<bool> g_bridge_has_real{false};
// Before a mode change or the end of the game: a save area on its way to a toy gets this long. A whole one takes about
// half a second; longer only while the portal keeps refusing a block.
constexpr std::chrono::milliseconds kToySaveLimit{3000};
// Closing the window goes on a little longer while the portal still takes block after block: a trap's whole half has up to
// 21 of them, and the real one measured needs 0.13 s for each (2026-12-24), a slower one runs over the three seconds.
constexpr std::chrono::milliseconds kToySaveLongest{7000};

// The game's last ready ('R') and activate ('A') commands, whichever portal they went to. A portal
// made by a live portal_mode switch starts switched off, and the game, which set its portal up long
// before, doesn't set it up again: switched to Automatic in the game, a toy on the real portal was
// read but the game didn't see it until a restart (the owner's test, 2026-11-11). The new portal
// gets these two first (ReplayGameSetup, UsbHotPlugPortal).
std::mutex g_game_setup_mutex;
std::optional<skylanders::portal::Report> g_game_ready;     // guarded by g_game_setup_mutex
std::optional<skylanders::portal::Report> g_game_activate;  // guarded by g_game_setup_mutex
// And its last speaker switch ('M'): a real portal gets no sound before it has answered one (UsbHotPlugPortal).
std::optional<skylanders::portal::Report> g_game_speaker;  // guarded by g_game_setup_mutex

// Keeps an R, A or M of the game's (a command frame: 0B 14, then the report).
void NoteGameSetup(std::span<const uint8_t> buffer) {
  if (buffer.size() < 3 || buffer[0] != skylanders::portal::kFrameHeader0 ||
      buffer[1] != skylanders::portal::kFrameHeader1 || (buffer[2] != 'R' && buffer[2] != 'A' && buffer[2] != 'M')) {
    return;
  }
  std::array<uint8_t, skylanders::portal::kFrameSize> frame{};
  std::memcpy(frame.data(), buffer.data(), std::min(buffer.size(), frame.size()));
  const std::optional<skylanders::portal::Report> report = skylanders::portal::ReportFromFrame(frame.data());
  if (!report) return;
  std::lock_guard<std::mutex> lock(g_game_setup_mutex);
  ((*report)[0] == 'R' ? g_game_ready : (*report)[0] == 'A' ? g_game_activate : g_game_speaker) = *report;
}

struct GameSetup {
  std::optional<skylanders::portal::Report> ready;
  std::optional<skylanders::portal::Report> activate;
  std::optional<skylanders::portal::Report> speaker;
};
GameSetup LastGameSetup() {
  std::lock_guard<std::mutex> lock(g_game_setup_mutex);
  return {g_game_ready, g_game_activate, g_game_speaker};
}

// Set once a game hook has sent clean speaker PCM (SubmitSpeakerPcm).
std::atomic<bool> g_speaker_pcm_tap{false};
// The PC speaker sink of the software portal, for its level (PortalSpeakerLevel).
std::atomic<skylanders::SdlPortalAudioSink*> g_speaker_sink{nullptr};

// The PC's speaker stream for portal audio: opened on first use and kept for the whole process,
// like the portals (the software portal's, and a real portal's with portal_audio = "pc"). Null if
// there is no output device.
skylanders::SdlPortalAudioSink* PcSpeakerSink() {
  static std::unique_ptr<skylanders::SdlPortalAudioSink> sink = [] {
    std::unique_ptr<skylanders::SdlPortalAudioSink> opened = skylanders::SdlPortalAudioSink::Open();
    if (opened) opened->SetVolume(float(REXCVAR_GET(portal_speaker_volume)));
    return opened;
  }();
  if (sink) g_speaker_sink.store(sink.get());
  return sink.get();
}

// With portal_audio = "pc" and a real portal the game talks to directly (usb mode): what the game
// sends to the portal's speaker plays on the PC instead (Core of Light #67). The XAM bridge decodes
// the game's G.726 frames into WriteAudio.
class PcSpeakerDevice final : public skylanders::portal::PortalDevice {
 public:
  void Write(const skylanders::portal::Report& report) override { (void)report; }
  void WriteAudio(std::span<const int16_t> pcm) override {
    if (skylanders::SdlPortalAudioSink* sink = PcSpeakerSink()) sink->Submit(pcm);
  }
  skylanders::portal::Report Read() override { return skylanders::portal::Report{}; }
};
PcSpeakerDevice g_pc_speaker;

// A real HID portal's own speaker at portal_speaker_volume: the decoded stream is at full level, which
// a small speaker may distort (Core of Light #67). Called on the game's thread (one at a time).
void WritePortalAudioAtVolume(skylanders::portal::PortalDevice& portal, std::span<const int16_t> pcm) {
  const double volume = std::clamp(REXCVAR_GET(portal_speaker_volume), 0.0, 1.0);
  if (volume >= 1.0) {
    portal.WriteAudio(pcm);
    return;
  }
  thread_local std::vector<int16_t> scaled;
  scaled.resize(pcm.size());
  for (size_t i = 0; i < pcm.size(); ++i) {
    scaled[i] = static_cast<int16_t>(std::lround(double(pcm[i]) * volume));
  }
  portal.WriteAudio(scaled);
}

// The hybrid bridge's speaker route (TrapTeamRecomp #22), defined next to the bridge further down:
// the game's speaker sound to the real portal when it has a speaker. True when it took the sound.
bool RouteHybridSpeakerPcm(std::span<const int16_t> pcm);
bool RouteHybridSpeakerFrame(std::span<const uint8_t> frame);
// Whether portal_trap_light = wiiu needs the voice now, and a decoded piece of it for that.
bool HybridTrapLightFollowsVoice();
void HybridVoice(std::span<const int16_t> pcm);

// Hears the voice in the speaker frames that go to a real Xbox 360 portal as they are (HybridVoice); plays nothing.
class VoiceEar final : public skylanders::portal::PortalDevice {
 public:
  void Write(const skylanders::portal::Report& report) override { (void)report; }
  void WriteAudio(std::span<const int16_t> pcm) override { HybridVoice(pcm); }
  skylanders::portal::Report Read() override { return skylanders::portal::Report{}; }
};
VoiceEar g_voice_ear;

// Forwards the game's XamInputNonControllerGetRaw/SetRaw(Ex) calls (through the SDK's handler
// hook) to whichever portal is active right now. g_portal is re-read on every call, so a live
// portal_mode switch takes effect on the next poll.
class XamPortalHandler final : public rex::kernel::xam::NonControllerHandler {
 public:
  uint32_t Read(uint32_t device_id, std::span<uint8_t> buffer, uint32_t& bytes_read,
                uint16_t& state) override {
    (void)device_id;
    std::lock_guard<std::mutex> lock(mu_);
    if (skylanders::portal::Xbox360Portal* x360 = LiveXbox360()) {
      if (!x360->Read(buffer, bytes_read)) return skylanders::portal::kXamDeviceNotConnected;
      if (bytes_read >= skylanders::portal::kFrameSize) {
        if (auto reply = skylanders::portal::ReportFromFrame(buffer.data())) x360_traffic_.OnReply(*reply);
      }
      state = bytes_read ? 1 : 0;
      return skylanders::portal::kXamSuccess;
    }
    return bridge_.Read(g_portal.load(), buffer, bytes_read, state);
  }
  uint32_t Write(uint32_t device_id, std::span<const uint8_t> buffer) override {
    (void)device_id;
    std::lock_guard<std::mutex> lock(mu_);
    NoteGameSetup(buffer);  // for a portal a live switch makes later
    if (buffer.size() > 2 && buffer[0] == 0x0B && buffer[1] == 0x17 &&
        REXCVAR_GET(portal_speaker_report)) {
      speaker_report_.Add(buffer.size());
    }
    // LED updates ('C') arrive ~10 times a second, and speaker audio (0B 17) constantly; leave
    // them out.
    if (buffer.size() >= 3 && buffer[1] == 0x14 && buffer[2] != 'C') {
      REXLOG_DEBUG("Portal write: {:02x} {:02x} {:02x}", buffer[2],
                   buffer.size() > 3 ? buffer[3] : 0, buffer.size() > 4 ? buffer[4] : 0);
    }
    // Hybrid mode with a real Xbox 360 portal that has a speaker (portal_audio "auto"): the game's
    // speaker frames go to it as they are (TrapTeamRecomp #22), as in usb mode, not to the PC.
    if (buffer.size() > 2 && buffer[0] == 0x0B && buffer[1] == 0x17 && RouteHybridSpeakerFrame(buffer)) {
      // Decoded only for portal_trap_light = wiiu: without it the light had just the game's side light steps to go by,
      // and those come in the last third of a second of a line, so it came on after the talking (Core of Light #153, an
      // Xbox 360 portal).
      if (HybridTrapLightFollowsVoice()) bridge_.Write(&g_voice_ear, buffer);
      return skylanders::portal::kXamSuccess;
    }
    // With clean PCM from a game hook, the software portal plays that instead of the encoded
    // speaker stream (0B 17).
    if (buffer.size() > 2 && buffer[0] == 0x0B && buffer[1] == 0x17 && g_speaker_pcm_tap.load() &&
        g_software_portal.load()) {
      return skylanders::portal::kXamSuccess;
    }
    if (skylanders::portal::Xbox360Portal* x360 = LiveXbox360()) {
      // Portal speaker off: the Xbox 360 portal's speaker frames don't go out (TrapTeamRecomp #22;
      // the HID portals' audio already stops in UsbHotPlugPortal::WriteAudio). On the PC's speakers:
      // decoded there instead of going to the portal.
      if (buffer.size() > 2 && buffer[0] == 0x0B && buffer[1] == 0x17) {
        const std::string& audio = REXCVAR_GET(portal_audio);
        if (audio == "off") return skylanders::portal::kXamSuccess;
        if (audio == "pc") return bridge_.Write(&g_pc_speaker, buffer);
      }
      if (buffer.size() >= skylanders::portal::kFrameSize) {
        if (auto command = skylanders::portal::ReportFromFrame(buffer.data())) x360_traffic_.OnCommand(*command);
      }
      return x360->Write(buffer) ? skylanders::portal::kXamSuccess : skylanders::portal::kXamDeviceNotConnected;
    }
    return bridge_.Write(g_portal.load(), buffer);
  }

 private:
  // portal_speaker_report: the speaker frames (0B 17, G.726 at 4 bits a sample) of the last few
  // seconds, logged every 5 s. Frames that come less than 1 ms after the one before are counted as
  // a burst; real time is 8000 samples a second (one 30-byte frame every 7.5 ms).
  struct SpeakerReport {
    using Clock = std::chrono::steady_clock;
    Clock::time_point since{};
    Clock::time_point last{};
    uint64_t frames = 0;
    uint64_t bytes = 0;
    uint64_t burst = 0;
    double max_gap_ms = 0.0;
    size_t min_size = SIZE_MAX;
    size_t max_size = 0;
    void Add(size_t size) {
      const Clock::time_point now = Clock::now();
      if (frames == 0) {
        since = now;
      } else {
        const double gap = std::chrono::duration<double, std::milli>(now - last).count();
        max_gap_ms = std::max(max_gap_ms, gap);
        if (gap < 1.0) ++burst;
      }
      last = now;
      ++frames;
      bytes += size - 2;
      min_size = std::min(min_size, size);
      max_size = std::max(max_size, size);
      const double seconds = std::chrono::duration<double>(now - since).count();
      if (seconds >= 5.0) {
        REXLOG_INFO(
            "Portal speaker: {} frames in {:.1f} s ({} to {} bytes), {:.0f} samples/s (8000 is real "
            "time), {} within 1 ms of the one before, longest gap {:.1f} ms",
            frames, seconds, min_size, max_size, double(bytes) * 2.0 / seconds, burst, max_gap_ms);
        *this = SpeakerReport{};
      }
    }
  };
  SpeakerReport speaker_report_;
  // The Xbox 360 portal's commands and replies in plain lines (traffic_log.h; the HID portals have
  // their own in UsbPortal).
  skylanders::portal::PortalTrafficLog x360_traffic_{
      "Xbox 360", [](const std::string& line) { REXLOG_INFO("{}", line); }};
  // The Xbox 360 portal while it works; one that failed is dropped (never freed, like the other
  // portals), and the USB mode's hot-plug retry looks for a portal again.
  static skylanders::portal::Xbox360Portal* LiveXbox360() {
    skylanders::portal::Xbox360Portal* x360 = g_xbox360.load();
    if (x360 && x360->SeemsDisconnected()) {
      REXLOG_WARN("Portal: the Xbox 360 portal appears to have been disconnected; will keep retrying");
      if (g_xbox360.compare_exchange_strong(x360, nullptr)) x360->Close();  // else it can't be opened again (#277)
      return nullptr;
    }
    return x360;
  }

  std::mutex mu_;
  skylanders::portal::XamBridge bridge_;
};

XamPortalHandler g_xam_handler;
  // lives for the whole process, like the portals themselves

// portal_figure/portal_figures_dir arrive as UTF-8; convert explicitly so non-ANSI characters
// survive (path::string() would throw for characters outside the ANSI code page).
std::filesystem::path Utf8ToPath(const std::string& utf8) {
  const std::u8string u8(reinterpret_cast<const char8_t*>(utf8.data()), utf8.size());
  return std::filesystem::path(u8);
}

// Mirrors UsbPortal's own local HexBytes helper (usb_portal.cpp) -- duplicated rather than shared
// across files, matching this project's existing style for small helpers backing a temporary
// diagnostic feature. Needed here, not in software_portal.cpp/.h, because SoftwarePortal
// deliberately has no ReXGlue dependency of its own (see CMakeLists.txt's "Portal core (no
// ReXGlue dependency)" library) and so cannot call REXLOG_TRACE directly; this file does link
// ReXGlue, so it is where SoftwarePortal::SetResearchLogCallback gets wired up to actually log.
std::string HexBytes(const uint8_t* data, size_t n) {
  static constexpr char kHex[] = "0123456789abcdef";
  std::string out;
  out.reserve(n * 3);
  for (size_t i = 0; i < n; ++i) {
    if (i) out += ' ';
    out += kHex[data[i] >> 4];
    out += kHex[data[i] & 0xF];
  }
  return out;
}

// Status-report announce dance shared by TransitioningPortal and UsbHotPlugPortal below: mirrors
// SoftwarePortal's own activate/deactivate announce dance (software_portal.cpp: kAddedReports) --
// one fully-empty report, then up to kAddedReports reports with any present slot forced to
// "added" (0b11) instead of "present" (0b01), so the game re-announces (and reloads) it rather
// than silently continuing to show whatever it believed was there. No-ops on non-status reports.
constexpr int kAnnounceAddedReports = 8;  // matches SoftwarePortal's own kAddedReports
enum class AnnouncePhase { kForceEmpty, kForceAdded, kDone };

void ForceStatusEmpty(skylanders::portal::Report& report) {
  for (int i = 1; i <= 4; ++i) report[i] = 0;
}

void ForceStatusPresentToAdded(skylanders::portal::Report& report) {
  for (int byte = 1; byte <= 4; ++byte) {
    uint8_t out = 0;
    for (int pair = 0; pair < 4; ++pair) {
      const int shift = pair * 2;
      const uint8_t state = (report[byte] >> shift) & 0x03;
      out |= static_cast<uint8_t>((state == 0x01 ? 0x03 : state) << shift);
    }
    report[byte] = out;
  }
}

// Advances `phase`/`added_reports` and applies the announce transform to `report` in place.
// Callers own their own phase/counter pair, since TransitioningPortal only ever runs this once
// while UsbHotPlugPortal resets and re-runs it on every reconnect.
void ApplyAnnounceStep(skylanders::portal::Report& report, AnnouncePhase& phase,
                       int& added_reports) {
  if (report[0] != 0x53 || phase == AnnouncePhase::kDone) return;
  if (phase == AnnouncePhase::kForceEmpty) {
    ForceStatusEmpty(report);
    phase = AnnouncePhase::kForceAdded;
    return;
  }
  ForceStatusPresentToAdded(report);
  if (++added_reports >= kAnnounceAddedReports) phase = AnnouncePhase::kDone;
}

// Wraps a freshly-installed PortalDevice for the first few status reports after a portal switch
// (see ApplyAnnounceStep above), then permanent, untouched passthrough. Used for the software
// side of a live switch -- SoftwarePortal doesn't need hot-plug recovery, just the announce.
class TransitioningPortal final : public skylanders::portal::PortalDevice {
 public:
  explicit TransitioningPortal(skylanders::portal::PortalDevice* real) : real_(real) {}

  void Write(const skylanders::portal::Report& report) override { real_->Write(report); }
  void WriteAudio(std::span<const int16_t> pcm) override { real_->WriteAudio(pcm); }

  skylanders::portal::Report Read() override {
    skylanders::portal::Report report = real_->Read();
    ApplyAnnounceStep(report, phase_, added_reports_);
    return report;
  }

 private:
  skylanders::portal::PortalDevice* real_;
  AnnouncePhase phase_ = AnnouncePhase::kForceEmpty;
  int added_reports_ = 0;
};

// A portal plugged in with a driver the game can't open (UnusablePortalDriver) gets a message once
// a run, since the game itself only shows "Can't find the Portal of Power" (SSARecomp #13: a
// PS4 portal on Zadig's libusbK). Called after each failed open, so a message that found no
// screen yet comes with the next try a second later.
void HintUnusablePortalDriver() {
  static std::atomic<bool> shown{false};
  const char* driver = skylanders::portal::UnusablePortalDriver();
  if (driver == nullptr || shown.load() || !skylanders::NotePortalDriverUnusable(driver)) return;
  shown.store(true);
  REXLOG_WARN("Portal: the portal has the {} driver, which the game can't open (Zadig: WinUSB)", driver);
}

// Builds a ready-to-use UsbPortal, or nullptr if no matching device is connected. Never stored
// anywhere itself -- callers decide whether to publish it (SwitchPortalMode) or discard it.
skylanders::portal::UsbPortal* SetUpUsbPortal() {
  auto* usb = new skylanders::portal::UsbPortal();  // never freed if published, see below
  if (usb->IsOpen()) {
    usb->SetAudioPacing(REXCVAR_GET(portal_speaker_pacing));
    usb->SetAudioHidSplit(REXCVAR_GET(portal_speaker_hid_split));
    return usb;
  }
  delete usb;  // never published anywhere, so nothing else could have seen this one -- safe to free
  HintUnusablePortalDriver();
  return nullptr;
}

// The USB portal in use is given up (unplugged, or another mode takes over): never freed, but it lets go of
// the device, so the next one can open it (Core of Light #277).
void DropUsbPortal() {
  if (skylanders::portal::UsbPortal* usb = g_usb_portal.exchange(nullptr)) usb->CloseDevice();
}

// Goes up with every switch of the portal mode. The game's thread (UsbHotPlugPortal) and the hybrid mode's look for a
// portal by themselves and may still do so when the mode changes: without this one of them opened the portal the switch
// had just closed, and the new mode couldn't (or the game went on talking to it, past the new mode; review 2026-12-22).
// So each opens one only while its own number is the current one, and holds the lock from that look until the portal is
// published; SwitchPortalMode raises the number and closes what is there under the same lock.
std::atomic<uint32_t> g_mode_generation{0};
std::mutex g_open_mutex;

// Takes `usb` off as the portal in use, unless another one is by now.
void WithdrawUsbPortal(skylanders::portal::UsbPortal* usb) { g_usb_portal.compare_exchange_strong(usb, nullptr); }

// How long to wait before looking for a portal again: a second, but twice as long each time when the last one failed
// within ten seconds of its opening, up to half a minute. One that answers and fails in turns would else come and go
// in the game every second or so, with new lines in the log each time.
class RetryWait {
 public:
  void Opened() { opened_ = std::chrono::steady_clock::now(); }
  void Failed() {
    const bool soon = std::chrono::steady_clock::now() - opened_ < std::chrono::seconds(10);
    wait_ = soon ? std::min(wait_ * 2, std::chrono::seconds(30)) : std::chrono::seconds(1);
  }
  std::chrono::seconds get() const { return wait_; }

 private:
  std::chrono::steady_clock::time_point opened_{};
  std::chrono::seconds wait_{1};
};

// The USB side of a live switch: on top of the same announce dance TransitioningPortal does, this
// one also owns hot-plug recovery. A device that was never found yet (portal_mode set to "usb"
// before anything was plugged in) and a device that was working and got unplugged look the same
// here: "not currently connected, keep retrying." Retries are rate-limited and driven entirely by
// the game's own continuous Read()/Write() polling -- no new thread. A successful (re)connect
// re-runs the announce dance so the game picks up whatever figure is now on the portal instead of
// showing stale state. Never publishes a UsbPortal that failed to open (SetUpUsbPortal already
// frees those), so g_usb_portal only ever points at a real, currently-connected device or null.
class UsbHotPlugPortal final : public skylanders::portal::PortalDevice {
 public:
  // `setup`: the game's R, A and M from before a live switch (LastGameSetup), sent as for a portal
  // plugged back in.
  explicit UsbHotPlugPortal(const GameSetup& setup = {}) {
    if (setup.ready) {
      last_ready_ = *setup.ready;
      have_ready_ = true;
    }
    if (setup.activate) {
      last_activate_ = *setup.activate;
      have_activate_ = true;
    }
    last_speaker_ = setup.speaker;
    TryConnect();
  }

  void Write(const skylanders::portal::Report& report) override {
    MaybeReconnect();
    // The game's last ready ('R') and activate ('A') commands, for a portal plugged back in.
    if (report[0] == 'R') {
      last_ready_ = report;
      have_ready_ = true;
    } else if (report[0] == 'A') {
      last_activate_ = report;
      have_activate_ = true;
    } else if (report[0] == 'M') {
      last_speaker_ = report;
      hide_speaker_reply_ = false;  // the game waits for this one's answer
    }
    if (current_) current_->Write(report);
  }

  void WriteAudio(std::span<const int16_t> pcm) override {
    const std::string& audio = REXCVAR_GET(portal_audio);
    if (audio == "pc") {
      // On the PC's speakers instead of the portal's (Core of Light #67), with or without a portal.
      g_pc_speaker.WriteAudio(pcm);
    } else if (current_ && audio != "off") {
      if (current_->SpeakerGaveUp() || !current_->SpeakerAnswered()) {
        // The portal's speaker took no sound (Core of Light #102), or it hasn't said yet that it has one (a portal from
        // before Trap Team never does): the PC's speakers play it instead.
        g_pc_speaker.WriteAudio(pcm);
      } else {
        // portal_speaker_volume for the portal's own speaker too (Core of Light #67).
        WritePortalAudioAtVolume(*current_, pcm);
      }
    }
  }

  skylanders::portal::Report Read() override {
    MaybeReconnect();
    if (!current_) {
      if (!was_connected_) return skylanders::portal::Report{};
      // Unplugged: every slot empty, so the figures leave the game instead of staying in it with
      // nothing behind them (Core of Light #60, TheBiemGamer).
      skylanders::portal::Report empty{};
      empty[0] = 0x53;
      empty[5] = unplugged_counter_++;
      empty[6] = 1;
      return empty;
    }
    current_->RepeatSpeakerSwitch();
    skylanders::portal::Report report = current_->Read();
    // The answers to the commands replayed for a portal plugged back in aren't the game's: R's,
    // then A's (sent once R is answered, as the game does it). Within a second only, so an answer the
    // game waits for itself is never kept from it.
    const auto now = std::chrono::steady_clock::now();
    if (hide_ready_reply_ && now - replayed_at_ > std::chrono::seconds(1)) hide_ready_reply_ = false;
    if (hide_activate_reply_ && now - replayed_at_ > std::chrono::seconds(1)) hide_activate_reply_ = false;
    if (hide_speaker_reply_ && now - replayed_at_ > std::chrono::seconds(1)) hide_speaker_reply_ = false;
    if (hide_ready_reply_ && report[0] == 'R') {
      hide_ready_reply_ = false;
      if (have_activate_) {
        current_->Write(last_activate_);
        hide_activate_reply_ = true;
        replayed_at_ = now;
      }
      return skylanders::portal::Report{};
    }
    if (hide_activate_reply_ && report[0] == 'A') {
      hide_activate_reply_ = false;
      if (last_speaker_) {
        current_->Write(*last_speaker_);
        hide_speaker_reply_ = true;
        replayed_at_ = now;
      }
      return skylanders::portal::Report{};
    }
    if (hide_speaker_reply_ && report[0] == 'M') {
      hide_speaker_reply_ = false;
      return skylanders::portal::Report{};
    }
    ApplyAnnounceStep(report, phase_, added_reports_);
    return report;
  }

 private:
  void TryConnect() {
    std::lock_guard lock(g_open_mutex);
    if (g_mode_generation.load() != generation_) return;  // another mode took over: the portal is its
    current_ = SetUpUsbPortal();
    g_usb_portal.store(current_);
    if (current_) {
      retry_.Opened();
      phase_ = AnnouncePhase::kForceEmpty;
      added_reports_ = 0;
      // Plugged in (again) after the game set the portal up: a portal comes up switched off, and the
      // game, which didn't see it go, won't set it up again. Its last R, then its A, are sent for it.
      if (have_ready_) {
        current_->Write(last_ready_);
        hide_ready_reply_ = true;
        hide_activate_reply_ = hide_speaker_reply_ = false;
        replayed_at_ = std::chrono::steady_clock::now();
      }
      REXLOG_INFO("Portal: usb device connected{}", have_ready_ ? " (the game's set-up sent again)" : "");
      was_connected_ = true;
      return;
    }
    // No HID portal: maybe an Xbox 360 one on WinUSB. Once it is set, the XAM handler talks to it
    // directly and this object isn't asked any more until it fails.
    if (!g_xbox360.load()) {
      auto* x360 = new skylanders::portal::Xbox360Portal();  // never freed once published
      if (x360->IsOpen()) {
        g_xbox360.store(x360);
        REXLOG_INFO("Portal: Xbox 360 portal connected (WinUSB)");
      } else {
        delete x360;  // never published, so nothing else could have seen it
      }
    }
  }

  void MaybeReconnect() {
    if (current_ && !current_->SeemsDisconnected()) return;
    if (current_) {
      REXLOG_WARN("Portal: usb device appears to have been disconnected; will keep retrying");
      current_->CloseDevice();
      WithdrawUsbPortal(current_);
      current_ = nullptr;
      retry_.Failed();
    }
    const auto now = std::chrono::steady_clock::now();
    if (now - last_attempt_ < retry_.get()) return;  // rate-limit hid_open attempts
    last_attempt_ = now;
    TryConnect();
  }

  const uint32_t generation_ = g_mode_generation.load();  // made by SwitchPortalMode, after it raised the number
  RetryWait retry_;
  skylanders::portal::UsbPortal* current_ = nullptr;  // never freed when replaced, see file comment
  AnnouncePhase phase_ = AnnouncePhase::kForceEmpty;
  int added_reports_ = 0;
  std::chrono::steady_clock::time_point last_attempt_{};
  // Replug recovery (Core of Light #60): the game's last R, A and M, and which replies to hide.
  skylanders::portal::Report last_ready_{};
  skylanders::portal::Report last_activate_{};
  bool have_ready_ = false;
  bool have_activate_ = false;
  bool hide_ready_reply_ = false;
  bool hide_activate_reply_ = false;
  std::optional<skylanders::portal::Report> last_speaker_;
  bool hide_speaker_reply_ = false;
  std::chrono::steady_clock::time_point replayed_at_{};
  bool was_connected_ = false;
  uint8_t unplugged_counter_ = 0;
};

// portal_mode "hybrid" (portal/hybrid/real_portal_bridge.h). The bridge, its thread and the USB
// portal it drives live for the whole process like the portals; switching away stops the thread.
std::atomic<skylanders::portal::RealPortalBridge*> g_bridge{nullptr};
std::mutex g_arrived_mutex;
std::function<void(int)> g_arrived_handler;  // guarded by g_arrived_mutex
std::function<bool()> g_toy_rules_on;        // SetRealToyRules, guarded by it too
std::function<void(const std::vector<skylanders::portal::RealToy>&)> g_toy_judge;

// What the game talks to in hybrid mode: the software portal (with the same announce dance as
// TransitioningPortal), its light commands also going to the real portal.
class HybridPortal final : public skylanders::portal::PortalDevice {
 public:
  HybridPortal(skylanders::portal::SoftwarePortal* software,
               skylanders::portal::RealPortalBridge* bridge)
      : software_(software), bridge_(bridge) {}

  void Write(const skylanders::portal::Report& report) override {
    software_->Write(report);
    if (report[0] == 'C' || report[0] == 'J' || report[0] == 'L') bridge_->OnLight(report);
    if (report[0] == 'V') bridge_->OnLightModulation(report);  // the trap light by the sound (Core of Light #153)
    // The speaker switch also goes to the real portal: its answer says whether it has a speaker.
    if (report[0] == 'M') bridge_->OnSpeakerSwitch(report);
  }
  // The game's speaker sound: to the real portal's speaker when it has one (RouteHybridSpeakerPcm),
  // else to the PC as the software portal plays it.
  void WriteAudio(std::span<const int16_t> pcm) override {
    if (!RouteHybridSpeakerPcm(pcm)) software_->WriteAudio(pcm);
  }
  skylanders::portal::Report Read() override {
    skylanders::portal::Report report = software_->Read();
    ApplyAnnounceStep(report, phase_, added_reports_);
    return report;
  }

 private:
  skylanders::portal::SoftwarePortal* software_;
  skylanders::portal::RealPortalBridge* bridge_;
  AnnouncePhase phase_ = AnnouncePhase::kForceEmpty;
  int added_reports_ = 0;
};

// Drives the bridge every few milliseconds and keeps looking for the USB portal (once a second)
// while none is connected; ends when another portal mode takes over.
// A real Xbox 360 portal (WinUSB) for the hybrid bridge, which speaks reports: the portal's frames
// are a two-byte header and the report (xbox_frame.h). "Both" only ever looked for the HID portals
// (TrapTeamRecomp #22). Its own thread queues the answers, so Read never waits.
class Xbox360BridgeDevice final : public skylanders::portal::PortalDevice {
 public:
  explicit Xbox360BridgeDevice(skylanders::portal::Xbox360Portal* x360) : x360_(x360) {}

  void Write(const skylanders::portal::Report& report) override {
    std::array<uint8_t, skylanders::portal::kFrameSize> frame{};
    skylanders::portal::FrameFromReport(report, frame.data());
    x360_->Write(frame);
  }

  skylanders::portal::Report Read() override {
    std::array<uint8_t, skylanders::portal::kFrameSize> frame{};
    uint32_t bytes_read = 0;
    if (x360_->Read(frame, bytes_read) && bytes_read >= skylanders::portal::kFrameSize) {
      if (auto report = skylanders::portal::ReportFromFrame(frame.data())) return *report;
    }
    return {};
  }

  bool SeemsDisconnected() const { return x360_->SeemsDisconnected(); }

  // An Xbox 360 portal answers the speaker switch without the audio version, so any answer from it
  // means a speaker (RealPortalBridge).
  bool IsXbox360Portal() const override { return true; }
  void CloseDevice() { x360_->Close(); }

  // From the game's thread: one of its speaker frames (0B 17, G.726) for this portal. The bridge's
  // thread sends it (FlushSpeakerFrames), as it sends everything else here: Xbox360Portal's writes
  // are for one thread. At most kMaxSpeakerFrames wait (about half a second); the oldest go first.
  void QueueSpeakerFrame(std::span<const uint8_t> frame) {
    std::lock_guard<std::mutex> lock(speaker_mu_);
    if (speaker_frames_.size() >= kMaxSpeakerFrames) speaker_frames_.pop_front();
    speaker_frames_.emplace_back(frame.begin(), frame.end());
  }
  void FlushSpeakerFrames() {
    std::deque<std::vector<uint8_t>> frames;
    {
      std::lock_guard<std::mutex> lock(speaker_mu_);
      frames.swap(speaker_frames_);
    }
    for (const std::vector<uint8_t>& frame : frames) x360_->Write(frame);
  }

 private:
  static constexpr size_t kMaxSpeakerFrames = 64;  // 7.5 ms of sound each
  skylanders::portal::Xbox360Portal* x360_;
  std::mutex speaker_mu_;
  std::deque<std::vector<uint8_t>> speaker_frames_;
};

// The hybrid bridge's Xbox 360 portal while it has one (BridgeThread): the speaker frames go there.
std::atomic<Xbox360BridgeDevice*> g_hybrid_x360{nullptr};

// Hybrid mode, portal_audio "auto" and a real portal that answered the speaker switch as one with a
// speaker (TrapTeamRecomp #22): the game's speaker sound goes to that portal, as in usb mode, instead
// of the PC. "pc" keeps it on the PC, "off" drops it as before.
bool HybridSpeakerToPortal() {
  skylanders::portal::RealPortalBridge* bridge = g_bridge.load();
  return bridge && g_bridge_has_real.load() && bridge->RealHasSpeaker() && REXCVAR_GET(portal_audio) == "auto";
}

// A piece of the villain's voice: its peak well over the stream's own quiet. The game sends speaker frames all the
// time, silence between lines too, and how loud that decodes was never measured (code review 2026-12-04): the floor
// is the lowest peak of the last 256 pieces (about 2 s), a voice is over max(1500, 4 x floor), so a steady hiss can't
// keep the trap light on. Per thread (each speaker path feeds it from one thread).
static bool VoiceAudible(std::span<const int16_t> pcm) {
  thread_local int floor = 0, window_min = 1 << 30, pieces = 0;
  int peak = 0;
  for (const int16_t sample : pcm) peak = std::max(peak, sample < 0 ? -int(sample) : int(sample));
  window_min = std::min(window_min, peak);
  if (++pieces >= 256) {
    floor = window_min;
    window_min = 1 << 30;
    pieces = 0;
  }
  return peak > std::max(1500, 4 * floor);
}

bool HybridTrapLightFollowsVoice() {
  skylanders::portal::RealPortalBridge* bridge = g_bridge.load();
  return bridge && bridge->TrapLightFollowsVoice();
}

// The villain's voice for the Wii U style trap light (RealPortalBridge::OnVoice, Core of Light #153).
void HybridVoice(std::span<const int16_t> pcm) {
  if (HybridTrapLightFollowsVoice() && VoiceAudible(pcm)) g_bridge.load()->OnVoice(true);
}

// Decoded (or a game hook's) speaker PCM: to the bridge's HID portal at portal_speaker_volume. For
// an Xbox 360 portal it is taken but not played: that one gets the game's own frames instead.
bool RouteHybridSpeakerPcm(std::span<const int16_t> pcm) {
  // Every decoded piece, whether it plays on the PC or a HID portal's speaker. An Xbox 360 portal gets the game's own
  // frames (RouteHybridSpeakerFrame): g_voice_ear hears those.
  HybridVoice(pcm);
  if (!HybridSpeakerToPortal()) return false;
  if (skylanders::portal::UsbPortal* usb = g_usb_portal.load()) {
    // The portal's speaker took no sound (Core of Light #102): the usual way, the software portal's
    // sink on the PC.
    if (usb->SpeakerGaveUp()) return false;
    WritePortalAudioAtVolume(*usb, pcm);
    return true;
  }
  return g_hybrid_x360.load() != nullptr;
}

// The game's speaker frame, as it is, to the bridge's Xbox 360 portal.
bool RouteHybridSpeakerFrame(std::span<const uint8_t> frame) {
  Xbox360BridgeDevice* x360 = g_hybrid_x360.load();
  if (!x360 || !HybridSpeakerToPortal()) return false;
  x360->QueueSpeakerFrame(frame);
  return true;
}

void BridgeThread(skylanders::portal::RealPortalBridge* bridge, uint32_t generation) {
  skylanders::portal::UsbPortal* usb = nullptr;
  Xbox360BridgeDevice* x360 = nullptr;  // never freed, like every portal
  auto last_attempt = std::chrono::steady_clock::now() - std::chrono::seconds(60);
  RetryWait retry;
  while (g_mode_generation.load() == generation) {
    if (usb && usb->SeemsDisconnected()) {
      REXLOG_WARN("Hybrid portal: the USB portal seems unplugged; looking for it again");
      usb->CloseDevice();
      WithdrawUsbPortal(usb);
      usb = nullptr;  // never freed, like every portal
      retry.Failed();
    }
    if (x360 && x360->SeemsDisconnected()) {
      REXLOG_WARN("Hybrid portal: the Xbox 360 portal seems unplugged; looking for it again");
      x360->CloseDevice();
      x360 = nullptr;
      g_hybrid_x360.store(nullptr);
      retry.Failed();
    }
    if (!usb && !x360 && std::chrono::steady_clock::now() - last_attempt >= retry.get()) {
      last_attempt = std::chrono::steady_clock::now();
      std::lock_guard lock(g_open_mutex);
      if (g_mode_generation.load() != generation) break;  // another mode took over: the portal is its
      retry.Opened();
      usb = SetUpUsbPortal();
      g_usb_portal.store(usb);
      if (!usb) {
        // Not g_xbox360: that would send the game's frames to the portal past the bridge.
        auto* portal = new skylanders::portal::Xbox360Portal();
        if (portal->IsOpen()) {
          x360 = new Xbox360BridgeDevice(portal);
          g_hybrid_x360.store(x360);
          REXLOG_INFO("Hybrid portal: Xbox 360 portal found (WinUSB)");
        } else {
          delete portal;  // never published, so nothing else could have seen it
        }
      }
    }
    g_bridge_has_real.store(usb != nullptr || x360 != nullptr);
    if (usb) {
      bridge->Step(usb);
    } else {
      // The game's speaker frames first: sound waits for no reply.
      if (x360) x360->FlushSpeakerFrames();
      bridge->Step(x360);
    }
    // Waiting for a reply: poll again at once (a 4 ms sleep is ~15 ms on Windows' default timer, per
    // block of a figure being read; #62). Otherwise the status reports come every few milliseconds.
    if (bridge->Busy()) {
      std::this_thread::yield();
    } else {
      std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }
  }
  g_bridge_has_real.store(false);
  g_hybrid_x360.store(nullptr);
  bridge->Step(nullptr);  // takes the copies off
  if (x360) x360->CloseDevice();  // the next mode opens it anew
}

// Keeps a copy of a figure file before the game first saves over it in this run, and again when the
// last copy is 30 minutes old (the game writes several blocks a second while it plays, a copy each
// time would be far too many): Backups\Figures next to the figures folder in use, the newest
// portal::kFigureBackups per figure (portal/figure_file.h).
void BackUpBeforeFirstSave(const std::filesystem::path& file) {
  static std::mutex mutex;
  static std::map<std::filesystem::path, std::chrono::steady_clock::time_point> last_copy;
  const auto now = std::chrono::steady_clock::now();
  {
    std::lock_guard<std::mutex> lock(mutex);
    auto it = last_copy.find(file);
    if (it != last_copy.end() && now - it->second < std::chrono::minutes(30)) return;
    last_copy[file] = now;
  }
  // The figures folder in use (InstallPortal always sets it): the data folder's Figures normally,
  // a scripted run's own copy in a test, so a test never writes into the owner's data folder.
  const std::filesystem::path dir =
      skylanders::portal::FigureBackupDir(file, Utf8ToPath(REXCVAR_GET(portal_figures_dir)));
  const std::filesystem::path copy = skylanders::portal::BackUpFigureFile(file, dir);
  if (copy.empty()) {
    REXLOG_WARN("Portal: could not back up a figure file before saving it");
    std::lock_guard<std::mutex> lock(mutex);
    last_copy[file] = now - std::chrono::minutes(29);  // again in a minute
  } else {
    REXLOG_INFO("Portal: backed up a figure file before saving it (Backups\\Figures)");
  }
}

// Never freed: its thread runs until the program ends.
skylanders::portal::FigureSaver& Saver() {
  static auto* saver = new skylanders::portal::FigureSaver([](const std::filesystem::path& file) {
    return skylanders::portal::FigureBackupDir(file, Utf8ToPath(REXCVAR_GET(portal_figures_dir)));
  });
  return *saver;
}

// Says which figure files another game or program changed while this one had them: both states are kept, but only one of them is
// the figure from now on, and the player has to know where the other one is.
void TellChangedElsewhere() {
  for (const std::filesystem::path& file : Saver().TakeChangedElsewhere()) {
    REXLOG_WARN("Portal: a figure file was changed by another program while the game had the figure; one state is in the file, the "
                "other one among its backups");
    skylanders::NoteFigureChangedElsewhere(file);
  }
}

// What is still open with the figures' files: a refused save again, and saved ones onto the disk itself.
void WorkOnFigureFiles(bool all) {
  for (const std::filesystem::path& file : Saver().TryAgain(std::chrono::steady_clock::now(), all)) {
    REXLOG_INFO("Portal: a figure file took its changes after all");
    skylanders::NoteFigureSave(file, skylanders::portal::SaveFailure::kNone);
  }
  TellChangedElsewhere();
  for (const std::filesystem::path& file : Saver().TakeQuiet(std::chrono::steady_clock::now(), all)) {
    skylanders::portal::FlushFigureFile(file);
  }
}

// Beside the game, which stands while it saves: from the first save on.
void WakeFigureFileThread() {
  static auto* mutex = new std::mutex;
  static auto* wake = new std::condition_variable;
  static bool started = false, asked = false;  // under mutex
  {
    std::lock_guard lock(*mutex);
    asked = true;
    if (!started) {
      started = true;
      std::thread([] {
        for (;;) {
          {
            std::unique_lock lock(*mutex);
            wake->wait(lock, [] { return asked; });
            asked = false;
          }
          while (Saver().Busy()) {
            std::this_thread::sleep_for(std::chrono::milliseconds(500));
            WorkOnFigureFiles(false);
          }
        }
      }).detach();
    }
  }
  wake->notify_one();
}

// Builds a ready-to-use SoftwarePortal, wired the same way regardless of whether this is the
// startup portal or a live switch back into software mode from the F4 menu.
skylanders::portal::SoftwarePortal* SetUpSoftwarePortal() {
  auto* software = new skylanders::portal::SoftwarePortal();  // intentionally never freed, see below
  // The source path each slot's figure was loaded from (if any) is tracked by SoftwarePortal
  // itself, set atomically with the figure's data — see PlaceFigure's doc comment for why that
  // matters. This callback just saves whatever source it is handed.
  software->SetWriteCallback([](int slot, const skylanders::portal::WrittenFigure& data,
                                const std::optional<std::filesystem::path>& source) {
    // In hybrid mode a copy of a real figure also goes back onto the real one.
    if (skylanders::portal::RealPortalBridge* bridge = g_bridge.load()) {
      bridge->OnEmulatedWrite(slot, data);
    }
    if (!source) {
      // Not from a file: a co-op guest's figure goes back to the co-op add-on (network_figures.h).
      skylanders::NoteNetworkFigureWrite(slot, data);
      return;
    }
    BackUpBeforeFirstSave(*source);
    skylanders::portal::SaveError failure;
    // The game writes several blocks a second and stands while one is saved: a file that stays busy is waited for once.
    const int tries = skylanders::FigureSaveFailing(*source) ? 1 : 5;
    const bool saved = Saver().Save(*source, data, tries, &failure, std::chrono::steady_clock::now());
    WakeFigureFileThread();
    if (saved) {
      REXLOG_INFO("Portal: saved changes back to slot {}'s figure file", slot);
    } else {
      static constexpr const char* kWhat[] = {"no error", "no new file can be made in its folder", "the disk is full",
                                              "the file is read-only", "the file can't be replaced"};
      REXLOG_WARN("Portal: could not save changes back to slot {}'s figure file: {} (error {})", slot,
                  kWhat[static_cast<int>(failure.what)], failure.code);
    }
    skylanders::NoteFigureSave(*source, failure.what);
    TellChangedElsewhere();
  });
  // Trace-log every 'Q'/'W' figure block, matching UsbPortal's own research logging, so both
  // backends produce comparable "Portal figure research: ..." lines for the future offset
  // research phase (see docs/portal-protocol.md and figure_stats.h).
  software->SetResearchLogCallback([](const char* op, int slot, int block, const uint8_t* data,
                                      size_t n) {
    REXLOG_TRACE("Portal figure research: software slot {} block {} {} -> {}", slot, block, op,
                HexBytes(data, n));
  });
  if (REXCVAR_GET(portal_audio) != "off") {
    // Opened once and kept for the whole process, like the portals themselves.
    if (skylanders::SdlPortalAudioSink* sink = PcSpeakerSink()) software->SetAudioSink(sink);
  }
  return software;
}

// A live switch to the software or hybrid portal: the game's last R and A go to the new portal
// before the game polls it, so it is switched on like the one before and reports its figures. Their
// replies are taken off again here (every R and A gets exactly one): the game didn't ask. Nothing at
// startup, before the game has sent anything.
void ReplayGameSetup(skylanders::portal::SoftwarePortal* software) {
  const GameSetup setup = LastGameSetup();
  int replies = 0;
  for (const std::optional<skylanders::portal::Report>& command : {setup.ready, setup.activate}) {
    if (!command) continue;
    software->Write(*command);
    ++replies;
  }
  for (int i = 0; i < replies; ++i) software->Read();
  if (replies) REXLOG_INFO("Portal: the game's set-up sent again to the new portal");
}

// Which slots hold a figure from the figure editor (portal/edited_figures.h).
std::mutex g_edited_mutex;
std::set<int> g_edited_slots;

void NoteEditedFigure(int slot, bool edited) {
  bool any = false;
  {
    std::lock_guard lock(g_edited_mutex);
    if (edited) {
      g_edited_slots.insert(slot);
    } else {
      g_edited_slots.erase(slot);
    }
    any = !g_edited_slots.empty();
  }
  skylanders::SetEditedFigureOnPortal(any);
}

// The portal goes with everything on it: nobody takes its figures off, so the achievements would stay held.
void ForgetEditedFigures() {
  {
    std::lock_guard lock(g_edited_mutex);
    g_edited_slots.clear();
  }
  skylanders::SetEditedFigureOnPortal(false);
}

// Switches the active portal to `mode`, live -- called both once at startup and again every time
// the portal_mode cvar changes afterward (e.g. from the F4 Settings overlay). The previous
// PortalDevice, if any, is never freed: the game's hook thread reads g_portal via a fresh
// .load() on every single call rather than caching it (see XamPortalHandler above), so
// swapping which pointer it sees is already safe, but deleting the old object out from under a
// hook call that might still be mid-flight on it would not be -- the same reasoning that already
// kept every portal alive for the whole process before this function could ever be called twice.
// On failure (unknown mode, or USB requested but not found), logs a warning and leaves whatever
// was already active running, rather than dropping to no portal.
std::string g_running_mode;  // the portal_mode that runs, UI thread

void SwitchPortalMode(std::string_view mode_text) {
  const auto mode = skylanders::portal::ParsePortalMode(mode_text);
  if (!mode) {
    REXLOG_WARN("Unknown portal_mode '{}'; leaving the current portal active (use 'software', "
                "'usb', or 'none')",
                mode_text);
    return;
  }
  g_running_mode = std::string(mode_text);
  // The real portal is closed below while the bridge may be writing: a toy gets the save area it is at whole first.
  if (skylanders::portal::RealPortalBridge* bridge = g_bridge.load(); bridge && g_bridge_has_real.load()) {
    bridge->CloseAndWait(kToySaveLimit);
  }
  {
    // Whatever comes next, a running bridge stops (its thread sees the new number), and no one opens a portal for the
    // mode before any more.
    std::lock_guard lock(g_open_mutex);
    g_mode_generation.fetch_add(1);
    g_bridge.store(nullptr);
    // Only the USB mode looks for one (UsbHotPlugPortal); given back, or the hybrid mode couldn't open it.
    if (skylanders::portal::Xbox360Portal* x360 = g_xbox360.exchange(nullptr)) x360->Close();
    DropUsbPortal();  // the next mode opens it anew
  }
  ForgetEditedFigures();
  if (*mode == skylanders::portal::PortalMode::kNone) {
    g_portal.store(nullptr);
    g_software_portal.store(nullptr);
    g_usb_portal.store(nullptr);
    REXLOG_INFO("Portal: none");
    return;
  }
  if (*mode == skylanders::portal::PortalMode::kUsb) {
    // g_software_portal is null in this mode: it is a SoftwarePortal-only status handle (used by
    // GetSoftwarePortal() for the figure-picker overlay), and there is no software portal active.
    // Installed even if no device is found right now -- UsbHotPlugPortal keeps retrying on its
    // own (checked known Skylanders portal VID/PIDs), including for a device plugged in later;
    // it maintains g_usb_portal itself, pointing at a real connected device or null, never a
    // failed/abandoned one. REXLOG_WARN("no USB portal found") intentionally isn't logged here
    // the way the old one-shot version of this branch did -- UsbHotPlugPortal would repeat that
    // warning every retry (once a second) while nothing is plugged in, which is not a real
    // problem worth spamming the log over.
    g_software_portal.store(nullptr);
    g_portal.store(new UsbHotPlugPortal(LastGameSetup()));  // never freed, see this function's comment
    REXLOG_INFO("Portal: usb");
    return;
  }

  skylanders::portal::SoftwarePortal* software = SetUpSoftwarePortal();
  software->HoldSwapperHalves(true);
  ReplayGameSetup(software);  // before anything can see it
  g_usb_portal.store(nullptr);
  g_software_portal.store(software);
  if (*mode == skylanders::portal::PortalMode::kHybrid) {
    // Copies of the real figures are backed up next to the menu's figure files.
    const std::string dir_utf8 = REXCVAR_GET(portal_figures_dir);
    skylanders::portal::RealPortalBridge::Options options;
    if (!dir_utf8.empty()) options.backup_dir = Utf8ToPath(dir_utf8) / "real";
    options.log = [](const std::string& text) { REXLOG_INFO("{}", text); };
    options.on_backup_in_use = [](const std::string& name) { skylanders::NoteRealToyLeftOut(name); };
    options.save_file = [](const std::filesystem::path& file, const skylanders::portal::FigureData& data) {
      const bool saved = Saver().Put(file, data, std::chrono::steady_clock::now());
      WakeFigureFileThread();
      return saved;
    };
    options.on_save = [](const std::string& name, bool saved) { skylanders::NoteRealToySave(name, saved); };
    options.trap_light_like_wiiu = [] { return REXCVAR_GET(portal_trap_light) == "wiiu"; };
    options.sound_on_portal = [] {
      skylanders::portal::UsbPortal* usb = g_usb_portal.load();
      return HybridSpeakerToPortal() && !(usb && usb->SpeakerGaveUp());
    };
    options.on_arrived = [](int slot) {
      std::function<void(int)> handler;
      {
        std::lock_guard lock(g_arrived_mutex);
        handler = g_arrived_handler;
      }
      if (handler) handler(slot);
    };
    options.gate_on = [] {
      std::lock_guard lock(g_arrived_mutex);
      return g_toy_rules_on && g_toy_rules_on();
    };
    options.on_toys = [](const std::vector<skylanders::portal::RealToy>& toys) {
      std::function<void(const std::vector<skylanders::portal::RealToy>&)> judge;
      {
        std::lock_guard lock(g_arrived_mutex);
        judge = g_toy_judge;
      }
      if (judge) judge(toys);
    };
    auto* bridge = new skylanders::portal::RealPortalBridge(software, std::move(options));
    g_bridge.store(bridge);
    g_portal.store(new HybridPortal(software, bridge));  // never freed, see this function's comment
    std::thread(BridgeThread, bridge, g_mode_generation.load()).detach();
    REXLOG_INFO("Portal: hybrid (portal menu and real portal)");
    return;
  }
  g_portal.store(new TransitioningPortal(software));  // never freed, see this function's comment
  REXLOG_INFO("Portal: software");
}

}  // namespace

namespace skylanders {

namespace {
// What UseSharedDataFolder did, for the log (it runs before logging starts).
std::string g_data_folder_note;
// What UseSharedDataFolder settled on (SharedUserDataRoot).
std::filesystem::path g_shared_user_data_root;

// What RemoveFigureFromSlot took off each slot last (TakenOffFrom).
std::mutex g_taken_off_mutex;
std::map<int, TakenOffFigure> g_taken_off;
uint64_t g_taken_off_count = 0;

// What keeps the data folder from being used (DataFolderProblem).
std::string g_data_folder_problem;

// A title update's own folder beside a --user_data_root (Core of Light's profiles, portable data and a moved
// Documents all pass one): "<that folder> Update" (code review 2026-12-15: the update's saves went into the game's).
std::filesystem::path UpdateFolderBeside(const std::filesystem::path& user_data_root) {
  std::error_code ec;
  // Absolute: "." has no folder beside it (a drive root has none either: the copy refuses that, inside itself).
  std::filesystem::path given = std::filesystem::absolute(user_data_root, ec).lexically_normal();
  if (ec) given = user_data_root.lexically_normal();
  if (!given.has_filename()) given = given.parent_path();
  return given.parent_path() / std::filesystem::path(given.filename().u8string() + u8" Update");
}

// A title update's own folder `target`, filled once from the game's `from` (which stays as it is, with no note). A
// failed copy leaves the target unused (CopyFolderVerified: no folder, or on Linux only the claim's lock) and stops
// the game (DataFolderProblem): the update's saves never go into the game's folder, and the next start copies again.
void SettleUpdateFolder(std::filesystem::path& user_data_root, std::filesystem::path& cache_root,
                        const std::filesystem::path& from, const std::filesystem::path& target) {
  namespace fs = std::filesystem;
  std::error_code ec;
  if (UnusedFolder(target) && fs::is_directory(from, ec) && !fs::is_empty(from, ec)) {
    const CopyResult copy = CopyFolderVerified(from, target);
    if (!copy.ok) {
      g_data_folder_problem = "Could not copy your saves from " + Utf8Path(from) + " to " + Utf8Path(target) +
                              ", the title update's own folder (" + copy.error +
                              ").\nFree some space or allow writing to that folder, then start again.";
      g_shared_user_data_root = target;
      return;
    }
    g_data_folder_note = "Data folder: " + Utf8Path(target) + ", the title update's own, copied from " +
                         Utf8Path(from) + " (" + std::to_string(copy.files) +
                         " files); that one stays the game's without the update";
  } else {
    g_data_folder_note = "Data folder: " + Utf8Path(target) + ", the title update's own";
  }
  fs::create_directories(target, ec);
  user_data_root = target;
  g_shared_user_data_root = target;
  if (REXCVAR_GET(cache_root).empty()) cache_root = target / "cache";
}

// UseSharedDataFolder's choice of the folder; g_shared_user_data_root is the one this run uses on every way out.
void SettleDataFolder(std::filesystem::path& user_data_root, std::filesystem::path& cache_root,
                      std::string_view game, std::string_view copy_from) {
  namespace fs = std::filesystem;
  if (!REXCVAR_GET(user_data_root).empty() && !copy_from.empty()) {
    // The launcher asking for the settings pages: nothing is copied or created (as below).
    if (SettingsSchemaRequested()) {
      g_shared_user_data_root = UpdateFolderBeside(user_data_root);
      return;
    }
    SettleUpdateFolder(user_data_root, cache_root, user_data_root, UpdateFolderBeside(user_data_root));
    return;
  }
  if (!REXCVAR_GET(user_data_root).empty()) {
    g_data_folder_note = "Data folder: " + Utf8Path(user_data_root) + " (--user_data_root)";
    g_shared_user_data_root = user_data_root;
    return;
  }
  // A title update's exe copies the game's own folder in the same data folder, which stays in use (copy_from).
  const bool sibling_copy = !copy_from.empty();
  const fs::path old_dir = user_data_root;
  const fs::path target = DataFolder() / fs::path(std::u8string(game.begin(), game.end()));
  // The launcher asking for the settings pages needs no user data: nothing is copied or created
  // then. It still says where the data folder is, so the schema lists the mods in its mods folder
  // (F4 > Mods rows; without it the launcher's card for the game had none).
  if (SettingsSchemaRequested()) {
    g_shared_user_data_root = target;
    return;
  }
  // The title update's own folder beside the game's in the data folder (the game's own is on a portable stick too).
  if (sibling_copy) {
    SettleUpdateFolder(user_data_root, cache_root, DataFolder() / fs::path(std::u8string(copy_from.begin(), copy_from.end())),
                       target);
    return;
  }
  // Portable data (data_folder.h): a PC the stick visits keeps its own old folder.
  const bool portable = !PortableFolder().empty();
  std::error_code ec;
  // (UnusedFolder: on Linux the claim has made the folder with its lock file already.)
  if (!portable && UnusedFolder(target) && fs::is_directory(old_dir, ec) && !fs::is_empty(old_dir, ec)) {
    const CopyResult copy = CopyFolderVerified(old_dir, target);
    if (!copy.ok) {
      g_data_folder_note = "Data folder: could not copy " + Utf8Path(old_dir) + " to " + Utf8Path(target) +
                           " (" + copy.error + "); the old folder stays in use";
      g_shared_user_data_root = old_dir;
      return;
    }
    WriteMovedNote(old_dir, target);
    g_data_folder_note = "Data folder: " + Utf8Path(target) + ", copied from " + Utf8Path(old_dir) + " (" +
                         std::to_string(copy.files) + " files, " + std::to_string(copy.bytes / 1024) +
                         " KB); the old folder stays until Core of Light asks";
  } else {
    g_data_folder_note = "Data folder: " + Utf8Path(target);
  }
  fs::create_directories(target, ec);
  user_data_root = target;
  g_shared_user_data_root = target;
  if (REXCVAR_GET(cache_root).empty()) cache_root = target / "cache";
}
}  // namespace

void UseSharedDataFolder(std::filesystem::path& user_data_root, std::filesystem::path& cache_root,
                         std::string_view game) {
  UseSharedDataFolder(user_data_root, cache_root, game, {});
}

void UseSharedDataFolder(std::filesystem::path& user_data_root, std::filesystem::path& cache_root,
                         std::string_view game, std::string_view copy_from) {
  // One copy of the game per data folder (one_copy_guard.h): a second one ends here, before SettleDataFolder writes
  // anything (code review 2026-12-14: on the first start after the folder move two copies started together both
  // copied the old folder into the new one). The claim's folder is the one the run settles on: --user_data_root, or
  // the shared data folder's game folder (also when its copy fails and the run falls back to the old folder: both
  // copies name the same one).
  namespace fs = std::filesystem;
  // (A title update's exe with --user_data_root: the folder beside it, UpdateFolderBeside.)
  const bool given = !REXCVAR_GET(user_data_root).empty();
  KeepOneCopy(given && !copy_from.empty() ? UpdateFolderBeside(user_data_root)
              : given                    ? user_data_root
                                         : DataFolder() / fs::path(std::u8string(game.begin(), game.end())),
              game);
  SettleDataFolder(user_data_root, cache_root, game, copy_from);
}

const std::string& DataFolderProblem() { return g_data_folder_problem; }

const std::filesystem::path& SharedUserDataRoot() { return g_shared_user_data_root; }

std::filesystem::path SharedFiguresDir(const std::filesystem::path& user_data_root) {
  namespace fs = std::filesystem;
  if (!g_data_folder_note.empty()) {
    REXLOG_INFO("{}", g_data_folder_note);
    g_data_folder_note.clear();
  }
  const fs::path old_dir = user_data_root / "figures";
  if (user_data_root.parent_path().empty()) return old_dir;
  const fs::path shared = SharedBase(user_data_root) / "Figures";
  std::error_code ec;
  fs::create_directories(shared, ec);
  if (ec) {
    REXLOG_WARN("Portal: cannot create the shared figures folder {} ({}); using {}",
                Utf8Path(shared), ec.message(), Utf8Path(old_dir));
    return old_dir;
  }
  const fs::path note = old_dir / "MOVED_TO_SHARED_FOLDER.txt";
  if (!fs::is_directory(old_dir, ec) || fs::exists(note, ec)) return shared;
  size_t copied = 0, kept = 0, failed = 0;
  for (auto it = fs::recursive_directory_iterator(old_dir, ec);
       !ec && it != fs::recursive_directory_iterator(); it.increment(ec)) {
    std::error_code file_ec;
    if (!it->is_regular_file(file_ec)) continue;
    const fs::path dest = shared / fs::relative(it->path(), old_dir, file_ec);
    if (file_ec) {
      ++failed;
      continue;
    }
    if (fs::exists(dest, file_ec)) {
      ++kept;  // the shared folder's own version wins
      continue;
    }
    fs::create_directories(dest.parent_path(), file_ec);
    if (fs::copy_file(it->path(), dest, file_ec)) {
      ++copied;
    } else {
      ++failed;
    }
  }
  if (failed) {
    // Without the note the next start tries again.
    REXLOG_WARN("Portal: copied {} figure files from {} into {}, {} could not be copied", copied,
                Utf8Path(old_dir), Utf8Path(shared), failed);
    return shared;
  }
  std::ofstream(note) << "These figures were copied to the folder every game now shares:\n"
                      << Utf8Path(shared) << "\nThis folder is the old copy and is no longer used.\n\n"
                      << "Diese Figuren wurden in den Ordner kopiert, den jetzt alle Spiele nutzen:\n"
                      << Utf8Path(shared)
                      << "\nDieser Ordner ist die alte Kopie und wird nicht mehr benutzt.\n";
  REXLOG_INFO("Portal: copied {} figure files from {} into the shared folder {} ({} were already "
              "there)",
              copied, Utf8Path(old_dir), Utf8Path(shared), kept);
  return shared;
}

void InstallPortal(const std::filesystem::path& default_figures_dir) {
  // After F4's "Spiel neu starten": the old game first closes its saves and figure files.
  WaitForRestartedInstance();
  if (REXCVAR_GET(portal_figures_dir).empty()) {
    std::error_code ec;
    std::filesystem::create_directories(default_figures_dir, ec);
    const auto u8 = default_figures_dir.u8string();
    REXCVAR_SET(portal_figures_dir, std::string(reinterpret_cast<const char*>(u8.data()), u8.size()));
  }

  StartSharedProgress();
  SwitchPortalMode(REXCVAR_GET(portal_mode));
  WatchForWindowsShutdown();
  // portal_audio = "pc": the PC's speaker stream opens now, as the software portal's does, not on the
  // game's thread at the first word a trapped villain says (opening an audio device takes a moment).
  if (REXCVAR_GET(portal_audio) == "pc") PcSpeakerSink();

  // The startup-only --portal_figure/--portal_test_figure flags only make sense once, for the
  // portal this process actually boots into -- a later live switch back to software mode starts
  // empty, same as if you'd launched straight into it (see docs/architecture.md, "Figures").
  if (portal::SoftwarePortal* software = g_software_portal.load()) {
    const std::string figure_path = REXCVAR_GET(portal_figure);
    if (!figure_path.empty()) {
      if (!PlaceFigureFromFile(0, Utf8ToPath(figure_path))) {
        REXLOG_WARN("Portal: cannot load '{}' (it must be a regular file of exactly {} bytes); "
                    "running with an empty portal",
                    figure_path, portal::kFigureSize);
      }
    } else if (REXCVAR_GET(portal_test_figure)) {
      software->PlaceFigure(0, portal::FigureData{});
      REXLOG_WARN("Portal: placed an all-zero test figure in slot 0");
    }
  }

  // A co-op guest's own figure from the co-op add-on, when there is one (network_figures.h).
  skylanders::StartNetworkFigures();

  // Live-switch: whenever portal_mode changes after startup (e.g. from the F4 Settings overlay),
  // swap the active portal the same way. Registered once, here, at process lifetime -- never
  // unregistered, matching this project's existing "portal lives for the whole process" pattern.
  rex::cvar::RegisterChangeCallback(
      "portal_mode", [](std::string_view, std::string_view) {
        if (!skylanders::SettingsMenuOpen()) skylanders::ApplyPortalMode();
      });

  // Route the game's raw portal I/O here. Stays registered in every mode, including "none" (the
  // bridge then answers "device not connected"), so live portal_mode switches just work.
  rex::kernel::xam::RegisterNonControllerHandler(&g_xam_handler);
}

namespace {

// Extras > Max gold: the figure goes on with the most gold the games allow, in the bytes the game
// reads. The file only changes when the game saves, and BackUpBeforeFirstSave copies it before
// that, so its backups keep the gold it had. Only Skylanders: items, traps, vehicles, sidekicks
// keep no gold, and an Imaginators creation crystal's area isn't checked for it yet.
void FillGold(int slot, portal::FigureData& data) {
  const portal::SkylanderInfo* sky =
      portal::FindSkylander(portal::ReadFigureId(data), portal::ReadFigureVariant(data));
  if (!sky) return;
  for (std::string_view none : {"Items", "Traps", "Vehicles", "Vehicle Variants", "Sidekicks",
                                "Creation Crystals"}) {
    if (sky->category == none) return;
  }
  const auto stats = portal::ParseFigureStats(data);
  if (!stats) {
    // Never played (the portal menu's Create): no save area to put the gold in, so the one the game
    // writes at a figure's first save is made with it (Core of Light #193: a swap to such a figure
    // showed 0 gold). Imaginators' own figures use other keys: left alone.
    if (sky->game != "Imaginators" && portal::CreateFigureSaveArea(data, portal::kMaxFigureGold)) {
      REXLOG_INFO("Extras: full gold for slot {}'s figure (never played: its first save area made)", slot);
    }
    return;
  }
  if (stats->gold >= portal::kMaxFigureGold) return;
  if (portal::SetFigureGold(data, portal::kMaxFigureGold)) {
    REXLOG_INFO("Extras: full gold for slot {}'s figure (it had {})", slot, stats->gold);
  }
}

}  // namespace

namespace {

// A figure read from its file and ready for the portal, with all that takes time behind it.
struct ReadyFigure {
  int slot = -1;
  std::filesystem::path path;
  std::string name;  // for the log
  portal::FigureData data{}, in_file{};
  bool unsaved = false;
};

// Each refusal says why in the log (the dev kit's live 'place' only said "could not place", 2026-12-05: three
// different causes looked the same). Never the file's name or path: players share their logs, and both can hold their own name.
std::optional<ReadyFigure> MakeReady(portal::SoftwarePortal* software, int slot, const std::filesystem::path& path, bool share) {
  const std::string name = portal::FigureLogName(path);
  auto figure = portal::LoadFigureFile(path);
  // Saved by the game and refused by the file: that is the figure, not the older one in the file.
  const auto unsaved = Saver().Unsaved(path);
  if (unsaved) {
    REXLOG_INFO("Portal: '{}' goes on as the game saved it last; its file hasn't taken that yet", name);
    figure = unsaved;
    share = false;  // works on the file
  }
  if (!figure) {
    // Which of LoadFigureFile's refusals (review): no file, a folder, the wrong size, or a file of the right size it
    // couldn't read (another program holding it).
    std::error_code ec;
    const std::filesystem::file_status status = std::filesystem::status(path, ec);
    std::string why;
    if (ec && ec != std::errc::no_such_file_or_directory) {
      why = "can't look at it (" + ec.message() + ")";
    } else if (!std::filesystem::exists(status)) {
      why = "the file isn't there";
    } else if (!std::filesystem::is_regular_file(status)) {
      why = "it isn't a file";
    } else if (const uintmax_t size = std::filesystem::file_size(path, ec); !ec && size != 1024) {
      why = "not a figure file (" + std::to_string(size) + " bytes; a figure dump has 1024)";
    } else {
      why = "the file couldn't be read (another program may hold it)";
    }
    REXLOG_WARN("Portal: '{}' not placed: {}", name, why);
    return std::nullopt;
  }
  if (RealPortalHoldsBack(portal::RealPortalBridge::UidOf(*figure))) {
    REXLOG_WARN("Portal: '{}' not placed: its toy stands on the real portal", name);
    return std::nullopt;
  }
  if (share) {
    if (const auto shared = ShareBeforePlacing(path, software->FilesInUse())) figure = shared;
  }
  const portal::FigureData in_file = *figure;
  if (REXCVAR_GET(cheat_full_gold)) FillGold(slot, *figure);
  return ReadyFigure{slot, path, name, *figure, in_file, unsaved.has_value()};
}

}  // namespace

std::vector<int> PlaceFiguresFromFiles(const std::vector<std::pair<int, std::filesystem::path>>& figures, bool share) {
  // One at a time: between Shared progress' change of the file and the figure on its slot nobody else puts it on.
  static std::mutex placing;
  std::lock_guard placing_lock(placing);
  portal::SoftwarePortal* software = g_software_portal.load();
  if (!software) {
    REXLOG_WARN("Portal: no figure placed: the software portal isn't in use");
    return {};
  }
  std::vector<ReadyFigure> ready;
  for (const auto& [slot, path] : figures) {
    if (auto figure = MakeReady(software, slot, path, share)) ready.push_back(std::move(*figure));
  }
  // Nothing that takes time in between: a Swapper's halves have to reach the game together (SwapForceRecomp #92). Shared
  // progress looks through the figures folder for each half; done half by half, the bottom one came 0.2 s after the top, and
  // the game showed the two elements and then asked for a Skylander again.
  std::vector<bool> on;
  for (const ReadyFigure& figure : ready) on.push_back(software->PlaceFigure(figure.slot, figure.data, figure.path));
  std::vector<int> placed;
  for (size_t i = 0; i < ready.size(); ++i) {
    const ReadyFigure& figure = ready[i];
    if (!on[i]) {
      REXLOG_WARN("Portal: '{}' not placed in slot {}: the same file is on another slot, or there is no slot {}", figure.name,
                  figure.slot, figure.slot);
      continue;
    }
    // After it: a file another slot saves into is refused above, and it is that one's.
    if (!figure.unsaved) Saver().Loaded(figure.path, figure.in_file);
    placed.push_back(figure.slot);
  }
  if (!placed.empty()) {
    const auto edited = portal::ReadEditedFigures(Utf8ToPath(REXCVAR_GET(portal_figures_dir)));
    for (size_t i = 0; i < ready.size(); ++i) {
      if (on[i]) NoteEditedFigure(ready[i].slot, edited.contains(portal::EditedFigureKey(ready[i].data)));
    }
  }
  return placed;
}

bool PlaceFigureFromFile(int slot, const std::filesystem::path& path, bool share) {
  return !PlaceFiguresFromFiles({{slot, path}}, share).empty();
}

void SaveFigureFilesNow() { WorkOnFigureFiles(true); }

void ApplyPortalMode() {
  if (REXCVAR_GET(portal_mode) == g_running_mode) return;
  static std::atomic<bool> waits{false};
  if (waits.exchange(true)) return;  // chosen anew meanwhile: the one that waits takes the mode as it is then
  // The menu's figures go with the portal they are on, so the game writes the gold and experience it still has for them first,
  // up to 30 seconds' worth. Until then the old portal stays as it is. A toy on the real portal isn't asked for, as everywhere;
  // what it was sent so far gets through in SwitchPortalMode.
  AfterFigureSaves("the portal mode changes, every figure from the menu", [] {
    waits.store(false);
    const std::string mode = REXCVAR_GET(portal_mode);
    if (mode == g_running_mode) return;
    SaveFigureFilesNow();
    SwitchPortalMode(mode);
  });
}

void FinishRealToySaves(bool hurry) {
  portal::RealPortalBridge* bridge = g_bridge.load();
  if (bridge && g_bridge_has_real.load() && !bridge->CloseAndWait(kToySaveLimit, hurry ? kToySaveLimit : kToySaveLongest)) {
    REXLOG_WARN("Hybrid portal: closing without waiting any longer for the toy's save");
  }
}

void TurnRealPortalLightsOff() {
  // Automatic: the bridge forgets the game's lights first, so none it still holds goes out after.
  if (portal::RealPortalBridge* bridge = g_bridge.load()) bridge->DropLights();
  portal::UsbPortal* usb = g_usb_portal.load();
  if (!usb) return;
  if (const int lights = usb->LightsOff(); lights > 0) {
    REXLOG_INFO("Portal: the real portal's lights off on closing ({} the game had set)", lights);
  }
}

bool RemoveFigureFromSlot(int slot) {
  portal::SoftwarePortal* software = g_software_portal.load();
  if (!software) return false;
  std::optional<portal::FigureData> data = software->Figure(slot);
  std::optional<std::filesystem::path> path = software->Source(slot);
  if (!software->RemoveFigure(slot)) return false;
  NoteEditedFigure(slot, false);
  if (data) {
    std::lock_guard lock(g_taken_off_mutex);
    g_taken_off[slot] = {slot, ++g_taken_off_count, std::move(path), *data};
  }
  return true;
}

std::optional<TakenOffFigure> TakenOffFrom(int slot) {
  std::lock_guard lock(g_taken_off_mutex);
  const auto it = g_taken_off.find(slot);
  if (it == g_taken_off.end()) return std::nullopt;
  return it->second;
}

std::optional<std::filesystem::path> CreateFigureFile(const portal::SkylanderInfo& sky) {
  const std::string dir_utf8 = REXCVAR_GET(portal_figures_dir);
  if (dir_utf8.empty()) return std::nullopt;

  const std::filesystem::path game_dir = Utf8ToPath(dir_utf8) / std::string(sky.game);
  std::error_code ec;
  std::filesystem::create_directories(game_dir, ec);
  if (ec) return std::nullopt;

  const std::filesystem::path path = portal::UniqueFigurePath(game_dir, sky.name);
  portal::FigureData data = portal::CreateBlankFigure(sky.id, sky.variant);
  // A Spyro's Adventure chase figure comes as it leaves its pack: level 5, 2100 gold (Core of Light #215). Without
  // that save area (crypto failed) it is still a good blank figure, as before.
  if (portal::IsMadeChaseTwin(&sky) &&
      !portal::CreateFigureSaveArea(data, portal::kChaseStartGold, portal::kChaseStartXp)) {
    REXLOG_WARN("Portal menu: {} made without its level 5 and gold", sky.name);
  }
  if (!portal::SaveFigureFileAtomic(path, data)) return std::nullopt;
  REXLOG_INFO("Portal menu: made a new, empty figure file for {}", sky.name);
  return path;
}

bool CreateAndPlaceFigure(int slot, const portal::SkylanderInfo& sky) {
  if (!g_software_portal.load()) return false;
  const std::optional<std::filesystem::path> path = CreateFigureFile(sky);
  return path && PlaceFigureFromFile(slot, *path);
}

std::optional<std::filesystem::path> CreateVillainTrapFile(uint16_t trap_id, uint16_t trap_variant,
                                                           const portal::TrapVillain& villain) {
  const std::string dir_utf8 = REXCVAR_GET(portal_figures_dir);
  if (dir_utf8.empty()) return std::nullopt;
  const auto data = portal::CreateTrapWithVillain(trap_id, trap_variant, villain);
  if (!data) return std::nullopt;

  const std::filesystem::path game_dir = Utf8ToPath(dir_utf8) / "Trap Team";
  std::error_code ec;
  std::filesystem::create_directories(game_dir, ec);
  if (ec) return std::nullopt;

  const std::filesystem::path path = portal::UniqueFigurePath(game_dir, villain.name);
  if (!portal::SaveFigureFileAtomic(path, *data)) return std::nullopt;
  return path;
}

bool CreateAndPlaceVillainTrap(int slot, const portal::TrapVillain& villain) {
  if (!g_software_portal.load()) return false;
  const uint16_t trap_variant = portal::DefaultTrapVariant(villain.trap_id);
  if (!trap_variant) return false;
  const std::optional<std::filesystem::path> path = CreateVillainTrapFile(villain.trap_id, trap_variant, villain);
  return path && PlaceFigureFromFile(slot, *path);
}

portal::SoftwarePortal* GetSoftwarePortal() { return g_software_portal.load(); }

float PortalSpeakerLevel() {
  skylanders::SdlPortalAudioSink* sink = g_speaker_sink.load();
  return sink && g_software_portal.load() ? sink->Level() : 0.0f;
}

std::vector<uint32_t> RealPortalUids() {
  portal::RealPortalBridge* bridge = g_bridge.load();
  return bridge ? bridge->RealUids() : std::vector<uint32_t>{};
}

bool IsRealPortalCopy(int slot) {
  portal::RealPortalBridge* bridge = g_bridge.load();
  return bridge && bridge->IsCopySlot(slot);
}

bool RealPortalHoldsBack(uint32_t uid) {
  portal::RealPortalBridge* bridge = g_bridge.load();
  return bridge && bridge->HoldsBack(uid);
}

void SetRealFigureArrivedHandler(std::function<void(int slot)> handler) {
  std::lock_guard lock(g_arrived_mutex);
  g_arrived_handler = std::move(handler);
}

void SetRealToyRules(std::function<bool()> on, std::function<void(const std::vector<portal::RealToy>& toys)> judge) {
  std::lock_guard lock(g_arrived_mutex);
  g_toy_rules_on = std::move(on);
  g_toy_judge = std::move(judge);
}

void AnswerRealToys(const std::vector<portal::ToyVerdict>& verdicts) {
  if (portal::RealPortalBridge* bridge = g_bridge.load()) bridge->Answer(verdicts);
}

portal::UsbPortal* GetUsbPortal() { return g_usb_portal.load(); }

bool RealPortalConnected() {
  return g_usb_portal.load() != nullptr || g_xbox360.load() != nullptr || g_bridge_has_real.load();
}

std::optional<portal::FigureData> ReadRealFigureBlocks(int slot) {
  portal::UsbPortal* usb = g_usb_portal.load();
  if (!usb) return std::nullopt;
  return usb->CachedFigureData(slot);
}

bool DumpRealFigureToFile(int slot, std::filesystem::path* saved_path, std::string* error) {
  auto Fail = [&](std::string_view msg) {
    if (error) *error = std::string(msg);
    return false;
  };

  portal::UsbPortal* usb = g_usb_portal.load();
  if (!usb) return Fail("no active USB portal");

  const std::string dir_utf8 = REXCVAR_GET(portal_figures_dir);
  if (dir_utf8.empty()) return Fail("no figures folder set (portal_figures_dir)");

  std::string dump_error;
  auto data = usb->DumpFigure(slot, &dump_error);
  if (!data) return Fail(dump_error);

  const uint16_t id = portal::ReadFigureId(*data);
  const uint16_t variant = portal::ReadFigureVariant(*data);
  const auto* sky = portal::FindSkylander(id, variant);
  const std::string game = sky ? std::string(sky->game) : std::string();
  const std::string name =
      sky ? std::string(sky->name)
          : "Unknown id" + std::to_string(id) + " variant" + std::to_string(variant);

  const std::filesystem::path dir = game.empty() ? Utf8ToPath(dir_utf8) : Utf8ToPath(dir_utf8) / game;
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  if (ec) return Fail("could not create the figures folder");

  const std::filesystem::path path = portal::UniqueFigurePath(dir, name);
  if (!portal::SaveFigureFileAtomic(path, *data)) return Fail("could not save the dump file");

  if (saved_path) *saved_path = path;
  return true;
}

}  // namespace skylanders

namespace skylanders {

void SubmitSpeakerPcm(std::span<const int16_t> pcm) {
  g_speaker_pcm_tap.store(true);
  // Hybrid mode with a real portal that has a speaker: there (TrapTeamRecomp #22), not the PC.
  if (RouteHybridSpeakerPcm(pcm)) return;
  if (portal::SoftwarePortal* software = g_software_portal.load()) software->WriteAudio(pcm);
}

void RegisterPortalOverlay(rex::ui::ImGuiDrawer* drawer) {
  static std::unique_ptr<PortalOverlayDialog> overlay;  // UI thread only
  // Developer tool: figure files, USB figure dumps, any slot. Players use the portal menu
  // (portal_menu.h, F6 and the controller open button).
  rex::ui::RegisterBind("bind_portal_overlay", "F8", "Toggle the portal developer tools", [drawer] {
    if (overlay) {
      overlay.reset();
    } else {
      overlay = std::make_unique<PortalOverlayDialog>(drawer);
    }
  });
}

}  // namespace skylanders
