#include "portal/hybrid/real_portal_bridge.h"

#include <algorithm>
#include <cctype>
#include <cstdio>
#include <initializer_list>
#include <system_error>
#include <utility>

#include "portal/audio.h"
#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal_rex/utf8_path.h"

namespace skylanders::portal {

namespace {

// How long the real portal gets to answer a block read or write before it is asked again.
// Close: a save whose last block arrived less than this ago is on its way (two tries of one block fit in).
constexpr std::chrono::milliseconds kStillArriving{1000};
constexpr auto kReplyTimeout = std::chrono::milliseconds(250);
// Speaker switches in a row a portal that answered one before may leave unanswered before it counts as speakerless.
constexpr int kSpeakerMissesAllowed = 3;
// After a light the games wait so long before the next command for a toy ("LED settle time" in their portal settings).
constexpr auto kLightSettles = std::chrono::milliseconds(40);
// A block read, refused or unanswered, is tried this often (Options::read_retry_pause apart) before
// the figure is given up: a figure just put on, or one not lying flat, can't be read for a moment.
// With 3 quick tries a figure put back after a swap was given up at once and then ignored until it
// was lifted off and put on again (TrapTeamRecomp #22, an Xbox 360 portal).
constexpr int kReadAttempts = 12;
// A toy's copy goes onto the emulated portal once this many of its blocks are read (0 to 7: its
// identity and the first sector), so a toy that only touched the portal for a moment, or bounced back
// on, isn't shown to the game (TheBiemGamer's number, from his portal, Core of Light #62).
constexpr int kEarlyBlocks = 8;
// Options::on_toys: the rules are asked again this often while toys stand there.
constexpr auto kGateLook = std::chrono::milliseconds(500);
// A toy refused while the game has it goes off once the game hasn't written to it for kQuiet, and not before that long
// after the refusal (a save is several blocks, and may come late); after kLeaveLimit in any case. Time in which the game
// waits for a block of a toy doesn't count: its writes wait behind that.
constexpr auto kQuiet = std::chrono::milliseconds(500);
constexpr auto kLeaveLimit = std::chrono::seconds(3);
// Blocks 0 and 1 whose checksum is wrong are read again this often.
constexpr int kHeaderTries = 3;
// The light: at most this often.
constexpr auto kLightInterval = std::chrono::milliseconds(100);
// Options::trap_light_like_wiiu: how long the trap light keeps a copied side light after the game's last step. The
// Xbox 360 game's summon and talk flashes are four or five steps 50 ms apart, then the side lights go back to their
// slow fades (Core of Light #153, a player's log); two seconds come close to a villain's line on the Wii U.
constexpr auto kTrapFlash = std::chrono::milliseconds(2000);
// The Wii U's trap light fades in when the villain starts talking and out in a pause between its lines (a player's
// clips of his Wii U, Core of Light #153, 2026-12-03): up over kTrapFadeIn at a flash after a dark spell, down over
// kTrapFadeOut once kTrapFlash has passed since the last step. The portal gets the light at most every kLightInterval,
// so these are a few steps each.
constexpr auto kTrapFadeIn = std::chrono::milliseconds(200);
// The fade in starts at this much of full: from 0 the first step was as good as dark and the next one came a
// kLightInterval later, so the light looked late against the voice (the same player, 2026-12-15).
constexpr double kTrapFadeFrom = 0.5;
constexpr auto kTrapFadeOut = std::chrono::milliseconds(600);
// OnVoice: how long the trap light stays full after the voice's last audible piece, before kTrapFadeOut. Short: the
// Wii U's light goes down in the pauses between a villain's lines, and the voice says exactly when it talks. 300 ms,
// not 500: the player with the Wii U wants the fade as soon as the talking ends (Core of Light #153, 2026-12-04).
constexpr auto kVoiceHold = std::chrono::milliseconds(300);
// While the voice was heard this recently, the game's side light steps (which come along with a line) hold the trap
// light only kVoiceHold instead of kTrapFlash: the voice decides when it goes down. Before, a line with both kept the
// light up to two seconds after the villain had finished (the same player, 2026-12-04).
constexpr auto kVoiceLeads = std::chrono::seconds(3);
// The trap light's key in lights_: command L, side byte 1.
constexpr uint16_t kTrapKey = uint16_t('L' << 8) | 1;
// The lights as the game sets them (OnLight), each light (command and side) on its own: at most one line per
// kLightLogStep for its value changes (going on or off always gets one), kTrapLightLines for the trap light (half a
// minute of a pulse) and kOtherLightLines for each other light, so a busy side light or fade can neither use up the
// trap light's lines nor hold back its steps (2026-12-01 review).
constexpr int kTrapLightLines = 600;
constexpr int kOtherLightLines = 200;
constexpr auto kLightLogStep = std::chrono::milliseconds(50);
// Reports handled per step: the real portal queues a status report every few milliseconds.
constexpr int kReportsPerStep = 16;
// Steps this far apart: the PC was too busy, and a toy taken off and another one put on may have gone unseen: blocks 0 and 1
// again before the next write. So far that it slept: every save's header too, on every toy.
constexpr auto kStall = std::chrono::milliseconds(250);
constexpr auto kSlept = std::chrono::milliseconds(1000);

// RealToy::placing: never one another bridge gave (a live portal_mode switch makes a new one).
uint64_t NextPlacing() {
  static std::atomic<uint64_t> last{0};
  return ++last;
}
// Of a light with a side byte (J, L): not dark.
bool Lit(const Report& light) { return light[2] || light[3] || light[4]; }

Report Make(std::initializer_list<uint8_t> bytes) {
  Report r{};
  std::copy(bytes.begin(), bytes.end(), r.begin());
  return r;
}

// Blocks the game may change on the real figure: not the tag's identity (0, 1) and not a sector
// trailer (every fourth block, the keys and access bits).
bool Writable(int block) { return block > 1 && block % 4 != 3; }

std::string Hex(uint32_t value) {
  char text[16];
  std::snprintf(text, sizeof(text), "%08X", value);
  return text;
}

}  // namespace

RealPortalBridge::RealPortalBridge(SoftwarePortal* emulated, Options options)
    : emulated_(emulated), options_(std::move(options)) {
  copy_slot_.fill(-1);
}

uint32_t RealPortalBridge::UidOf(const FigureData& data) {
  return uint32_t(data[0]) | (uint32_t(data[1]) << 8) | (uint32_t(data[2]) << 16) |
         (uint32_t(data[3]) << 24);
}

void RealPortalBridge::Log(const std::string& text) const {
  if (options_.log) options_.log(text);
}

void RealPortalBridge::DropPending() { pending_.reset(); }

// Ready first; activate once the ready is answered (Handle): a portal just plugged in can miss an A
// sent right after the R (Core of Light #62, TheBiemGamer), and then stays switched off.
void RealPortalBridge::SetUpPortal() {
  DropPending();
  wake_ = Wake::kReady;
  last_alive_ = Now();
  real_->Write(Make({'R'}));
}

void RealPortalBridge::LookAgain(int real_slot) {
  RealSlot& s = slots_[real_slot];
  s.recheck = true;
  if (s.save) s.save->Recheck();
}

void RealPortalBridge::LookAfterStall() {
  const Clock::time_point now = Now();
  const auto gap = last_step_ ? now - *last_step_ : Clock::duration::zero();
  last_step_ = now;
  if (gap <= kStall) return;
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (slots_[slot].phase == RealSlot::Phase::kEmpty) continue;
    if (gap > kSlept) {
      LookAgain(slot);
    } else if (slots_[slot].save) {
      slots_[slot].save->Doubt();
    }
  }
}

