#pragma once

// portal_mode "hybrid": the game talks to a SoftwarePortal, so the portal menu, its item and
// sidekick rules and the portal check keep working, and this bridge drives a real portal next to
// it (docs/hybrid-portal.md in SwapForceRecomp):
//   - every figure standing on the real portal goes into a free emulated slot as a copy once its
//     first kEarlyBlocks blocks are read, and the game reads that copy while the rest comes in: a
//     block it asks for is read next, its reply waiting meanwhile (SoftwarePortal's loading
//     copies), so a toy comes in about as fast as on the real portal alone (TheBiemGamer's idea,
//     Core of Light #62; TrapTeamRecomp #22: reading all 64 blocks first took 1.5 to 1.8 s on an
//     Xbox 360 portal). Once whole, its 1 KB is saved as a backup file, also the copy's source;
//   - blocks the game writes to the copy go back onto the real figure, one at a time, each figure's
//     in order (never block 0 or 1 or a sector trailer, which hold the tag's identity and keys); a
//     write the portal refuses goes out again after a pause, which holds up only that figure's
//     writes;
//   - lifting the figure off the real portal takes the copy off; a copy the portal menu lifted is
//     followed by its source path, so it is written again once the menu puts it back;
//   - the game's light commands (C, and Trap Team's J and L) go on to the real portal;
//   - with a run on (Options::gate_on, portal/hybrid/toy_gate.h) a toy is held back once its first
//     blocks are read, until the run's rules let it in: the game sees an empty slot, no backup file
//     is made and nothing is written to the toy. One the game has already goes off when the rules
//     say so, once the game has stopped writing to it; what it wrote still goes onto the toy, and
//     into its backup file.
// No ReXGlue dependency: tested with a second SoftwarePortal standing in for the real one.

#include <array>
#include <atomic>
#include <bitset>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <filesystem>
#include <functional>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <string>
#include <vector>

#include "portal/hybrid/toy_gate.h"
#include "portal/hybrid/toy_save.h"
#include "portal/portal_device.h"
#include "portal/software/software_portal.h"

namespace skylanders::portal {

class RealPortalBridge {
 public:
  struct Options {
    // Where each real figure's 1 KB is kept: saved when it arrives and after every write the
    // game makes (through the emulated portal's write callback), and used as the copy's source.
    std::filesystem::path backup_dir;
    std::function<void(const std::string&)> log;  // optional
    // A copy was put into this emulated slot; called on the bridge's thread.
    std::function<void(int emulated_slot)> on_arrived;
    // A toy was left out because its backup file is already on the emulated portal through the
    // portal menu (its name); called on the bridge's thread. Optional.
    std::function<void(const std::string& name)> on_backup_in_use;
    // With no sign of an active real portal for this long (a status saying active, a reply), it is
    // set up again (R, then A): a portal can miss the A right after it is plugged in.
    std::chrono::milliseconds restart_after{1000};
    // A block the real portal couldn't read (or didn't answer for) is asked for again after this
    // pause, up to 12 times a block, before the figure is given up (TrapTeamRecomp #22).
    std::chrono::milliseconds read_retry_pause{150};
    // How a save goes onto a toy: the pauses, tries and rounds (toy_save.h).
    ToySave::Limits save;
    // A toy's last save isn't on it (its name): a block wouldn't take, or it was lifted too early; `saved`: it is now,
    // after all. Called on the bridge's thread. Optional.
    std::function<void(const std::string& name, bool saved)> on_save;
    // The trap light as on the Wii U and the Xbox One (Core of Light #153, asked per light so the
    // setting can change while the game runs; null or false: as on an Xbox 360, OnLightModulation).
    // The Xbox 360 Trap Team lights the trap full white once when it reads the trap and sends its
    // summon and talk flashes to the side lights; the other consoles keep the trap dark while it
    // just sits there and flash the trap itself. With this on, the game's own trap light commands
    // keep it dark, and each side light the game sets is copied onto the trap light for a while.
    std::function<bool()> trap_light_like_wiiu;
    // Whether the game's speaker sound goes to the real portal now (not to the PC); null: yes. Only then can the portal
    // light the trap by the sound (OnLightModulation). Asked under the bridge's lock, so it must not call back into
    // anything of the bridge that takes it (RealHasSpeaker doesn't).
    std::function<bool()> sound_on_portal;
    // The clock for the pauses and time limits above and in the .cpp; null: the PC's. For the test, whose steps must
    // not depend on how busy the PC is.
    std::function<std::chrono::steady_clock::time_point()> now;
    // Whether rules decide which toys the game gets now (a run is on), and the toys on the real portal for whoever knows
    // them: when one was read, came or went, and every kGateLook, since the rules change without the bridge. The answers
    // come back through Answer, at once or later; until then a new toy waits. Both on the bridge's thread, both optional
    // (null: every toy goes in). With gate_on false the toys held back go in.
    std::function<bool()> gate_on;
    std::function<void(const std::vector<RealToy>& toys)> on_toys;
    // Writes a toy's backup file; null: SaveFigureFileAtomic. The program that also saves the game's writes into these files has to
    // know what the bridge put there (FigureSaver).
    std::function<bool(const std::filesystem::path& file, const FigureData& data)> save_file;
  };