void RealPortalBridge::Step(PortalDevice* real) {
  if (closed_.load()) {
    for (const auto& say : std::exchange(later_, {})) say();
  }
  LookAfterStall();
  if (real != real_) {
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      if (slots_[slot].phase != RealSlot::Phase::kEmpty) Gone(slot, "the real portal went away");
    }
    real_ = real;
    DropPending();
    // Another portal (or none): whether it has a speaker is asked again.
    real_speaker_.store(false);
    speaker_known_ = -1;
    speaker_misses_ = 0;
    speaker_sent_on_ = false;
    trap_sent_lit_ = false;
    modulation_sent_.reset();
    {
      std::lock_guard lock(mu_);
      if (speaker_switch_) speaker_switch_due_ = true;
    }
    if (real_) {
      // Ready, then activate: the portal then reports its figures, each as "added".
      restart_logged_ = false;
      SetUpPortal();
      Log("Hybrid portal: real portal connected");
    }
  }
  const auto close = [&] {
    if (!closing_.load() || closed_.load()) return;
    if (!close_at_) {
      std::lock_guard lock(mu_);
      close_at_ = Now() + close_limit_;
      close_longest_ = Now() + close_longest_limit_;
    }
    bool writing = false;
    int arrived = 0;
    for (RealSlot& s : slots_) {
      if (!s.save) continue;
      s.save->Close();
      writing = writing || s.save->Writing();
      arrived += s.save->arrived();
    }
    if (arrived > close_arrived_) close_moved_ = Now();
    close_arrived_ = arrived;
    if (writing && (Now() < *close_at_ || (Now() < close_longest_ && Now() - close_moved_ < kStillArriving))) return;
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      if (slots_[slot].save) KeepUnsaved(slot);
    }
    {
      std::lock_guard lock(mu_);
      closed_.store(true);
    }
    closed_cv_.notify_all();
  };
  close();
  if (!real_) {
    Gate();  // no toys any more
    return;
  }
  if (closed_.load()) return;
  for (int i = 0; i < kReportsPerStep; ++i) {
    const Report report = real_->Read();
    if (report[0] == 0) break;
    Handle(report);
  }
  // No sign of an active portal for a while (it answered R but missed A, or lost power): set it up
  // again. A busy portal sends no status while it answers block reads, so those replies count too.
  if (Now() - last_alive_ > options_.restart_after) {
    if (!restart_logged_) {
      Log("Hybrid portal: the real portal isn't switched on; setting it up again");
      restart_logged_ = true;
    }
    // Whatever stands there now is announced anew, or not at all: is it still the same?
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      slots_[slot].state = 0;
      if (slots_[slot].phase != RealSlot::Phase::kEmpty) LookAgain(slot);
    }
    SetUpPortal();
    return;
  }
  if (pending_ && Now() - pending_->sent > kReplyTimeout) {
    const Command timed_out = *pending_;
    pending_.reset();
    if (timed_out.saving) {
      SaveRead(timed_out.slot, timed_out.block, nullptr);
    } else if (timed_out.cmd == 'Q') {
      const RealSlot::Phase phase = slots_[timed_out.slot].phase;
      if (phase == RealSlot::Phase::kReading || phase == RealSlot::Phase::kHeld || phase == RealSlot::Phase::kLoading ||
          phase == RealSlot::Phase::kDraining) {
        ReadMissed(timed_out.slot, "no answer");
      }
    } else if (timed_out.cmd == 'M') {
      // A portal from before Trap Team doesn't know the command: no speaker. One that answered it before keeps its
      // speaker and gets the switch again: a busy Trap Team portal misses an answer now and then (Core of Light #153,
      // 2026-12-05: about one switch in four, no reconnect), and each miss sent the game's speaker sound to the PC
      // until the next answer. The switch itself may be what got lost, so it goes out again; after
      // kSpeakerMissesAllowed in a row the portal has no speaker after all. Another portal, or the same one plugged in
      // again, is asked anew (above). The first answer missing (nothing known yet) gets one more try as well: the switch
      // goes out between a figure's reads now, when a busy portal misses most, and "no speaker" would put the next
      // switch behind the reads again (review 2026-12-15). A portal from before Trap Team pays 2 x kReplyTimeout once
      // per connection for it.
      const bool retry = (speaker_known_ == 1 && speaker_misses_ + 1 < kSpeakerMissesAllowed) ||
                         (speaker_known_ == -1 && speaker_misses_ == 0);
      if (retry) {
        ++speaker_misses_;
        if (speaker_known_ == 1 && speaker_misses_ == 1) {
          Log("Hybrid portal: the real portal missed an answer to the speaker switch; sending it again");
        }
        std::lock_guard lock(mu_);
        if (speaker_switch_) speaker_switch_due_ = true;
      } else {
        speaker_misses_ = 0;
        NoteSpeaker(false, "didn't answer the speaker switch");
      }
    }
  }
  TrackCopies();
  Gate();
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (slots_[slot].phase == RealSlot::Phase::kFinishing && !slots_[slot].removed) Finish(slot);
    if (slots_[slot].phase == RealSlot::Phase::kDraining) Drain(slot);
  }
  if (!pending_) SendNext();
}

void RealPortalBridge::Handle(const Report& report) {
  switch (report[0]) {
    case 0x52:  // ready answered: now activate
      last_alive_ = Now();
      if (wake_ == Wake::kReady) {
        wake_ = Wake::kActivate;
        real_->Write(Make({'A', 0x01}));
      }
      break;
    case 0x41:  // activate answered: the portal is on; its lights and the speaker switch again
      last_alive_ = Now();
      if (wake_ == Wake::kActivate && report[1] != 0) {
        wake_ = Wake::kActive;
        modulation_sent_.reset();  // Trap Team sends its V again after each R as well
        std::lock_guard lock(mu_);
        for (auto& [key, light] : lights_) light.second = true;
        if (speaker_switch_) speaker_switch_due_ = true;
      }
      break;
    case 0x4D: {  // speaker switch answered: 4D, its argument, the audio version
      last_alive_ = Now();
      if (!pending_ || pending_->cmd != 'M') break;
      pending_.reset();
      speaker_misses_ = 0;
      // Any answer to the speaker switch means a portal with a speaker. kAudioCapableVersion (01 19) is what the
      // emulated portal answers; real Trap Team portals answer without it: the Xbox 360 one 4D 01 00 00 switched on
      // and 4D 00 00 00 off (TrapTeamRecomp #22, 2026-11-14), a Wii/PS3 Trap Team portal 4D 01 00 00 too (Core of
      // Light #137, 2026-11-23: its sound went to the PC in Automatic). Portals from before Trap Team don't know the
      // command and don't answer it (the timeout above: "didn't answer the speaker switch"). SuperChargers and
      // Imaginators portals (no speaker) haven't been seen answering it yet: the bytes stay in the log for that case.
      const bool xbox = real_->IsXbox360Portal();
      char answer[80];
      std::snprintf(answer, sizeof(answer), "has a speaker (%sanswered %02X %02X %02X %02X)",
                    xbox ? "an Xbox 360 portal, " : "", report[0], report[1], report[2], report[3]);
      NoteSpeaker(true, answer);
      break;
    }
    case 0x53:
      // Until A is answered a status may be a stale one from a portal still on from an earlier run;
      // reading on it, the portal refused and the figure waited until it was lifted (#62).
      if (wake_ != Wake::kActive) break;
      if (report[6] != 0) last_alive_ = Now();
      HandleStatus(report);
      break;
    case 0x51: {  // a block read: 51, slot | 10 if a figure is there, block, 16 bytes
      last_alive_ = Now();
      if (!pending_ || pending_->cmd != 'Q') break;
      const int slot = report[1] & 0x0F;
      const int block = report[2];
      if (slot != pending_->slot || block != pending_->block) break;
      const bool saving = pending_->saving;
      pending_.reset();
      RealSlot& s = slots_[slot];
      if (saving) {
        SaveRead(slot, block, (report[1] & 0x10) ? report.data() + 3 : nullptr);
        break;
      }
      if (s.phase != RealSlot::Phase::kReading && s.phase != RealSlot::Phase::kHeld &&
          s.phase != RealSlot::Phase::kLoading && s.phase != RealSlot::Phase::kDraining) {
        break;
      }
      if (block >= int(kBlockCount) || s.read.test(size_t(block))) break;
      if (!(report[1] & 0x10)) {
        ReadMissed(slot, "the portal couldn't read it");
        break;
      }
      std::copy_n(report.begin() + 3, kBlockSize, s.data.begin() + block * kBlockSize);
      s.read.set(size_t(block));
      s.attempts = 0;
      if (s.phase == RealSlot::Phase::kReading) {
        bool early = true;
        for (int b = 0; b < kEarlyBlocks; ++b) early = early && s.read.test(size_t(b));
        if (early && !HeaderIsRight(s.data) && s.header_tries < kHeaderTries) {
          ++s.header_tries;
          s.read.reset(0).reset(1);
          s.retry_at = Now() + options_.read_retry_pause;
          break;
        }
        if (early && options_.gate_on && options_.gate_on()) {
          s.phase = RealSlot::Phase::kHeld;
          s.read_on = s.unsaved != nullptr;
          gate_due_ = true;
          std::lock_guard lock(mu_);
          uid_[slot] = UidOf(s.data);
          stands_[slot] = held_[slot] = true;
        } else if (early && (!s.unsaved || s.read.all())) {
          Place(slot);
        }
      } else if (s.phase == RealSlot::Phase::kHeld) {
        if (s.read.all()) gate_due_ = true;
      } else if (s.phase == RealSlot::Phase::kLoading) {
        Fill(slot, block);
      }
      if (s.phase == RealSlot::Phase::kLoading && s.read.all()) {
        s.phase = RealSlot::Phase::kFinishing;
        Finish(slot);
      }
      break;
    }
    case 0x57:  // a block write: 57, slot | 10 if it was written, block
      last_alive_ = Now();
      // Whatever it says: the games don't look at the flag either, the block is read back next.
      if (pending_ && pending_->cmd == 'W' && pending_->slot == (report[1] & 0x0F) && pending_->block == report[2]) {
        pending_.reset();
      }
      break;
    default:
      break;  // ready / activate replies and anything else
  }
}

void RealPortalBridge::HandleStatus(const Report& report) {
  const uint32_t states = uint32_t(report[1]) | (uint32_t(report[2]) << 8) |
                          (uint32_t(report[3]) << 16) | (uint32_t(report[4]) << 24);
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    const uint32_t state = (states >> (2 * slot)) & 0x03;
    const bool present = state == 0x01 || state == 0x03;  // ready or added; 2 is "removing"
    RealSlot& s = slots_[slot];
    if (present && s.phase == RealSlot::Phase::kEmpty) {
      s = RealSlot{};
      s.phase = RealSlot::Phase::kReading;
      s.seen = Now();
      s.placing = NextPlacing();
    } else if (!present && s.phase != RealSlot::Phase::kEmpty) {
      Gone(slot, "lifted off the real portal");
    } else if (state == 0x03 && s.state == 0x01) {
      // Added, though it stood there already: the report that it was gone got lost. The same toy or another one.
      if (s.phase == RealSlot::Phase::kFailed) {
        s = RealSlot{};
        s.phase = RealSlot::Phase::kReading;
        s.seen = Now();
        s.placing = NextPlacing();
      } else if (s.phase == RealSlot::Phase::kHeld) {
        Gone(slot, "was put on again");  // the rules judge what stands there now: read anew with the next report
      } else {
        LookAgain(slot);
      }
    }
    if (present) s.state = uint8_t(state);
  }
}

bool RealPortalBridge::SendSave(Clock::time_point now, bool leaving_only) {
  if (now - last_light_ < kLightSettles) return false;
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    RealSlot& s = slots_[slot];
    if (!s.save || (leaving_only && !s.Leaving())) continue;
    {
      std::lock_guard lock(mu_);
      if (changed_[slot]) {
        changed_[slot] = false;
        s.save->Want(written_[slot], wrote_[slot], changed_at_[slot]);
      }
    }
    const std::optional<ToySave::Command> next = s.save->Next(now);
    // The game may end at any moment from now on. What Next gives first after a new plan is always a read.
    if (s.save->TakePlan()) KeepUnsaved(slot, true);
    if (s.kept && !s.save->InArea()) KeepUnsaved(slot);
    SaveEvents(slot);
    if (!next) continue;
    // Never the identity blocks, a sector trailer or an Imaginators toy's signature, whatever the save says.
    if (next->write && (!Writable(next->block) || InSignature(s.data, next->block))) continue;
    Report report = Make({uint8_t(next->write ? 'W' : 'Q'), uint8_t(slot), uint8_t(next->block)});
    if (next->write) std::copy(next->bytes.begin(), next->bytes.end(), report.begin() + 3);
    pending_ = Command{report[0], slot, next->block, now, !next->write};
    real_->Write(report);
    return true;
  }
  return false;
}

void RealPortalBridge::SaveRead(int real_slot, int block, const uint8_t* bytes) {
  RealSlot& s = slots_[real_slot];
  if (!s.save) return;
  if (bytes) {
    s.save->BlockRead(block, bytes, Now());
  } else {
    s.save->ReadMissed(Now());
  }
  SaveEvents(real_slot);
}

void RealPortalBridge::SaveEvents(int real_slot) {
  RealSlot& s = slots_[real_slot];
  switch (s.save->TakeEvent()) {
    case ToySave::Event::kNone:
      return;
    case ToySave::Event::kGaveUp:
      Log("Hybrid portal: block " + std::to_string(s.save->failed_block()) + " of " + s.name + " could not be written and read back; " +
          "its other save area stays as it is, and the backup file has the save");
      KeepUnsaved(real_slot);
      if (!s.told && options_.on_save) Tell([this, name = s.name] { options_.on_save(name, false); });
      s.told = true;
      return;
    case ToySave::Event::kOtherToy:
      Gone(real_slot, "holds another toy now");  // the next status report brings it in
      return;
    case ToySave::Event::kLocked:
      Log("Hybrid portal: the game saved to " + s.name + ", whose header is wrong; the save is only in the backup file");
      if (!s.told && options_.on_save) Tell([this, name = s.name] { options_.on_save(name, false); });
      s.told = true;
      return;
    case ToySave::Event::kSaved:
      break;
  }
  Log("Hybrid portal: " + s.name + " has its last save now");
  KeepUnsaved(real_slot);
  if (s.told && options_.on_save) Tell([this, name = s.name] { options_.on_save(name, true); });
  s.told = false;
}

std::filesystem::path RealPortalBridge::UnsavedPath(const std::filesystem::path& source) {
  std::filesystem::path path = source;
  return path.replace_extension(".unsaved");  // no figure file to the menu and the launcher
}

bool RealPortalBridge::KeepUnsaved(int real_slot, bool ahead) {
  RealSlot& s = slots_[real_slot];
  if (!s.save) return false;
  ToySave save = *s.save;
  if (!ahead) {
    std::lock_guard lock(mu_);
    if (changed_[real_slot]) save.Want(written_[real_slot], wrote_[real_slot], changed_at_[real_slot]);
  }
  const std::optional<UnsavedToy> rest = save.Rest(ahead);
  if (s.source.empty()) return rest.has_value();
  s.kept = rest && ahead;
  std::error_code ec;
  if (!rest) {
    std::filesystem::remove(UnsavedPath(s.source), ec);
  } else if (!SaveUnsavedToy(UnsavedPath(s.source), *rest)) {
    Log("Hybrid portal: could not keep what " + s.name + " goes without");
  }
  return rest.has_value();
}

void RealPortalBridge::Tell(std::function<void()> say) {
  if (closing_.load() && !closed_.load()) {
    later_.push_back(std::move(say));
  } else {
    say();
  }
}

void RealPortalBridge::Close(std::chrono::milliseconds limit, std::chrono::milliseconds longest) {
  std::lock_guard lock(mu_);
  close_limit_ = limit;
  close_longest_limit_ = std::max(limit, longest);
  closing_.store(true);
}

bool RealPortalBridge::CloseAndWait(std::chrono::milliseconds limit, std::chrono::milliseconds longest) {
  Close(limit, longest);
  std::unique_lock lock(mu_);
  // A little longer than the bridge gives itself, so it can keep what is missing.
  return closed_cv_.wait_for(lock, std::max(limit, longest) + std::chrono::milliseconds(500), [&] { return closed_.load(); });
}

void RealPortalBridge::SendNext() {
  if (wake_ != Wake::kActive || closed_.load()) return;  // nothing goes out before the portal is on, or after Close
  const Clock::time_point now = Now();
  const auto read = [&](int slot, int block) {
    switch_since_read_ = false;
    pending_ = Command{'Q', slot, block, now};
    slots_[slot].reading = block;
    real_->Write(Make({'Q', uint8_t(slot), uint8_t(block)}));
  };
  // A toy the rules take off (TakeOff, Drain) is soon lifted, and the game's last save belongs on it before that: its
  // writes take turns with the blocks the game waits for, which came first every time (a whole second toy, 9 s).
  if (std::exchange(wanted_last_, false) && SendSave(now, true)) return;
  // A block the game waits for comes first: its reply holds up everything the game asks.
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    const RealSlot& s = slots_[slot];
    if (s.phase != RealSlot::Phase::kLoading || s.removed || now < s.retry_at) continue;
    const int copy = CopyOf(slot);
    if (copy < 0) continue;
    if (const std::optional<int> wanted = emulated_->WantedBlock(copy);
        wanted && *wanted >= 0 && *wanted < int(kBlockCount) && !s.read.test(size_t(*wanted))) {
      wanted_last_ = true;
      read(slot, *wanted);
      return;
    }
  }
  // Writes next, so the real figure keeps up with the game; then figures still being read. A toy's save waiting out a
  // pause holds up only itself.
  if (SendSave(now)) return;
  // The game's lights before the reads, at most one per kLightInterval: they used to wait until no
  // figure was being read, so a trap's light, which Trap Team pulses while it reads the trap, stayed
  // as it was for the 10 s of a whole read and then jumped to the last state (Core of Light #153).
  // A light has no answer, so the next read follows right after it.
  std::optional<Report> light, modulation;
  {
    std::lock_guard lock(mu_);
    modulation = TakeModulation();
    if (!modulation) light = TakeLight(now);
  }
  if (modulation) {
    Log(std::string("Hybrid portal: the portal lights the trap by the sound: ") + ((*modulation)[2] ? "on" : "off"));
    last_light_ = now;           // no write to a toy right after it, as after a light
    real_->Write(*modulation);  // no reply
    return;
  }
  if (light) {
    last_light_ = now;
    real_->Write(*light);  // no reply
    return;
  }
  // The game's speaker switch, answered with whether the portal has a speaker. Before the reads while that answer is
  // unknown or yes: behind them it waited for every block of every figure on the portal, 15 to 20 s for two figures
  // on a Trap Team portal on the HID driver, and until the answer came Automatic played the game's speaker sound on
  // the PC: the first villain line on loading in never reached the portal (Core of Light #153, 2026-12-15). A portal
  // that didn't answer it (one from before Trap Team) gets it after the reads as before: each switch costs it
  // kReplyTimeout without an answer, which would hold up a figure being read. At most one switch goes ahead between two
  // reads: a game sending it again and again (or a missed answer sent again) can't keep the reads back.
  const auto speaker_switch = [&] {
    std::optional<Report> speaker;
    {
      std::lock_guard lock(mu_);
      if (speaker_switch_due_ && speaker_switch_) {
        speaker = speaker_switch_;
        speaker_switch_due_ = false;
      }
    }
    if (!speaker) return false;
    speaker_sent_on_ = (*speaker)[1] != 0;
    pending_ = Command{'M', -1, 0, now};
    real_->Write(*speaker);
    return true;
  };
  if (speaker_known_ != 0 && !switch_since_read_ && speaker_switch()) {
    switch_since_read_ = true;
    return;
  }
  // A figure just put on gets its first blocks before the rest of the ones the game already has:
  // a swapper's second half (or a second figure) reaches the game after its kEarlyBlocks, not once
  // the first figure is whole (SwapForceRecomp #42: about 9 s per half with a Trap Team portal).
  for (const RealSlot::Phase phase :
       {RealSlot::Phase::kReading, RealSlot::Phase::kLoading, RealSlot::Phase::kDraining}) {
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      const RealSlot& s = slots_[slot];
      if (s.phase != phase || s.removed || now < s.retry_at) continue;
      const int block = NextBlock(slot);
      if (block < 0) continue;
      read(slot, block);
      return;
    }
  }
  // Toys the game doesn't have last.
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    const RealSlot& s = slots_[slot];
    if (s.phase != RealSlot::Phase::kHeld || !s.read_on || now < s.retry_at) continue;
    const int block = NextBlock(slot);
    if (block < 0) continue;
    read(slot, block);
    return;
  }
  // A portal without a speaker: the switch after the reads.
  speaker_switch();
}