  RealPortalBridge(SoftwarePortal* emulated, Options options);

  // One step: handles what the real portal sent and sends the next command. Call every few
  // milliseconds from one thread. `real` is null while no real portal is connected; a change of
  // `real` (connected, unplugged, replaced) takes every copy off and starts over.
  void Step(PortalDevice* real);

  // The answers to Options::on_toys. A toy taken off meanwhile (another placing) is left out. Any thread.
  void Answer(const std::vector<ToyVerdict>& verdicts);

  // From the emulated portal's write callback (any thread): queues the blocks of a copy that
  // changed, for writing to the real figure. A block not in `data.known` had not come from the toy yet when the game wrote:
  // the zeros there are nobody's.
  void OnEmulatedWrite(int emulated_slot, const WrittenFigure& data);

  // Before the game closes or the portal's mode changes: a save area being written is finished first, at most `limit`
  // from the next step on, or up to `longest` as long as its blocks still arrive (a slow portal); nothing else is written
  // to a toy from then on. What a toy goes without is kept beside its backup file and finished the next time it is put
  // on, if it is unchanged then (UnsavedToy).
  // Until that is done none of the Options' calls that tell something is made (on_arrived, on_save, on_backup_in_use):
  // they go to the window's thread, and that one is waiting for this. They come right after. A run's rules (on_toys)
  // aren't asked for any more.
  void Close(std::chrono::milliseconds limit, std::chrono::milliseconds longest = {});
  bool Closed() const { return closed_.load(); }
  // Close, and waits until that is done (another thread keeps stepping). false: it took longer than that.
  bool CloseAndWait(std::chrono::milliseconds limit, std::chrono::milliseconds longest = {});

  // The game's light commands ('C', and Trap Team's 'J' and 'L') for the portal: the newest per
  // command and side goes to the real portal once it is active, and again after it is set up anew.
  void OnLight(const Report& report);
  // The game's 'V' command: 56 00 <mode> <level>. In Trap Team's code the two are the script settings "audio LED
  // modulation" (off, on, rgb) and "audio modulation level" (100 % = 3F): the portal itself lights the trap by the sound
  // it plays. The game sends 56 00 01 3F once, right after it has set the portal up, and never darkens the trap light
  // after a line, because the portal does. This bridge left the command out, so the light stayed on (Core of Light
  // #153). It goes to a portal with a speaker; and in case that one ignores it, the trap light is white only from the
  // game's speaker on to its speaker off (TrapTalks), which is what a real Xbox 360 shows. Any thread.
  void OnLightModulation(const Report& report);
  // Forgets the game's lights, so none still waiting goes out after the game turned them off on
  // closing (TurnRealPortalLightsOff). Any thread.
  void DropLights();

  // The game's speaker switch ('M'): the newest goes to the real portal once it is active, and again
  // after it is set up anew. Its answer says whether the real portal has a speaker (RealHasSpeaker),
  // so the game's speaker audio can go there instead of the PC (TrapTeamRecomp #22).
  void OnSpeakerSwitch(const Report& report);
  // The real portal answered the speaker switch (any 4D answer: real Trap Team portals, Xbox 360 and
  // Wii/PS3, answer 4D <argument> 00 00, not the emulated portal's kAudioCapableVersion; older
  // portals don't answer it). False until then, without an answer, and again for each new real
  // portal. Any thread.
  bool RealHasSpeaker() const { return real_speaker_.load(); }

  // A piece of the game's speaker sound as it is played (on the real portal or the PC): audible = loud enough to
  // hear. Options::trap_light_like_wiiu: while a trap is read, the villain's voice lights the trap light like a
  // flash (fade in, full while it talks, fade out after a pause), as on the Wii U, also for lines without the
  // game's side light flashes (Core of Light #153, 2026-12-04). Any thread.
  void OnVoice(bool audible);
  // Whether OnVoice does anything now (Options::trap_light_like_wiiu), without the lock: the speaker path asks first
  // and skips the peak and the lock otherwise (code review 2026-12-04). Any thread.
  bool TrapLightFollowsVoice() const { return options_.trap_light_like_wiiu && options_.trap_light_like_wiiu(); }