std::optional<Report> RealPortalBridge::TakeModulation() {
  // Only a Trap Team portal knows the command and has a trap light: it answered the speaker switch.
  if (speaker_known_ != 1) return std::nullopt;
  // Not heard from the game (Automatic was chosen while it ran): what Trap Team always sends. Only for a game that uses
  // the trap light.
  if (!game_modulation_ && !game_trap_) return std::nullopt;
  Report wanted{};
  wanted[0] = 'V';
  wanted[2] = 0x01;
  wanted[3] = 0x3F;
  if (game_modulation_) wanted = *game_modulation_;
  // Off, said and not only left out (a portal keeps its lights from one game to the next): with trap_light_like_wiiu the
  // bridge makes the fades itself, and by a sound that plays on the PC the portal would keep the trap dark.
  const bool here = !options_.sound_on_portal || options_.sound_on_portal();
  if (TrapLightFollowsVoice() || !here) wanted[2] = 0;
  if (modulation_sent_ && *modulation_sent_ == wanted) return std::nullopt;
  modulation_sent_ = wanted;
  // The game sends its trap light again after each V, so the portal gets it again here too, a lit one at once.
  trap_sent_lit_ = false;
  if (const auto trap = lights_.find(kTrapKey); trap != lights_.end()) trap->second.second = true;
  return wanted;
}

bool RealPortalBridge::TrapTalks() const {
  // The game wants no modulation, or uses neither command: its light as it is.
  if (game_modulation_ ? (*game_modulation_)[2] == 0 : !speaker_switch_) return true;
  // From the game's speaker on, so the light goes out ahead of that switch, until its speaker off has gone out to the
  // portal: dark right after it. A portal without a speaker gets the switch late (SendNext): there the game's counts.
  return (speaker_switch_ && (*speaker_switch_)[1] != 0) || (speaker_sent_on_ && speaker_known_ != 0);
}

std::optional<Report> RealPortalBridge::TakeLight(Clock::time_point now) {
  // Options::trap_light_like_wiiu: a copied flash on the trap light that has run its time goes dark
  // again; the setting turned off while the game runs puts back the game's own trap light.
  const bool wiiu = options_.trap_light_like_wiiu && options_.trap_light_like_wiiu();
  if (!wiiu && trap_overridden_) {
    trap_overridden_ = false;
    trap_flash_until_.reset();
    trap_lit_since_.reset();
    if (game_trap_) lights_[kTrapKey] = {*game_trap_, true};
  }
  // Turned on while the game runs with a trap read (its trap light lit white): dark now, not only at the game's next
  // trap light command, which comes when the trap goes out (2026-12-03 review).
  if (wiiu && !trap_overridden_ && game_trap_ && ((*game_trap_)[2] || (*game_trap_)[3] || (*game_trap_)[4])) {
    trap_overridden_ = true;
    Report dark = *game_trap_;
    dark[2] = dark[3] = dark[4] = 0;
    lights_[kTrapKey] = {dark, true};
  }
  if (trap_flash_until_) {
    // The flash's brightness now: up over kTrapFadeIn, full until trap_flash_until_, down over kTrapFadeOut, then dark
    // and done. Only a changed value is due again.
    const Clock::time_point since = trap_lit_since_ ? *trap_lit_since_ : now - kTrapFadeIn;
    const auto ms = [](Clock::duration d) { return double(std::chrono::duration_cast<std::chrono::milliseconds>(d).count()); };
    double level = 1.0;
    if (now < since + kTrapFadeIn) {
      level = kTrapFadeFrom + (1.0 - kTrapFadeFrom) * std::max(0.0, ms(now - since)) / ms(kTrapFadeIn);
    } else if (now >= *trap_flash_until_) {
      level = 1.0 - ms(now - *trap_flash_until_) / ms(kTrapFadeOut);
    }
    const uint8_t value = level <= 0.0 ? 0 : level >= 1.0 ? 0xFF : uint8_t(level * 255.0 + 0.5);
    if (level <= 0.0 && now >= *trap_flash_until_) {
      trap_flash_until_.reset();
      trap_lit_since_.reset();
    }
    Report light{};
    light[0] = 'L';
    light[1] = 1;
    light[2] = light[3] = light[4] = value;
    auto& held = lights_[kTrapKey];
    if (held.first[0] != 'L' || held.first[2] != value || held.first[3] != value || held.first[4] != value) {
      held = {light, true};
    }
  }
  if (!wiiu && game_trap_) {
    // As on an Xbox 360 (OnLightModulation): the game's own trap light while the villain talks, else dark. Going on or
    // off doesn't wait for kLightInterval or its turn: twice per line, so nothing is held up, and a line's gaps are as
    // short as 0.15 s (a player's log).
    Report light = *game_trap_;
    if (!TrapTalks()) light[2] = light[3] = light[4] = 0;
    auto& held = lights_[kTrapKey];
    if (held.first != light) held = {light, true};
    if (held.second && Lit(light) != trap_sent_lit_) {
      held.second = false;
      trap_sent_lit_ = Lit(light);
      return light;
    }
  }
  if (now - last_light_ < kLightInterval) return std::nullopt;
  // The trap light ahead of the others while its flash is on: in turn it waited behind every side light the game fades
  // at the same time, a kLightInterval each, and came on that much after the voice (Core of Light #153, 2026-12-15). It
  // is due only while it fades in (two or three steps), so the others wait at most that long; their turn stays.
  if (trap_flash_until_ && now < *trap_flash_until_) {
    if (const auto trap = lights_.find(kTrapKey); trap != lights_.end() && trap->second.second) {
      trap->second.second = false;
      trap_sent_lit_ = Lit(trap->second.first);
      return trap->second.first;
    }
  }
  // The first light due after the one sent last, else the first due one from the start.
  auto due = lights_.end();
  for (auto it = lights_.upper_bound(last_light_key_); it != lights_.end(); ++it) {
    if (it->second.second) {
      due = it;
      break;
    }
  }
  if (due == lights_.end()) {
    for (auto it = lights_.begin(); it != lights_.end(); ++it) {
      if (it->second.second) {
        due = it;
        break;
      }
    }
  }
  if (due == lights_.end()) return std::nullopt;
  due->second.second = false;
  last_light_key_ = due->first;
  if (due->first == kTrapKey) trap_sent_lit_ = Lit(due->second.first);
  return due->second.first;
}

int RealPortalBridge::NextBlock(int real_slot) const {
  const RealSlot& s = slots_[real_slot];
  for (int block = 0; block < int(kBlockCount); ++block) {
    if (!s.read.test(size_t(block))) return block;
  }
  return -1;
}

int RealPortalBridge::CopyOf(int real_slot) const {
  std::lock_guard lock(mu_);
  return copy_slot_[real_slot];
}

void RealPortalBridge::Answer(const std::vector<ToyVerdict>& verdicts) {
  std::lock_guard lock(mu_);
  answers_ = verdicts;
}