  // Waiting for the real portal's reply to a command: the caller polls again soon instead of sleeping.
  bool Busy() const { return pending_.has_value() || wake_ != Wake::kActive; }

  // UIDs (the first four bytes of block 0) of the figures read from the real portal now, the ones the rules hold back too.
  std::vector<uint32_t> RealUids() const;
  // Whether the rules hold back the toy with this UID: it stands there, and the game doesn't have it.
  bool HoldsBack(uint32_t uid) const;
  // Whether this emulated slot holds a copy of a figure on the real portal.
  bool IsCopySlot(int emulated_slot) const;

  static uint32_t UidOf(const FigureData& data);

 private:
  using Clock = std::chrono::steady_clock;
  Clock::time_point Now() const { return options_.now ? options_.now() : Clock::now(); }
  // Setting the real portal up: R sent (waiting for its reply), then A (waiting), then active.
  enum class Wake { kReady, kActivate, kActive };

  struct RealSlot {
    // kReading: its first kEarlyBlocks blocks, nothing on the emulated portal yet. kLoading: its
    // copy is on the emulated portal (a loading one) and the rest is read, a block the game waits
    // for first. kFinishing: every block read, its backup file being written. kMirrored: whole.
    // kHeld: its first blocks read, waiting for Options::on_toys' answer; not on the emulated portal.
    // kDraining: refused, and off the emulated portal; what was not read of it is read, and the game's last save still
    // goes onto it. Then kHeld.
    enum class Phase { kEmpty, kReading, kHeld, kLoading, kFinishing, kMirrored, kDraining, kFailed } phase = Phase::kEmpty;
    FigureData data{};
    std::bitset<kBlockCount> read;   // the blocks read from the toy
    int attempts = 0;                // for the block being read
    int reading = -1;                // the block asked for last (for the log)
    Clock::time_point retry_at{};    // not asked again before this
    Clock::time_point seen{};        // put on the real portal (for the log)
    uint32_t uid = 0;
    std::string name;
    std::filesystem::path source;  // the backup file, the copy's identity
    bool backup_checked = false;   // an older backup with other data was kept aside (KeepOldBackup)
    std::unique_ptr<UnsavedToy> unsaved;  // what it went away without last time: read whole before the game sees it
    std::unique_ptr<ToySave> save;        // read whole (kMirrored, kDraining): the game's saves on their way to it
    bool told = false;             // Options::on_save said that a save isn't on it
    bool kept = false;             // it has a file of what it goes without
    uint8_t state = 0;             // as the last status report had it, 0: none since the portal was set up
    int header_tries = 0;          // blocks 0 and 1 read again because their checksum was wrong
    bool recheck = false;          // it may have been away unnoticed while it was read (LookAgain)
    uint64_t placing = 0;          // RealToy::placing
    bool read_on = false;          // kHeld: read whole there (ToyAnswer::kReadAll, or `unsaved`)
    std::optional<Clock::time_point> leaves;   // refused while the game has it: since then (TakeOff)
    std::optional<Clock::time_point> removed;  // taken off: when its copy was last seen on the emulated portal
    bool save_tried = false;       // kDraining: its backup file was compared with what the game wrote
    // The rules take it off: its save goes ahead (SendNext).
    bool Leaving() const { return leaves || phase == Phase::kDraining; }
  };
  struct Command {
    uint8_t cmd = 0;
    int slot = 0;
    int block = 0;
    Clock::time_point sent;
    bool saving = false;  // a 'Q' that reads back a written block
  };