void RealPortalBridge::Gate() {
  if (!options_.gate_on) return;
  if (closing_.load() && !closed_.load()) return;  // on_toys goes to the window's thread, which waits for Close
  const Clock::time_point now = Now();
  if (gate_due_ || now >= gate_look_) {
    gate_due_ = false;
    gate_look_ = now + kGateLook;
    const bool was_on = std::exchange(gate_on_, options_.gate_on());
    if (!gate_on_ || !was_on) {  // no answer from before the rules were off counts later
      std::lock_guard lock(mu_);
      answers_.clear();
    }
    if (!gate_on_) {
      for (int slot = 0; slot < kMaxFigures; ++slot) {
        if (!slots_[slot].removed) slots_[slot].leaves.reset();
        if (slots_[slot].phase == RealSlot::Phase::kHeld) LetIn(slot);
      }
    } else {
      std::vector<RealToy> toys;
      for (int slot = 0; slot < kMaxFigures; ++slot) {
        const RealSlot& s = slots_[slot];
        if (s.phase == RealSlot::Phase::kEmpty || s.phase == RealSlot::Phase::kFailed) continue;
        RealToy& toy = toys.emplace_back();
        toy.real_slot = slot;
        toy.placing = s.placing;
        toy.ready = s.phase != RealSlot::Phase::kReading;
        toy.in_game = toy.ready && s.phase != RealSlot::Phase::kHeld && s.phase != RealSlot::Phase::kDraining;
        toy.whole = s.read.all();
        toy.data = s.data;
      }
      if (options_.on_toys && (gate_told_ || !toys.empty())) options_.on_toys(toys);
      gate_told_ = !toys.empty();
    }
  }
  std::vector<ToyVerdict> answers;
  if (gate_on_) {
    std::lock_guard lock(mu_);
    answers.swap(answers_);
  }
  // In the order the toys were put on, so the first one is the first player's.
  std::sort(answers.begin(), answers.end(),
            [](const ToyVerdict& a, const ToyVerdict& b) { return a.placing < b.placing; });
  for (const ToyVerdict& a : answers) {
    if (a.real_slot < 0 || a.real_slot >= kMaxFigures) continue;
    RealSlot& s = slots_[a.real_slot];
    if (s.placing != a.placing) continue;
    if (s.phase == RealSlot::Phase::kHeld) {
      if (a.answer == ToyAnswer::kIn) LetIn(a.real_slot);
      if (a.answer == ToyAnswer::kReadAll) s.read_on = true;
    } else if (s.phase == RealSlot::Phase::kLoading || s.phase == RealSlot::Phase::kFinishing ||
               s.phase == RealSlot::Phase::kMirrored) {
      if (a.answer == ToyAnswer::kIn && !s.removed) s.leaves.reset();
      if (a.answer == ToyAnswer::kOut && !s.leaves) s.leaves = now;
    }
  }
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (slots_[slot].leaves) TakeOff(slot);
  }
}

void RealPortalBridge::LetIn(int real_slot) {
  RealSlot& s = slots_[real_slot];
  Place(real_slot);
  if (s.phase == RealSlot::Phase::kLoading && s.read.all()) {
    // Read whole while it was held: Place left its last block out, so the copy is a loading one like every other until
    // its backup file is written (Finish).
    Fill(real_slot, int(kBlockCount) - 1);
    s.phase = RealSlot::Phase::kFinishing;
  }
}

void RealPortalBridge::TakeOff(int real_slot) {
  RealSlot& s = slots_[real_slot];
  const Clock::time_point now = Now();
  const int copy = CopyOf(real_slot);
  if (!s.removed) {
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      if (emulated_->WantedBlock(slot)) {
        s.leaves = now;
        return;
      }
    }
    Clock::time_point wrote;
    {
      std::lock_guard lock(mu_);
      wrote = wrote_at_[real_slot];
    }
    if (now - std::max(*s.leaves, wrote) < kQuiet && now - *s.leaves < kLeaveLimit) return;
    // A block on its way is asked for again in Drain: there is no copy to fill with it now.
    if (pending_ && pending_->cmd == 'Q' && !pending_->saving && pending_->slot == real_slot) pending_.reset();
    s.removed = now;
    {
      std::lock_guard lock(mu_);
      held_[real_slot] = true;
    }
    if (copy >= 0 && HoldsCopy(copy, s)) emulated_->RemoveFigure(copy);
    return;
  }
  // Until the copy is gone (a linked copy's leaves some frames later) and a moment longer, what the game writes to it is
  // the toy's as before.
  if (const std::optional<FigureData> there = copy >= 0 ? emulated_->Figure(copy) : std::nullopt;
      there && UidOf(*there) == s.uid) {
    s.removed = now;
    return;
  }
  if (now - *s.removed < kQuiet) return;
  s.phase = RealSlot::Phase::kDraining;
  s.leaves.reset();
  s.removed.reset();
  s.attempts = 0;
  s.retry_at = {};
  {
    std::lock_guard lock(mu_);
    copy_slot_[real_slot] = -1;  // still mirrored_: its save goes on
  }
  Log("Hybrid portal: " + s.name + " is off the game's portal, the run's rules keep it out");
}

void RealPortalBridge::Drain(int real_slot) {
  RealSlot& s = slots_[real_slot];
  if (!s.read.all()) return;  // the rest of it first (SendNext): a save goes only onto a toy known whole
  if (!s.save) {  // taken off while it was loading
    Mirror(real_slot, s.data);
    s.phase = RealSlot::Phase::kDraining;
  }
  FigureData data;
  bool changed = false;
  {
    std::lock_guard lock(mu_);
    data = written_[real_slot];
    changed = changed_[real_slot];
  }
  // The file has the game's writes already, unless the toy was taken off while it was loading (SoftwarePortal saves none
  // of a loading copy's) or a save failed.
  if (!s.save_tried && !s.source.empty()) {
    s.save_tried = true;
    if (LoadFigureFile(s.source) != data) {
      s.backup_checked = false;  // looked at when the toy was read whole; changed since then, it is kept too
      if (KeepOldBackup(s, data) && !SaveFile(s.source, data)) Log("Hybrid portal: could not save the backup of " + s.name);
    }
  }
  if (changed || !s.save->Settled(Now())) return;
  const bool unsaved = KeepUnsaved(real_slot);
  if (unsaved && !s.told && options_.on_save) options_.on_save(s.name, false);
  {
    std::lock_guard lock(mu_);
    mirrored_[real_slot] = false;
  }
  gate_due_ = true;
  // The toy as it is now. What a refused block kept from it is in its file: let in again, it comes back as the game left
  // it and gets that (Place), as if it had been lifted. Read anew before that, all but what it is (blocks 0 and 1): a
  // block written and never read back holds something else than toy() says, and only the toy itself can tell.
  s.data = s.save->toy();
  if (unsaved) {
    s.read = 0b11;
    std::fill(s.data.begin() + 2 * kBlockSize, s.data.end(), uint8_t(0));
    s.recheck = true;
  }
  s.save.reset();
  s.unsaved.reset();
  s.phase = RealSlot::Phase::kHeld;
  s.backup_checked = s.save_tried = s.read_on = s.told = s.kept = false;
}

bool RealPortalBridge::HoldsCopy(int emulated_slot, const RealSlot& s) const {
  if (!s.source.empty()) return emulated_->Source(emulated_slot) == s.source;
  // Without a backup file there is no source to check: a loading copy is the bridge's own until it is whole.
  return (s.phase == RealSlot::Phase::kLoading || s.phase == RealSlot::Phase::kFinishing) &&
         emulated_->IsLoading(emulated_slot);
}

void RealPortalBridge::Place(int real_slot) {
  RealSlot& s = slots_[real_slot];
  {
    std::lock_guard lock(mu_);
    stands_[real_slot] = held_[real_slot] = false;  // until it is on, below: one left out isn't listed
  }
  s.uid = UidOf(s.data);
  const SkylanderInfo* sky = FindSkylander(ReadFigureId(s.data), ReadFigureVariant(s.data));
  s.name = sky ? std::string(sky->name) : std::string("Unknown figure");
  if (!options_.backup_dir.empty()) {
    std::error_code ec;
    std::filesystem::create_directories(options_.backup_dir, ec);
    s.source = options_.backup_dir / (s.name + " " + Hex(s.uid) + ".dump");
    const std::filesystem::path plain_source = s.source;
    // A Spyro's Adventure chase toy holds its base figure's data, so it comes in under the base's name. Its copy
    // renamed to the chase name with the same uid ("Red Drill Sergeant 44332211.dump", Core of Light #219) says
    // which toy it is: that copy and that name from then on. Exactly "<chase name> <uid>" in any case (a " (2)"
    // copy is not the toy's own); the toy's own id and variant, as the menu asks; only for a chase twin's base.
    const uint16_t id = ReadFigureId(s.data), variant = ReadFigureVariant(s.data);
    const auto twins = ChaseTwins();
    if (std::any_of(twins.begin(), twins.end(), [&](const SkylanderInfo& t) { return t.id == id && t.variant == variant; })) {
      const std::string uid = Hex(s.uid);
      auto own_uid = [&](const std::string& stem) {
        return stem.size() > 9 && stem[stem.size() - 9] == ' ' &&
               std::equal(uid.begin(), uid.end(), stem.end() - 8, [](char a, char b) {
                 return std::toupper(static_cast<unsigned char>(a)) == std::toupper(static_cast<unsigned char>(b));
               });
      };
      std::vector<std::filesystem::path> found;
      std::error_code list_ec;
      for (std::filesystem::directory_iterator it(options_.backup_dir, list_ec), end; !list_ec && it != end;
           it.increment(list_ec)) {
        const std::filesystem::path& file = it->path();
        std::error_code type_ec;
        if (file.extension() != ".dump" || !it->is_regular_file(type_ec)) continue;
        const std::u8string stem8 = file.stem().u8string();
        if (own_uid(std::string(stem8.begin(), stem8.end())) && IsMadeChaseTwin(ChaseTwinOfFile(file, id, variant))) {
          found.push_back(file);
        }
      }
      if (!found.empty()) {
        // Two chase names for one toy (the player's mistake): the first by name, the same each time.
        std::sort(found.begin(), found.end());
        s.source = found.front();
        s.name = std::string(ChaseTwinOfFile(s.source, id, variant)->name);
        if (found.size() > 1) {
          Log("Hybrid portal: " + std::to_string(found.size()) + " chase copies carry this toy's number; " + s.name +
              "'s is used");
        }
      }
    }
    // Its backup file already on the emulated portal through the menu (it lists that folder): the
    // toy would take over that slot and the game's writes from another state would go onto it
    // (#62). Left out, before the file in use is renamed or saved over. With a chase copy, the toy's
    // plain-named copy counts too (copied instead of renamed, it's still this toy's).
    auto is_this_toys = [&](const std::filesystem::path& in_use) {
      std::error_code same_ec;
      return in_use == s.source || std::filesystem::equivalent(in_use, s.source, same_ec) ||
             (plain_source != s.source &&
              (in_use == plain_source || std::filesystem::equivalent(in_use, plain_source, same_ec)));
    };
    for (int slot = 0; slot < kMaxFigures; ++slot) {
      const std::optional<std::filesystem::path> in_use = emulated_->Source(slot);
      if (in_use && is_this_toys(*in_use)) {
        s.phase = RealSlot::Phase::kFailed;
        s.source.clear();
        Log("Hybrid portal: " + s.name + "'s backup file is on the portal through the menu; the toy is "
            "left out until that is taken off and the toy put on again");
        if (options_.on_backup_in_use) Tell([this, name = s.name] { options_.on_backup_in_use(name); });
        return;
      }
    }
  }
  // It went away without its last save: finished now if it is still exactly as it was left, else the toy is what counts
  // (played on a console meanwhile, for one). Read whole first, so the game gets the one or the other.
  FigureData state = s.data;
  if (!s.source.empty() && HeaderIsRight(s.data)) {
    if (!s.unsaved) {
      if (const std::optional<UnsavedToy> kept = LoadUnsavedToy(UnsavedPath(s.source)); kept && UidOf(kept->left) == s.uid) {
        s.unsaved = std::make_unique<UnsavedToy>(*kept);
      }
    }
    if (s.unsaved && !s.read.all()) {  // still kReading, or kHeld; again once every block is there
      if (s.phase == RealSlot::Phase::kHeld) {
        s.read_on = true;
        std::lock_guard lock(mu_);
        stands_[real_slot] = held_[real_slot] = true;
      }
      return;
    }
    if (s.unsaved) {
      const bool left = s.unsaved->IsLeft(s.data);
      Log("Hybrid portal: " + s.name + (left ? " is as it was left without its last save; that is finished now"
                                             : " went without its last save and has changed since; it stays as it is"));
      if (left) state = s.unsaved->want;
    }
  }
  // Copies fill the emulated portal from the top, the portal menu from the bottom.
  int target = -1;
  for (int slot = kMaxFigures - 1; slot >= 0; --slot) {
    if (!emulated_->HasFigure(slot)) {
      target = slot;
      break;
    }
  }
  if (s.unsaved && target >= 0) {
    if (KeepOldBackup(s, state) && !SaveFile(s.source, state)) Log("Hybrid portal: could not save the backup of " + s.name);
  }
  // Loading: the blocks still to come are read while the game reads the copy. The backup file is
  // written once the copy is whole (Finish); the source marks the file as in use meanwhile.
  std::bitset<kBlockCount> known = s.read;
  if (known.all() && !s.unsaved) known.reset(kBlockCount - 1);  // LetIn
  if (target < 0 ||
      !emulated_->PlaceLoadingFigure(target, state, known,
                                     s.source.empty() ? std::nullopt
                                                      : std::optional<std::filesystem::path>(s.source))) {
    s.phase = RealSlot::Phase::kFailed;
    s.source.clear();
    Log("Hybrid portal: the emulated portal is full; " + s.name + " is left out");
    return;
  }
  s.phase = RealSlot::Phase::kLoading;
  {
    std::lock_guard lock(mu_);
    game_wrote_[real_slot].reset();
    stands_[real_slot] = true;
    // A toy taken off moments ago still points at the slot its copy had (TakeOff): this one's now.
    std::replace(copy_slot_.begin(), copy_slot_.end(), target, -1);
    have_[real_slot] = s.read;
    copy_slot_[real_slot] = target;
    written_[real_slot] = state;  // the blocks not read yet are zero on both sides
    wrote_[real_slot] = {};
    changes_[real_slot] = 0;
    changed_[real_slot] = false;
    uid_[real_slot] = s.uid;
    mirrored_[real_slot] = true;   // the game's writes go to the toy from now on
  }
  Log("Hybrid portal: " + s.name + " from real slot " + std::to_string(real_slot) +
      " is in emulated slot " + std::to_string(target));
  if (s.unsaved) {
    std::error_code ec;
    if (state == s.data) {
      std::filesystem::remove(UnsavedPath(s.source), ec);
      // The last write had arrived after all, only its read back was missing.
      if (s.unsaved->want == s.data && s.unsaved->area < 0 && options_.on_save) {
        Tell([this, name = s.name] { options_.on_save(name, true); });
      }
    } else {
      s.told = true;
      std::lock_guard lock(mu_);
      // As the games write them: the bodies, then the extra areas' headers, then the main ones'.
      for (int block = 0; block < int(kBlockCount); ++block) {
        const auto at = size_t(block) * kBlockSize;
        if (!Writable(block) || std::equal(state.begin() + at, state.begin() + at + kBlockSize, s.data.begin() + at)) continue;
        const bool main = block == kMainAreas[0].header || block == kMainAreas[1].header;
        const bool extra = block == kExtraAreas[0].header || block == kExtraAreas[1].header;
        wrote_[real_slot][size_t(block)] = std::max(wrote_[real_slot][size_t(block)], main ? 3u : extra ? 2u : 1u);
      }
      changes_[real_slot] += 3;
      changed_[real_slot] = true;
      changed_at_[real_slot] = Now();
    }
    Mirror(real_slot, state);
    if (s.told) s.save->TellWhenSaved();
  }
  if (options_.on_arrived) Tell([this, target] { options_.on_arrived(target); });
}

void RealPortalBridge::Fill(int real_slot, int block) {
  RealSlot& s = slots_[real_slot];
  const int copy = CopyOf(real_slot);
  const std::span<const uint8_t> bytes(s.data.data() + size_t(block) * kBlockSize, kBlockSize);
  if (copy < 0 || !emulated_->FillBlock(copy, block, bytes)) return;  // the game's own version stays
  std::lock_guard lock(mu_);
  if (game_wrote_[real_slot][size_t(block)]) return;  // the game wrote it since: its version is the newer one
  std::copy(bytes.begin(), bytes.end(), written_[real_slot].begin() + size_t(block) * kBlockSize);
  have_[real_slot].set(size_t(block));
}

bool RealPortalBridge::SaveOverBackup(const RealSlot& s, int real_slot) {
  FigureData written;
  std::bitset<kBlockCount> game_wrote;
  {
    std::lock_guard lock(mu_);
    written = written_[real_slot];
    game_wrote = game_wrote_[real_slot];
  }
  if (s.source.empty() || game_wrote.none()) return false;
  std::optional<FigureData> file = LoadFigureFile(s.source);
  if (!file) return false;
  for (int block = 0; block < int(kBlockCount); ++block) {
    const auto at = block * kBlockSize;
    if (game_wrote[size_t(block)]) {
      std::copy_n(written.begin() + at, kBlockSize, file->begin() + at);
    } else if (s.read[size_t(block)] && !std::equal(s.data.begin() + at, s.data.begin() + at + kBlockSize,
                                                    file->begin() + at)) {
      return false;  // another state of it: the blocks not read may differ too
    }
  }
  return SaveFile(s.source, *file);
}

bool RealPortalBridge::SaveFile(const std::filesystem::path& file, const FigureData& data) {
  return options_.save_file ? options_.save_file(file, data) : SaveFigureFileAtomic(file, data);
}