  void Log(const std::string& text) const;
  // Forgets the command waiting for its answer (the portal is set up anew or replaced).
  void DropPending();
  void SetUpPortal();
  void Handle(const Report& report);
  void HandleStatus(const Report& report);
  void SendNext();
  // The next command of a save on its way to a toy; false: none is due. `leaving_only`: only for toys the rules take off.
  bool SendSave(Clock::time_point now, bool leaving_only = false);
  // The read back of a written block came (`bytes`) or not (null).
  void SaveRead(int real_slot, int block, const uint8_t* bytes);
  void SaveEvents(int real_slot);
  // What the toy goes without now, into the file beside its backup, or that file away. True: something is missing.
  // `ahead`: before the save area it is at is begun (ToySave::TakePlan).
  bool KeepUnsaved(int real_slot, bool ahead = false);
  static std::filesystem::path UnsavedPath(const std::filesystem::path& source);
  // The toy is whole: `state` is the figure as the game has it.
  void Mirror(int real_slot, const FigureData& state);
  // A backup with other data than `state` is kept under another name. Once per toy put on.
  bool SaveFile(const std::filesystem::path& file, const FigureData& data);
  // False: the older backup couldn't be put aside, so nothing may be written over it now.
  bool KeepOldBackup(RealSlot& s, const FigureData& state);
  // The first block of a toy not read yet, -1 if none (a block the game waits for goes first, in
  // SendNext).
  int NextBlock(int real_slot) const;
  // The toy's first kEarlyBlocks blocks are read: its copy goes onto the emulated portal (loading).
  void Place(int real_slot);
  // The rules (Options::on_toys): asks them, and does what they answered.
  void Gate();
  // A held toy goes to the game.
  void LetIn(int real_slot);
  // A toy the game has, refused now: its copy goes off once the game has stopped writing to it, then Drain.
  void TakeOff(int real_slot);
  // Holds the slot of a toy taken off until every save the game finished is on the toy, and what it wrote is in its backup
  // file.
  void Drain(int real_slot);
  // Whether the emulated slot holds this toy's copy: the portal menu may have put another figure there.
  bool HoldsCopy(int emulated_slot, const RealSlot& s) const;
  // A block read from a toy whose copy is loading: into the copy, unless the game wrote it there.
  void Fill(int real_slot, int block);
  // Every block of the toy is read: its backup file gets the copy, which then is whole. Tried again
  // on the next step while the game keeps writing to it.
  void Finish(int real_slot);
  // The emulated slot of a real slot's copy, or -1.
  int CopyOf(int real_slot) const;
  // The toy may have been away, or changed for another one, without a report that said so: it is looked at again before
  // anything is written to it, at once when it is read whole, else after that (ToySave::Recheck).
  void LookAgain(int real_slot);
  // Every toy, when the steps stood still for a while (the PC slept, or was too busy).
  void LookAfterStall();
  // The game's writes to a toy that wasn't read whole, over its backup file: only if that is the toy as far as it was read.
  bool SaveOverBackup(const RealSlot& s, int real_slot);
  // The copy of a toy given up while it was loading comes off the emulated portal.
  void DropCopy(int real_slot);
  // A block of the figure being read wasn't read (refused or no answer): asked again after the
  // pause, or the figure is given up after too many tries, with a log line.
  void ReadMissed(int real_slot, const char* why);
  void Gone(int real_slot, const char* why);
  // The real portal's answer to the speaker switch (or none): RealHasSpeaker, a log line on a change.
  void NoteSpeaker(bool speaker, const char* why);
  void TrackCopies();
  int FindCopy(const std::filesystem::path& source) const;
  // Under mu_: the next light to send, at most one per kLightInterval, taking the lights in turns
  // (after the one sent last), so one that changes all the time (a side's fade) doesn't hold the
  // others back.
  std::optional<Report> TakeLight(Clock::time_point now);
  // Under mu_, bridge thread: OnLightModulation's command if the portal has another one (or none yet).
  std::optional<Report> TakeModulation();
  // Under mu_, bridge thread: whether the game's own trap light may show now, not with trap_light_like_wiiu.
  bool TrapTalks() const;

  SoftwarePortal* emulated_;
  Options options_;

  // Makes a call that tells something, now or, while Close is waited for, after it.
  void Tell(std::function<void()> say);

  // Bridge thread only.
  PortalDevice* real_ = nullptr;
  std::array<RealSlot, kMaxFigures> slots_{};
  std::optional<Command> pending_;
  Clock::time_point last_light_{};
  std::optional<Clock::time_point> close_at_;  // Close: not later than this,
  Clock::time_point close_longest_{};          // or than this while blocks still arrive: the last one at close_moved_
  Clock::time_point close_moved_{};
  int close_arrived_ = 0;
  std::vector<std::function<void()>> later_;   // told once closed (Tell)
  uint16_t last_light_key_ = 0;  // TakeLight's turn: the key of the light sent last
  Wake wake_ = Wake::kActive;
  Clock::time_point last_alive_{};  // the last sign of an active real portal
  std::optional<Clock::time_point> last_step_;
  bool restart_logged_ = false;
  int speaker_known_ = -1;  // what NoteSpeaker last logged: -1 nothing yet, 0 no speaker, 1 speaker
  int speaker_misses_ = 0;  // speaker switches in a row a portal with a speaker left unanswered (each sent again)
  bool gate_on_ = false;          // Options::gate_on at the last look
  bool gate_due_ = false;         // a toy was read, came or went: look now
  bool gate_told_ = false;        // on_toys was last called with toys
  Clock::time_point gate_look_{};  // the next look
  bool wanted_last_ = false;       // SendNext: a block the game waits for went ahead of a leaving toy's save
  bool switch_since_read_ = false;  // a speaker switch went out ahead of the reads since the last block read
  bool speaker_sent_on_ = false;    // the last speaker switch sent to this portal was "on"
  bool trap_sent_lit_ = false;      // the last trap light sent to this portal wasn't dark
  std::optional<Report> modulation_sent_;  // the 'V' this portal has since it was set up