bool RealPortalBridge::KeepOldBackup(RealSlot& s, const FigureData& state) {
  // A backup with other data than the toy's (played from the portal menu meanwhile, or an older
  // state) is kept under another name rather than overwritten. Once, before the copy is saved there.
  if (s.source.empty() || s.backup_checked) return true;
  s.backup_checked = true;
  std::error_code ec;
  if (!std::filesystem::exists(s.source, ec)) return true;
  const std::optional<FigureData> old = LoadFigureFile(s.source);
  if (old && *old == state) return true;
  const std::filesystem::path kept = UniqueFigurePath(options_.backup_dir, s.name + " " + Hex(s.uid) + " before");
  std::filesystem::rename(s.source, kept, ec);
  // Open in another program: a copy does as well, while it lets others read it.
  if (ec) std::filesystem::copy_file(s.source, kept, ec);
  if (ec) {
    s.backup_checked = false;  // looked at again before the next save
    Log("Hybrid portal: the backup of " + s.name + " has other data and couldn't be put aside (" + ec.message() + "); it stays as it is");
    return false;
  }
  Log("Hybrid portal: the backup of " + s.name + " had other data; kept as " + Utf8Path(kept.filename()));
  return true;
}

void RealPortalBridge::Mirror(int real_slot, const FigureData& state) {
  RealSlot& s = slots_[real_slot];
  {
    std::lock_guard lock(mu_);
    for (int block = 0; block < int(kBlockCount); ++block) {
      if (have_[real_slot][size_t(block)]) continue;
      std::copy_n(state.begin() + size_t(block) * kBlockSize, kBlockSize,
                  written_[real_slot].begin() + size_t(block) * kBlockSize);
    }
    have_[real_slot].set();
    if (written_[real_slot] != s.data) changed_[real_slot] = true;
  }
  s.save = std::make_unique<ToySave>(s.data, options_.save);
  if (s.recheck) s.save->Recheck();
  s.phase = RealSlot::Phase::kMirrored;
  const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(Now() - s.seen).count();
  Log("Hybrid portal: " + s.name + " read whole in " + std::to_string(ms) + " ms" +
      (HeaderIsRight(s.data) ? "" : "; its header (blocks 0 and 1) is wrong, so nothing is written to it"));
}

void RealPortalBridge::Finish(int real_slot) {
  RealSlot& s = slots_[real_slot];
  const bool save = KeepOldBackup(s, s.data) && !s.source.empty();
  const int copy = CopyOf(real_slot);
  // The copy isn't on the emulated portal (taken off meanwhile): the backup gets the toy as read.
  const auto without_copy = [&] {
    if (save && !SaveFile(s.source, s.data)) {
      Log("Hybrid portal: could not save the backup of " + s.name);
    }
    Mirror(real_slot, s.data);
  };
  if (copy < 0 || !emulated_->IsLoading(copy)) return without_copy();
  // The copy as it is now (with the game's writes) into the backup file, then the copy is whole;
  // a write that came in between makes FinishLoading refuse, and the newer state is saved.
  for (int attempt = 0; attempt < 3; ++attempt) {
    const auto changes = [&] {
      std::lock_guard lock(mu_);
      return changes_[real_slot];
    };
    const uint32_t before = changes();
    const std::optional<FigureData> now = emulated_->Figure(copy);
    // Another figure came into the copy's slot since it was looked up: nothing of it is this toy's.
    if (!now || !SameToy(*now, s.data)) return without_copy();
    if (save && !SaveFile(s.source, *now)) {
      Log("Hybrid portal: could not save the backup of " + s.name);
    }
    {
      // What goes onto the toy is the copy as it is, whatever was handed in before it was whole.
      std::lock_guard lock(mu_);
      if (changes_[real_slot] == before) written_[real_slot] = *now;
    }
    if (emulated_->FinishLoading(copy, *now)) return Mirror(real_slot, *now);
  }
  // The game kept writing: again on the next step (kFinishing).
}

void RealPortalBridge::DropCopy(int real_slot) {
  RealSlot& s = slots_[real_slot];
  int copy = -1;
  {
    std::lock_guard lock(mu_);
    copy = copy_slot_[real_slot];
    copy_slot_[real_slot] = -1;
    mirrored_[real_slot] = false;
    stands_[real_slot] = false;
    uid_[real_slot] = 0;
  }
  if (copy >= 0 && emulated_->IsLoading(copy) &&
      (s.source.empty() || emulated_->Source(copy) == s.source)) {
    emulated_->RemoveFigure(copy);
  }
  if (SaveOverBackup(s, real_slot)) Log("Hybrid portal: the game's last writes to " + s.name + " are in its backup file");
}

void RealPortalBridge::ReadMissed(int real_slot, const char* why) {
  RealSlot& s = slots_[real_slot];
  s.retry_at = Now() + options_.read_retry_pause;
  if (++s.attempts < kReadAttempts) return;
  // Given up: a loading copy can't become whole, so it goes (the game sees the toy lifted). Of a toy known only in part
  // nothing can be written, so the game's last writes to one taken off go only into its backup file.
  if (s.phase == RealSlot::Phase::kLoading || s.phase == RealSlot::Phase::kDraining) DropCopy(real_slot);
  s.phase = RealSlot::Phase::kFailed;
  gate_due_ = true;
  {
    std::lock_guard lock(mu_);
    stands_[real_slot] = false;
  }
  Log("Hybrid portal: could not read the figure in real slot " + std::to_string(real_slot) +
      " (block " + std::to_string(s.reading) + ", " + why + "); lift it off and put it back");
}

void RealPortalBridge::Gone(int real_slot, const char* why) {
  RealSlot& s = slots_[real_slot];
  const bool unsaved = KeepUnsaved(real_slot);
  int copy = -1;
  {
    std::lock_guard lock(mu_);
    copy = copy_slot_[real_slot];
    copy_slot_[real_slot] = -1;
    mirrored_[real_slot] = false;
    stands_[real_slot] = false;
    uid_[real_slot] = 0;
  }
  if (pending_ && pending_->cmd != 'M' && pending_->slot == real_slot) pending_.reset();
  // Only the copy itself: the portal menu may have put another figure into that slot meanwhile.
  if (copy >= 0 && HoldsCopy(copy, s)) emulated_->RemoveFigure(copy);
  if (s.phase == RealSlot::Phase::kMirrored || s.phase == RealSlot::Phase::kLoading ||
      s.phase == RealSlot::Phase::kFinishing || s.phase == RealSlot::Phase::kDraining) {
    const bool kept = !s.save && SaveOverBackup(s, real_slot);
    Log(std::string("Hybrid portal: real slot ") + std::to_string(real_slot) + " " + why +
        (unsaved ? "; " + s.name + " goes without its last save" +
                       (s.source.empty() ? "" : ", which is finished when it is put on again unchanged")
         : kept  ? "; the game's last writes are in the backup"
                 : std::string()));
    if (unsaved && !s.told && options_.on_save) Tell([this, name = s.name] { options_.on_save(name, false); });
  }
  s = RealSlot{};
  gate_due_ = true;  // a Swapper's other half may be let in now
}

int RealPortalBridge::FindCopy(const std::filesystem::path& source) const {
  if (source.empty()) return -1;
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (emulated_->Source(slot) == source) return slot;
  }
  return -1;
}

// The portal menu lifts a player's figure when it opens and may put it back elsewhere; follow the
// copy by its source path.
void RealPortalBridge::TrackCopies() {
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    const RealSlot& s = slots_[slot];
    if (s.phase != RealSlot::Phase::kMirrored && s.phase != RealSlot::Phase::kLoading &&
        s.phase != RealSlot::Phase::kFinishing) {
      continue;
    }
    if (s.source.empty() || s.removed) continue;  // without backup files the copy stays where it was put
    const int copy = FindCopy(s.source);
    std::lock_guard lock(mu_);
    copy_slot_[slot] = copy;
  }
}

void RealPortalBridge::OnEmulatedWrite(int emulated_slot, const WrittenFigure& data) {
  std::lock_guard lock(mu_);
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (!mirrored_[slot] || copy_slot_[slot] != emulated_slot) continue;
    // copy_slot_ is only as new as the last step: the slot may hold another figure by now, or the copy was made another one
    // with a tool. Its data on this toy would leave both save areas unreadable.
    if (!data.known[0] || !data.known[1] || !SameToy(data, written_[slot])) return;
    wrote_at_[slot] = Now();
    for (int block = 0; block < int(kBlockCount); ++block) {
      const auto begin = data.begin() + block * kBlockSize;
      const auto old_begin = written_[slot].begin() + block * kBlockSize;
      if (!data.known[size_t(block)]) continue;
      if (have_[slot][size_t(block)] && std::equal(begin, begin + kBlockSize, old_begin)) continue;
      have_[slot].set(size_t(block));
      std::copy_n(begin, kBlockSize, old_begin);
      game_wrote_[slot].set(size_t(block));
      if (!Writable(block)) continue;
      wrote_[slot][size_t(block)] = ++changes_[slot];
      changed_[slot] = true;
      changed_at_[slot] = Now();
    }
    return;
  }
}

void RealPortalBridge::OnSpeakerSwitch(const Report& report) {
  if (report[0] != 'M') return;
  std::lock_guard lock(mu_);
  speaker_switch_ = report;
  speaker_switch_due_ = true;
}

// Bridge thread: the real portal's speaker as its answer (or its silence) says, logged when it changes.
void RealPortalBridge::NoteSpeaker(bool speaker, const char* why) {
  real_speaker_.store(speaker);
  if (speaker_known_ == int(speaker)) return;
  speaker_known_ = int(speaker);
  Log(std::string("Hybrid portal: the real portal ") + why +
      (speaker ? "; the game's speaker sound goes there with portal_audio = auto" : ""));
}

void RealPortalBridge::OnLight(const Report& report) {
  if (report[0] != 'C' && report[0] != 'J' && report[0] != 'L') return;
  // C sets the whole portal; J (a side's colour with a fade) and L (the trap light) say which side.
  const uint16_t key = uint16_t(report[0] << 8) | (report[0] == 'C' ? 0 : report[1]);
  std::string line;
  {
    std::lock_guard lock(mu_);
    // The lights as the game sets them (Core of Light #153): every J (a side's colour with a fade)
    // and L (the trap light), any side. The portal gets only the newest value per turn, so a pulse
    // or a fade the game makes shows here, next to what the usb log says went out. The first look
    // logged L side 1 only and saw just on and off for the trap light, while a console pulses it:
    // a fade on another side would have stayed out of sight. Logged after the lock: the game's
    // thread waits on it.
    const auto old = lights_.find(key);
    const bool trap = report[0] == 'L' && report[1] == 1;
    LightLog* log = report[0] == 'C' ? nullptr : &light_log_[key];
    const int budget = trap ? kTrapLightLines : kOtherLightLines;
    if (log && log->lines < budget) {
      const auto lit = [](const Report& r) { return r[2] || r[3] || r[4]; };
      // The game's previous value of this light. For the trap light that is game_trap_: with portal_trap_light =
      // wiiu, lights_ holds what goes out (dark or a copied flash), and every lit command looked "switched" against
      // it, so the 50 ms pacing never held (2026-12-03 review).
      const Report* previous = nullptr;
      if (trap && game_trap_) {
        previous = &*game_trap_;
      } else if (old != lights_.end()) {
        previous = &old->second.first;
      }
      const bool seen = previous != nullptr;
      const bool same = seen && std::equal(report.begin(), report.begin() + 8, previous->begin());
      const bool switched = !seen || lit(report) != lit(*previous);
      const Clock::time_point now = Now();
      if (!same && (switched || now - log->logged >= kLightLogStep)) {
        log->logged = now;
        ++log->lines;
        static constexpr char kHex[] = "0123456789abcdef";
        line = report[0] == 'J' ? "Hybrid portal: the game fades a light:"
               : trap           ? "Hybrid portal: the game sets the trap light:"
                                : "Hybrid portal: the game sets a side light:";
        for (int i = 0; i < 8; ++i) line += {' ', kHex[report[i] >> 4], kHex[report[i] & 0xF]};
        if (log->lines == budget) line += " (the last such line for this light)";
      }
    }
    // What the trap light holds before this command: a copied flash that hasn't gone out yet must
    // survive the game's own trap light below.
    std::optional<std::pair<Report, bool>> before;
    if (trap && old != lights_.end()) before = old->second;
    lights_[key] = {report, true};
    if (trap) game_trap_ = report;
    // An older command for the same light that still waits for its turn is out of date. When the villain starts talking,
    // the game darkens the whole ring with one C; a side's fade (J) from just before it went out after it and lit the
    // side again (Core of Light #153: the ring is dark during a line on a real Xbox 360).
    const auto outdated = [&](char command, uint8_t side) {
      const auto it = lights_.find(uint16_t(command << 8) | side);
      if (it != lights_.end()) it->second.second = false;
    };
    for (const uint8_t side : {uint8_t(0), uint8_t(2)}) {
      if (report[0] == 'C' || (report[0] == 'L' && report[1] == side)) outdated('J', side);
      if (report[0] == 'C' || (report[0] == 'J' && report[1] == side)) outdated('L', side);
    }
    // The trap light like the Wii U / Xbox One (Options::trap_light_like_wiiu, Core of Light #153).
    if (report[0] == 'L' && options_.trap_light_like_wiiu && options_.trap_light_like_wiiu()) {
      trap_overridden_ = true;
      if (trap) {
        // The game's own trap light: full white once it has read a trap, off when the trap comes
        // out. Dark either way; a copied flash keeps showing until its time is over, but not past
        // the trap coming out.
        const bool lit = report[2] || report[3] || report[4];
        if (!lit) {
          trap_flash_until_.reset();
          trap_lit_since_.reset();
          voice_heard_.reset();  // the next trap's summon flash holds its own two seconds (code review 2026-12-05)
        }
        if (trap_flash_until_ && before) {
          lights_[key] = *before;
        } else {
          Report dark = report;
          dark[2] = dark[3] = dark[4] = 0;
          lights_[key] = {dark, true};
        }
      } else if (game_trap_ && ((*game_trap_)[2] || (*game_trap_)[3] || (*game_trap_)[4])) {
        // A side light the game sets while a trap sits in the portal (the summon and talk flashes
        // come as a few quick steps): the same colour on the trap light, for kTrapFlash after the
        // last step. Without a trap the trap light stays dark, as on the other consoles.
        // Full white: on the Wii U the trap light is white, lit only while the villain talks (the coloured trap
        // tints it), a player with both told us (Core of Light #153, 2026-12-03). Copying the side light's colour and
        // brightness looked "sometimes very dark, sometimes full bright": a flash is a ramp from dim to bright (02,
        // 34, 6d, ab, e1, 50 ms apart) and the light goes out at most every kLightInterval with the newest step. A
        // side light going off is no flash step: it leaves the trap light alone.
        // TakeLight turns it into the fade (in, full while the steps keep coming, out after a pause).
        if (report[2] || report[3] || report[4]) {
          const Clock::time_point now = Now();
          const bool voice = voice_heard_ && now - *voice_heard_ < kVoiceLeads;
          TrapFlash(now, voice ? kVoiceHold : kTrapFlash);
        }
      }
    }
  }
  if (!line.empty()) Log(line);
}

void RealPortalBridge::OnLightModulation(const Report& report) {
  if (report[0] != 'V') return;
  std::lock_guard lock(mu_);
  game_modulation_ = report;
}

void RealPortalBridge::TrapFlash(Clock::time_point now, Clock::duration hold, bool exact) {
  const bool flashing = trap_flash_until_ && now < *trap_flash_until_;
  const bool fading = trap_flash_until_ && !flashing && now < *trap_flash_until_ + kTrapFadeOut;
  if (!flashing && !fading) {
    trap_lit_since_ = now;  // from dark: fade in
  } else if (fading) {
    trap_lit_since_ = now - kTrapFadeIn;  // a new line during the fade out: full again
  }
  // Never shorter than a flash already running (a side light step holds longer than a piece of the voice), except for
  // the voice itself: a side light step's two seconds from just before the villain started end with his voice.
  if (exact || !trap_flash_until_ || *trap_flash_until_ < now + hold) trap_flash_until_ = now + hold;
}

void RealPortalBridge::OnVoice(bool audible) {
  if (!audible) return;  // a pause: the hold and the fade out run on by themselves (TakeLight)
  std::lock_guard lock(mu_);
  if (!options_.trap_light_like_wiiu || !options_.trap_light_like_wiiu()) return;
  // Only while a trap is read (the game's own trap light lit), as for the side light flashes: Kaos talking through
  // the portal without a trap leaves it dark, as on the other consoles.
  if (!game_trap_ || !((*game_trap_)[2] || (*game_trap_)[3] || (*game_trap_)[4])) return;
  const Clock::time_point now = Now();
  voice_heard_ = now;
  TrapFlash(now, kVoiceHold, true);  // TakeLight turns it into the fade (and the game's own white into dark)
}

void RealPortalBridge::DropLights() {
  std::lock_guard lock(mu_);
  lights_.clear();
  // The Wii U trap light's state too: a flash still running would send a dark trap light after the lights went off.
  trap_flash_until_.reset();
  trap_lit_since_.reset();
  voice_heard_.reset();
  game_trap_.reset();
  game_modulation_.reset();
  trap_overridden_ = false;
}

std::vector<uint32_t> RealPortalBridge::RealUids() const {
  std::lock_guard lock(mu_);
  std::vector<uint32_t> uids;
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (stands_[slot]) uids.push_back(uid_[slot]);
  }
  return uids;
}

bool RealPortalBridge::HoldsBack(uint32_t uid) const {
  std::lock_guard lock(mu_);
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (stands_[slot] && held_[slot] && uid_[slot] == uid) return true;
  }
  return false;
}

bool RealPortalBridge::IsCopySlot(int emulated_slot) const {
  std::lock_guard lock(mu_);
  for (int slot = 0; slot < kMaxFigures; ++slot) {
    if (mirrored_[slot] && copy_slot_[slot] == emulated_slot) return true;
  }
  return false;
}

}  // namespace skylanders::portal