  // Shared with OnEmulatedWrite / OnLight / the queries (any thread).
  mutable std::mutex mu_;
  std::array<int, kMaxFigures> copy_slot_{};  // real slot -> emulated slot, -1 for none
  std::array<FigureData, kMaxFigures> written_{};  // what the real figure holds (or will)
  std::array<std::bitset<kBlockCount>, kMaxFigures> game_wrote_{};  // the blocks of written_ that are the game's
  std::array<std::bitset<kBlockCount>, kMaxFigures> have_{};  // the blocks of written_ from the toy or the game
  std::array<uint32_t, kMaxFigures> uid_{};
  std::array<bool, kMaxFigures> mirrored_{};
  std::array<bool, kMaxFigures> stands_{};                 // RealUids: uid_ is a toy standing there
  std::array<bool, kMaxFigures> held_{};                   // HoldsBack: and the rules keep it from the game
  std::array<Clock::time_point, kMaxFigures> wrote_at_{};  // the game's last write to the toy, also one that changed nothing
  std::vector<ToyVerdict> answers_;                        // Answer, for the next step
  // The game's changes to written_: a number per block that grows with each one, when the last one was, and whether the
  // toy's save has seen it.
  std::array<std::array<uint32_t, kBlockCount>, kMaxFigures> wrote_{};
  std::array<uint32_t, kMaxFigures> changes_{};
  std::array<Clock::time_point, kMaxFigures> changed_at_{};
  std::array<bool, kMaxFigures> changed_{};
  // Close: the time it may take, from the first step that sees it (bridge thread).
  std::atomic<bool> closing_{false};
  std::atomic<bool> closed_{false};
  std::chrono::milliseconds close_limit_{}, close_longest_limit_{};
  std::condition_variable closed_cv_;
  // The newest light per command and side (C: one, J / L: per side byte), and whether it still has
  // to go out.
  std::map<uint16_t, std::pair<Report, bool>> lights_;
  // Options::trap_light_like_wiiu: until when the trap light shows a copied side light (then dark),
  // the game's own newest trap light (lit while it has a trap read), and whether lights_ holds a
  // changed trap light that the game's own goes back to when the setting is turned off.
  std::optional<Clock::time_point> trap_flash_until_;
  // When the trap light's present flash began after a dark spell (its fade in; TakeLight computes the brightness:
  // up over kTrapFadeIn, full until trap_flash_until_, down over kTrapFadeOut).
  std::optional<Clock::time_point> trap_lit_since_;
  // Starts or extends the trap light's flash (a side light step or the voice), lit at least until now + hold; with
  // `exact` (the voice: it knows when the villain stops) until now + hold even when a side light step held it longer.
  // Under mu_.
  void TrapFlash(Clock::time_point now, Clock::duration hold, bool exact = false);
  // The voice's last audible piece (OnVoice): while it is recent, the side light steps hold only as long as the voice.
  std::optional<Clock::time_point> voice_heard_;
  std::optional<Report> game_trap_;
  bool trap_overridden_ = false;
  // The game's newest 'V' (OnLightModulation).
  std::optional<Report> game_modulation_;
  // The light log (OnLight), per light keyed like lights_ (J and L only): how many lines, and when the last one
  // went out.
  struct LightLog {
    int lines = 0;
    Clock::time_point logged{};
  };
  std::map<uint16_t, LightLog> light_log_;
  // The game's newest speaker switch, and whether it still has to go out.
  std::optional<Report> speaker_switch_;
  bool speaker_switch_due_ = false;
  // Answered by the real portal (bridge thread writes, any thread reads).
  std::atomic<bool> real_speaker_{false};
};

}  // namespace skylanders::portal
