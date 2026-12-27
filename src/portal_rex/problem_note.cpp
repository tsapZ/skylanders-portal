#include "portal_rex/problem_note.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <future>
#include <iterator>
#include <memory>
#include <optional>
#include <span>
#include <string>
#include <thread>
#include <unordered_map>
#include <utility>
#include <vector>

#include <imgui.h>
#include <rex/cvar.h>
#if __has_include(<rex/graphics/util/draw_list.h>)  // an SDK from before it: no lists
#include <rex/graphics/util/draw_list.h>
#define SKYLANDERS_DRAW_LIST 1
#endif
#include <rex/input/input.h>
#include <rex/logging.h>
#include <rex/ui/imgui_dialog.h>
#include <rex/ui/imgui_drawer.h>
#include <rex/ui/keybinds.h>
#if __has_include(<rex/ui/session_health.h>)
#include <rex/ui/session_health.h>
#define SKYLANDERS_SESSION_HEALTH 1
#endif
#include <rex/ui/windowed_app_context.h>

#if defined(_WIN32)
#include <windows.h>
#endif

#include "dev/where.h"
#include "portal/texts.h"
#include "portal_rex/menu_draw.h"
#include "portal_rex/portal_look.h"
#include "portal_rex/pc_facts.h"
#include "portal_rex/picture_check.h"
#include "portal_rex/png_file.h"
#include "portal_rex/portal_menu.h"
#include "portal_rex/portal_menu_input.h"
#include "portal_rex/problem_report.h"
#include "portal_rex/utf8_path.h"

namespace skylanders {
namespace {

using namespace menu_draw;
using Clock = std::chrono::steady_clock;

const char* Tr(const char* en, const char* de) { return texts::Pick(GermanText(), en, de); }

// How evenly the pictures came up to this moment: the FPS lines of the log may be ten minutes old.
void LogSession() {
#ifdef SKYLANDERS_SESSION_HEALTH
  rex::ui::LogSessionHealth("problem noted");
#endif
}

// The message after a note without a report file (F12 without a picture, or the file couldn't be written).
const char* NotedText() {
  return Tr("Problem noted.\n"
            "\"Report a problem\" in Core of Light includes it.",
            "Problem notiert.\n"
            "\xE2\x80\x9EProblem melden\xE2\x80\x9C in Core of Light nimmt es mit.");
}

// The message after F12: the picture waits for the next report.
const char* KeptText() {
  return Tr("Picture kept for your next report.\n"
            "To send it: F4, Game, Report a problem.",
            "Bild gemerkt f\xC3\xBCr deinen n\xC3\xA4" "chsten Bericht.\n"
            "Zum Melden: F4, Spiel, Problem melden.");
}

// When the program started, for "running for" in the note.
const Clock::time_point g_started = Clock::now();

struct Kind {
  const char* en;
  const char* de;
};
// texts: 0 with 1
constexpr Kind kKinds[] = {
    {"Picture or graphics", "Grafikfehler"},
    {"Sound", "Ton"},
    {"Controls", "Steuerung"},
    {"Portal or figures", "Portal oder Figuren"},
    {"Freezes or crashes", "H\xC3\xA4ngt oder st\xC3\xBCrzt ab"},
    {"Saves", "Spielstand"},
    {"Something else", "Etwas anderes"},
};
// The two questions after the kind, one press each; the first answer is the one for "I don't know".
// texts: 0 with 1
constexpr Kind kSince[] = {
    {"Not sure", "Wei\xC3\x9F nicht"},
    {"Just now", "Gerade eben"},
    {"Since the level began", "Seit das Level angefangen hat"},
    {"Since an update", "Seit einem Update"},
    {"Always", "Schon immer"},
};
// texts: 0 with 1
constexpr Kind kAgain[] = {
    {"Not tried", "Nicht probiert"},
    {"Yes, it comes back every time", "Ja, es kommt jedes Mal wieder"},
    {"No, it was gone", "Nein, dann war es weg"},
};

// The program's own name ("swapforcerecompiled"), which says the game.
std::string ProgramName() {
#if defined(_WIN32)
  wchar_t path[MAX_PATH] = {};
  if (GetModuleFileNameW(nullptr, path, MAX_PATH)) return Utf8Path(std::filesystem::path(path).stem());
#elif defined(__linux__)
  std::error_code ec;
  const std::filesystem::path exe = std::filesystem::read_symlink("/proc/self/exe", ec);
  if (!ec && !exe.empty()) return Utf8Path(exe.stem());
#endif
  return "game";
}

// The settings a picture or speed problem most often depends on, "name=value, ..." (only those this
// game has; an empty value is a setting switched off, e.g. scene_size), so a note says them without
// the log (Core of Light #76, imafuturecorpse: the picture, the place and the settings at once).
std::string SettingsText() {
  static constexpr const char* kNames[] = {
      "gpu_backend",       "render_target_path_d3d12", "resolution_scale", "scene_size",
      "present_effect",    "frame_rate_limit",         "vsync",            "fullscreen",
      "draw_resolution_scale_threshold", "gpu_native_surfaces", "anisotropic_override",
      "bloom_strength",    "swap_post_effect",         "portal_mode",      "language",
      "button_prompts"};
  std::string text;
  for (const char* name : kNames) {
    if (!rex::cvar::GetFlagInfo(name)) continue;  // not in this game
    text += (text.empty() ? "" : ", ") + std::string(name) + "=" + rex::cvar::GetFlagByName(name);
  }
  return text;
}

// A setting that holds the player's own words or files, whatever its value looks like: Core of Light starts each game with
// the profile's name in user_name, and a figure's file can be named after its owner (code review 2026-12-22).
bool OwnWords(std::string_view name) {
  for (std::string_view own : {"user_name", "portal_figure", "portal_swap_row", "mods", "input_script", "input_record", "cl",
                               "dump_shaders", "dump_source"}) {
    if (name == own) return true;
  }
  for (std::string_view end : {"_dir", "_root", "_roots", "_path", "_file"}) {
    if (name.ends_with(end)) return true;
  }
  return false;
}

// Short and without a slash, a space or an @.
bool Tame(const std::string& value) {
  return value.size() <= 40 && value.find_first_of("/\\@ \"'\r\n") == std::string::npos;
}

// Every setting that isn't at its default, "name=value (default), ...": the difference to a fresh start is what explains a
// problem only one player has. Never a folder, a file or a text of the player's own (OwnWords; others that hold a slash, a
// space or an @).
std::string ChangedSettingsText() {
  std::string text;
  for (const std::string& name : rex::cvar::ListModifiedFlags()) {
    const rex::cvar::FlagEntry* info = rex::cvar::GetFlagInfo(name);
    if (!info || info->type == rex::cvar::FlagType::Command || name == "settings_version") continue;
    const std::string default_value = info->default_value;  // copied: the pointer lasts until the registry changes
    const std::string value = rex::cvar::GetFlagByName(name);
    text += (text.empty() ? "" : ", ") + name + "=" + SettingForLog(name, value) + " (" +
            (Tame(default_value) ? default_value : "<own>") + ")";
  }
  return text.empty() ? "none" : text;
}

// What a note holds: taken on the UI thread when it is made (TakeNote), saved by SaveNote.
struct Note {
  std::string kind;   // kKinds' English name, or the quick note's
  std::string words;  // typed by the player, may be empty
  std::string since, again;  // kSince' and kAgain's English text; empty in a quick note
  std::string portal, place, settings, screens, helpers;
  std::tm when{};
  long long ran = 0;  // seconds since the program started
  bool has_picture = false;
  int picture_w = 0, picture_h = 0;
  std::vector<uint8_t> picture;
  std::filesystem::path base;  // in the logs folder, without an extension: the note's own name (NoteName)
  std::shared_ptr<PictureCheck> check;  // whether the picture is only old data on the graphics card
};

// base + ".txt" without path::string() (it throws for a folder name outside the Windows code page).
std::filesystem::path WithExtension(const std::filesystem::path& base, const char* extension) {
  return std::filesystem::path(base.native() + std::filesystem::path(extension).native());
}

// problem-<date> in the logs folder, problem-<date>-2 and on when that name is taken.
std::filesystem::path NoteName(const std::tm& when) {
  std::error_code ec;
  const std::filesystem::path dir = std::filesystem::current_path(ec) / "logs";
  std::filesystem::create_directories(dir, ec);
  char stamp[32];
  std::strftime(stamp, sizeof(stamp), "%Y-%m-%d-%H%M%S", &when);
  std::filesystem::path base = dir / (std::string("problem-") + stamp);
  for (int n = 2; std::filesystem::exists(WithExtension(base, ".txt"), ec); ++n) {
    base = dir / (std::string("problem-") + stamp + "-" + std::to_string(n));
  }
  return base;
}

// The list of what the game drew in the frame after the note's picture, <name>.drawlist beside the note: numbers only (the
// SDK's draw_list.h). A wrong picture on one player's PC only can be laid beside the same place on another PC with it. Not
// .txt, which would make it a note of its own.
constexpr const char* kDrawList = ".drawlist";

// The list of a cancelled note that the game was just writing (DropDrawList). UI thread.
std::filesystem::path g_unwanted_list;
void RemoveUnwantedList() {
  std::error_code ec;
  if (!g_unwanted_list.empty()) std::filesystem::remove(std::exchange(g_unwanted_list, {}), ec);
}

// A note of this moment: the picture first, as close to the key press as can be, then the place,
// the portal and the settings. `keep_reloaded`: the picture check's second picture is kept in any case. UI thread.
Note TakeNote(std::string kind, bool keep_reloaded) {
  RemoveUnwantedList();
  Note note;
  note.has_picture = CaptureGamePicture(note.picture_w, note.picture_h, note.picture);
  note.kind = std::move(kind);
  note.portal = PortalFiguresText();
  note.place = dev::PlaceText();
  note.settings = SettingsText();
  note.screens = ScreensText();
  note.helpers = HelpersText();
  const std::time_t now = std::time(nullptr);
#if defined(_WIN32)
  localtime_s(&note.when, &now);
#else
  localtime_r(&now, &note.when);
#endif
  note.ran = std::chrono::duration_cast<std::chrono::seconds>(Clock::now() - g_started).count();
  note.base = NoteName(note.when);
#if defined(SKYLANDERS_DRAW_LIST)
  rex::graphics::RequestDrawList(WithExtension(note.base, kDrawList));
#endif
  note.check = PictureCheck::Start(note.base, note.picture_w, note.picture_h, note.picture, keep_reloaded);
  return note;
}

// The draw list of a note that isn't made after all: called off while the game hasn't drawn since, else deleted. One in the
// middle of being written goes with the next note, or when the game closes. UI thread.
void DropDrawList([[maybe_unused]] const std::filesystem::path& note) {
#if defined(SKYLANDERS_DRAW_LIST)
  std::filesystem::path list = WithExtension(note, kDrawList), asked;
  if (rex::graphics::TakeDrawListRequest(asked)) {
    if (asked == list) return;
    rex::graphics::RequestDrawList(std::move(asked));  // another one's
  }
  std::error_code ec;
  if (!std::filesystem::remove(list, ec)) g_unwanted_list = std::move(list);
#endif
}

// Puts the draw lists of these notes at the end of a report, a part each, as the report's other parts. UI thread; each was
// written a frame or two after its note.
size_t AddDrawLists(const std::filesystem::path& report, const std::vector<std::filesystem::path>& notes) {
  size_t added = 0;
  for (const std::filesystem::path& note : notes) {
    std::ifstream in(WithExtension(note, kDrawList), std::ios::binary);
    if (!in) continue;
    const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    if (text.empty()) continue;
    std::ofstream out(report, std::ios::binary | std::ios::app);
    out << "\n===== draw list of " << Utf8Path(note.filename()) << " =====\n" << text;
    out.close();
    if (out) ++added;
  }
  return added;
}

// Pictures being packed on their threads; a note made while two are still at it keeps no picture,
// so a burst of notes can't pile up frames (about 15 MB each at 2x) and threads.
std::atomic<int> g_pictures_packing{0};
constexpr int kMaxPicturesPacking = 2;  // a report gets one more: its own picture matters most, also right after two F12

// Threads that still write or copy a picture; closing the game waits a moment for them (FinishProblemPictures).
std::atomic<int> g_pictures_under_way{0};
struct PictureUnderWay {
  ~PictureUnderWay() { g_pictures_under_way.fetch_sub(1); }
};

// Saves a note into the logs folder as problem-<date>.txt (problem-<date>-2 and on when that name is
// taken) and its picture as .png beside it. The text is written here and now, which also takes the
// name: a crash or a closed window right after it keeps the note (the game exits without tidying
// up). The picture is packed on a thread, as a 2x picture takes a moment that would hold up the
// screen. UI thread.
struct SavedNote {
  std::string name;      // the note's file name without extension
  bool checked = false;  // the picture check was over, its lines are in the note
  bool picture = false;  // it is being packed as <name>.png
  std::filesystem::path picture_file;     // that file, with `picture`
  std::shared_future<bool> picture_done;  // with `picture`: whether it could be written, once it is packed
  // Asked for with `second_picture`, and only with a picture: set it to where a copy goes once it is packed, or to nothing.
  std::optional<std::promise<std::filesystem::path>> copy_to;
};
SavedNote SaveNote(Note note, bool second_picture = false) {
  const std::filesystem::path base = note.base;
  const std::string name = Utf8Path(base.filename());
  const bool packing = note.has_picture && g_pictures_packing.fetch_add(1) < kMaxPicturesPacking + (second_picture ? 1 : 0);
  if (note.has_picture && !packing) g_pictures_packing.fetch_sub(1);
  char when[64];
  std::strftime(when, sizeof(when), "%Y-%m-%d %H:%M:%S", &note.when);
  char running[32];
  std::snprintf(running, sizeof(running), "%lld:%02lld:%02lld", note.ran / 3600, note.ran / 60 % 60,
                note.ran % 60);
  {
    std::ofstream out(WithExtension(base, ".txt"), std::ios::binary);
    out << "Problem noted in the game\n"
        << "Game: " << ProgramName() << "\n"
        << "When: " << when << " (running for " << running << ")\n"
        << "Kind: " << note.kind << "\n"
        << "Note: " << note.words << "\n";
    if (!note.since.empty()) out << "Since when: " << note.since << "\n";
    if (!note.again.empty()) out << "Again after a restart: " << note.again << "\n";
    out
        << "On the portal: " << (note.portal.empty() ? "nothing" : note.portal) << "\n";
    // Where the player was when the note was made (games that report it, dev/where.h).
    if (!note.place.empty()) out << "Where: " << note.place << "\n";
    if (!note.screens.empty()) out << "Screens: " << note.screens << "\n";
    if (!note.helpers.empty()) out << "Overlays and helpers in the game: " << note.helpers << "\n";
    out << "Settings: " << note.settings << "\n"
        << "Picture: "
        << (packing ? name + ".png" : note.has_picture ? std::string("none (the last ones were still being saved)")
                                                       : std::string("none"))
        << "\n";
  }
  SavedNote saved;
  if (const std::string lines = note.check->LinesOrLater(WithExtension(base, ".txt"), {}); !lines.empty()) {
    std::ofstream out(WithExtension(base, ".txt"), std::ios::binary | std::ios::app);
    out << lines;
    saved.checked = true;
  }
  saved.name = name;
  saved.picture = packing;
  if (packing) {
    saved.picture_file = WithExtension(base, ".png");
    std::promise<bool> done;
    saved.picture_done = done.get_future().share();
    std::optional<std::future<std::filesystem::path>> copy_to;
    if (second_picture) copy_to = saved.copy_to.emplace().get_future();
    g_pictures_under_way.fetch_add(1);
    std::thread([png = saved.picture_file, w = note.picture_w, h = note.picture_h,
                 rgba = std::move(note.picture), copy_to = std::move(copy_to), done = std::move(done)]() mutable {
      const PictureUnderWay under_way;
      const bool written = WritePng(png, w, h, rgba.data());
      g_pictures_packing.fetch_sub(1);
      done.set_value(written);
      if (!copy_to) return;
      const std::filesystem::path copy = copy_to->get();
      if (copy.empty()) return;
      std::error_code copy_error;
      if (written) std::filesystem::copy_file(png, copy, std::filesystem::copy_options::overwrite_existing, copy_error);
      if (!written || copy_error) REXLOG_WARN("Problem report: the picture could not be put next to it ({})", copy_error.message());
    }).detach();
  }
  return saved;
}

// The pictures of the quick notes (F12) of this session that no report took along yet, the newest last. A problem is often
// over when its report is written: the zeppelin of SSA #81 was reported from the hub, minutes later. UI thread.
struct KeptPicture {
  std::filesystem::path note;  // Note::base, for its draw list
  std::filesystem::path file;
  std::shared_future<bool> done;
  std::shared_ptr<PictureCheck> check;
};
std::vector<KeptPicture> g_kept_pictures;
constexpr size_t kMaxKeptPictures = 3;

// Puts them next to `report` as <its name>-F12-1.png and on, the oldest first, and forgets them. On a thread: the last one may
// still be packing. Returns how many. UI thread.
size_t TakeKeptPicturesAlong(const std::filesystem::path& report) {
  if (report.empty() || g_kept_pictures.empty()) return 0;
  const size_t count = g_kept_pictures.size();
  std::filesystem::path base = report;
  base.replace_extension();
  for (size_t i = 0; i < count; ++i) {  // where the picture check found something
    g_kept_pictures[i].check->CopyPictureTo(WithExtension(base, ("-F12-" + std::to_string(i + 1) + "-reloaded.png").c_str()));
  }
  g_pictures_under_way.fetch_add(1);
  std::thread([base, pictures = std::move(g_kept_pictures)] {
    const PictureUnderWay under_way;
    int number = 0;
    for (const KeptPicture& picture : pictures) {
      const std::string ending = "-F12-" + std::to_string(++number) + ".png";
      std::error_code ec;
      if (picture.done.get()) {
        std::filesystem::copy_file(picture.file, WithExtension(base, ending.c_str()),
                                   std::filesystem::copy_options::overwrite_existing, ec);
        if (!ec) continue;
      }
      REXLOG_WARN("Problem report: picture {} kept with F12 could not be put next to it ({})", number, ec.message());
    }
  }).detach();
  g_kept_pictures.clear();  // moved from: empty in any case from here on
  return count;
}

// Edges for one controller: up / down with repeat, A, B.
class Pad {
 public:
  struct Edges {
    bool up = false, down = false, accept = false, back = false;
  };
  Edges Read(const rex::input::X_INPUT_GAMEPAD& pad) {
    Edges e;
    const uint16_t buttons = pad.buttons;
    auto pressed = [&](uint16_t bit) { return (buttons & bit) && !(prev_ & bit); };
    const float ly = float(int16_t(pad.thumb_ly)) / 32767.0f;
    const bool up_held = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_UP) || ly > 0.55f;
    const bool down_held = (buttons & rex::input::X_INPUT_GAMEPAD_DPAD_DOWN) || ly < -0.55f;
    // The first read only notes what is held already (the A that chose "Problem melden" in the
    // settings menu is still down), so only new presses count.
    if (!seen_) {
      seen_ = true;
      prev_ = buttons;
      up_ = up_held;
      down_ = down_held;
      return e;
    }
    const auto now = Clock::now();
    auto repeat = [&](bool held, bool& was, Clock::time_point& next) {
      bool fire = false;
      if (held && !was) {
        fire = true;
        next = now + std::chrono::milliseconds(380);
      } else if (held && now >= next) {
        fire = true;
        next = now + std::chrono::milliseconds(110);
      }
      was = held;
      return fire;
    };
    e.up = repeat(up_held, up_, up_next_);
    e.down = repeat(down_held, down_, down_next_);
    e.accept = pressed(rex::input::X_INPUT_GAMEPAD_A);
    e.back = pressed(rex::input::X_INPUT_GAMEPAD_B);
    prev_ = buttons;
    return e;
  }
 private:
  bool seen_ = false;
  uint16_t prev_ = 0;
  bool up_ = false, down_ = false;
  Clock::time_point up_next_, down_next_;
};

class ProblemNoteDialog final : public rex::ui::ImGuiDialog {
 public:
  ProblemNoteDialog(rex::ui::ImGuiDrawer* drawer, std::function<void()> on_done)
      : ImGuiDialog(drawer), on_done_(std::move(on_done)) {
    // The picture first, before anything of the dialog could be in it (the guest output has no
    // menus anyway); the place, the portal and the settings of this moment with it (TakeNote).
    note_ = TakeNote({}, true);
    base_ = note_.base;
    check_ = note_.check;
    menu_input::SetMenuOpen(true);
    menu_input::SetMenuCloser([this] { Close(); });
    REXLOG_INFO("Problem note: opened ({})", note_.has_picture ? "picture kept" : "no picture");
  }
  ~ProblemNoteDialog() override {
    if (done_) return;
    if (!saved_) DropNote();
    menu_input::SetMenuOpen(false);
  }

  void Close() {
    if (done_) return;
    done_ = true;
    if (!saved_) DropNote();
    menu_input::SetMenuOpen(false);
    if (on_done_) on_done_();
  }

 protected:
  void OnDraw(ImGuiIO& io) override {
    if (done_) return;
    SetScale(io.DisplaySize.y / 1080.0f);
    HandlePads();
    if (done_) return;
    ImGui::SetNextWindowPos({0, 0});
    ImGui::SetNextWindowSize(io.DisplaySize);
    ImGui::Begin("##problem_note", nullptr,
                 ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoBackground |
                     ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoNav);
    ImDrawList* dl = ImGui::GetWindowDrawList();
    const float W = io.DisplaySize.x, H = io.DisplaySize.y;
    dl->AddRectFilled({0, 0}, {W, H}, Rgba(6, 10, 30, 140));
    const float pw = std::min(W * 0.8f, S(980));
    const float row_h = S(56);
    // The same height for all three lists, so the panel doesn't jump.
    const float ph = S(250) + float(std::size(kKinds)) * (row_h + S(8));
    const std::span<const Kind> rows = Rows();
    const ImVec2 p0{(W - pw) / 2, (H - ph) / 2}, p1{(W + pw) / 2, (H + ph) / 2};
    DrawPanel(dl, p0, p1);
    OutlinedLabel(dl, TitleFont(), S(40), {p0.x + S(36), p0.y + S(22)}, kGold,
                  Tr("REPORT A PROBLEM", "PROBLEM MELDEN"), S(2.0f));
    Label(dl, BoldFont(), S(20), {p0.x + S(38), p0.y + S(80)}, kDim,
          step_ == 1 ? Tr("Since when?", "Seit wann?")
          : step_ == 2 ? Tr("Does it come back after you restart the game?", "Kommt es nach einem Neustart des Spiels wieder?")
          : note_.has_picture ? Tr("The picture of this moment is kept. What's wrong?",
                            "Das Bild von gerade eben wird gespeichert. Was passt nicht?")
                       : Tr("What's wrong?", "Was passt nicht?"),
          pw - S(76));
    // A few words with the keyboard, with the first list (Enter goes on too).
    bool enter = false;
    if (step_ == 0) {
      ImGui::SetCursorScreenPos({p0.x + S(38), p0.y + S(118)});
      ImGui::PushItemWidth(pw - S(76));
      if (first_frame_) {
        ImGui::SetKeyboardFocusHere();
        first_frame_ = false;
      }
      enter = ImGui::InputTextWithHint("##note", Tr("A few words (keyboard, optional)",
                                                     "Kurz beschreiben (Tastatur, freiwillig)"),
                                       words_, sizeof(words_), ImGuiInputTextFlags_EnterReturnsTrue);
      ImGui::PopItemWidth();
      // Words without a kind: "Something else", the words say it.
      if (enter && chosen_[0] < 0) chosen_[0] = int(std::size(kKinds)) - 1;
    } else {
      enter = ImGui::IsKeyPressed(ImGuiKey_Enter, false);
    }
    float y = p0.y + S(step_ == 0 ? 176 : 130);
    for (int i = 0; i < int(rows.size()); ++i) {
      const ImVec2 r0{p0.x + S(36), y}, r1{p1.x - S(36), y + row_h};
      const bool hovered = ImGui::IsMouseHoveringRect(r0, r1);
      if (hovered && (io.MouseDelta.x != 0 || io.MouseDelta.y != 0)) chosen_[step_] = i;
      const bool chosen = i == chosen_[step_];
      DrawListRow(dl, r0, r1, chosen);
      Label(dl, BoldFont(), S(24), {r0.x + S(20), CapCentredY((r0.y + r1.y) / 2, S(24))}, kWhite,
            Tr(rows[i].en, rows[i].de));
      if (hovered && ImGui::IsMouseClicked(ImGuiMouseButton_Left)) {
        chosen_[step_] = i;
        next_ = true;
      }
      y += row_h + S(8);
    }
    float x = p0.x + S(38);
    const float hy = p1.y - S(48);
    x += Hint(dl, {x, hy}, "A", kAcceptGreen, step_ == 2 ? Tr("Save", "Speichern") : Tr("Next", "Weiter"), true);
    Hint(dl, {x, hy}, "B", kBackRed, step_ == 0 ? Tr("Cancel", "Abbrechen") : Tr("Back", "Zur\xC3\xBC" "ck"), true, "Esc");
    ImGui::End();
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow, true)) Move(-1);
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow, true)) Move(+1);
    if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) Back();
    if (enter) next_ = true;
    if (next_ && !done_) Next();
  }

 private:
  // Cancelled: no note, so no list and no check either.
  void DropNote() {
    DropDrawList(base_);
    check_->Drop();
  }

  std::span<const Kind> Rows() const {
    if (step_ == 1) return kSince;
    if (step_ == 2) return kAgain;
    return kKinds;
  }

  void Move(int by) { chosen_[step_] = std::clamp(chosen_[step_] + by, 0, int(Rows().size()) - 1); }

  void Back() {
    if (step_ == 0) Close();
    else --step_;
  }

  // A, a click or Enter: the next list, after the last one the note. Nothing before a kind is chosen.
  void Next() {
    next_ = false;
    if (chosen_[step_] < 0) return;
    if (step_ == 2) Save();
    else ++step_;
  }

  void HandlePads() {
    Pad::Edges e;
    for (const menu_input::ConnectedDevice& device : menu_input::ConnectedDevices()) {
      if (!device.pollable || device.guest) continue;  // the co-op guest steers none of the host's screens
      const auto pad = menu_input::ReadPad(device.id);
      if (!pad) continue;
      const Pad::Edges r = pads_[uint64_t(device.id)].Read(*pad);
      e.up |= r.up;
      e.down |= r.down;
      e.accept |= r.accept;
      e.back |= r.back;
    }
    if (e.up) Move(-1);
    if (e.down) Move(+1);
    if (e.back) Back();
    if (e.accept) next_ = true;
  }

  void Save() {
    const char* kind = kKinds[chosen_[0]].en;
    note_.kind = kind;
    note_.words = words_;
    note_.since = kSince[chosen_[1]].en;
    note_.again = kAgain[chosen_[2]].en;
    const std::string place = note_.place;
    SavedNote saved = SaveNote(std::move(note_), true);
    saved_ = true;
    const std::string& name = saved.name;
    std::string report_error;
    LogSession();  // before the report takes the log along
    const std::filesystem::path report = WriteGameProblemReport(ProgramName(), report_error);
    REXLOG_WARN("Problem noted by the player: {}{}{} ({}.txt)", kind, words_[0] ? ": " : "",
                words_, name);
    // Its picture goes along, with the report's name and .png, and the ones kept with F12 before (the owner, 2026-12-24:
    // first only for a report about the picture, the same evening for every kind). They stay on the player's own PC: what is
    // sent is what the player attaches.
    const bool with_picture = saved.copy_to && !report.empty();
    if (saved.copy_to) {
      std::filesystem::path beside = report;
      saved.copy_to->set_value(with_picture ? beside.replace_extension(".png") : std::filesystem::path());
    }
    if (!report.empty()) {
      std::vector<std::filesystem::path> notes{base_};
      for (const KeptPicture& picture : g_kept_pictures) notes.push_back(picture.note);
      REXLOG_INFO("Problem report: {} draw list(s) in it", AddDrawLists(report, notes));
      std::filesystem::path reloaded = report;
      check_->CopyPictureTo(WithExtension(reloaded.replace_extension(), "-reloaded.png"));
      // The note in the report has the check's lines, unless it takes longer than the player.
      const std::string heading = "\n===== picture check of " + name + ".txt =====\n";
      if (!saved.checked) {
        if (const std::string lines = check_->LinesOrLater(report, heading); !lines.empty()) {
          std::ofstream out(report, std::ios::binary | std::ios::app);
          out << heading << lines;
        }
      }
    }
    const size_t kept = TakeKeptPicturesAlong(report);
    const size_t pictures = kept + (with_picture ? 1 : 0);
    // The files' names are for the log, the message on the screen only says where to look (the owner, 2026-12-24: it was
    // one line wider than the screen).
    if (!report.empty()) {
      REXLOG_INFO("Problem report: {}, picture {}", Utf8Path(report.filename()),
                  with_picture    ? "next to it"
                  : saved.picture ? name + ".png in the logs folder"
                                  : std::string("none"));
      if (kept) REXLOG_INFO("Problem report: {} earlier picture(s) kept with F12 go along", kept);
    }
    if (!place.empty()) REXLOG_INFO("Where (problem note): {}", place);
    if (report.empty()) {
      REXLOG_WARN("Problem report not written: {}", report_error);
      ShowPortalToast(NotedText());
    } else {
#if defined(_WIN32)
      const char* where = pictures > 1 ? Tr("Report saved on your desktop, the pictures follow.",
                                            "Bericht liegt auf deinem Desktop, die Bilder folgen gleich.")
                          : pictures   ? Tr("Report saved on your desktop, the picture follows.",
                                            "Bericht liegt auf deinem Desktop, das Bild folgt gleich.")
                                       : Tr("Report saved on your desktop.", "Der Bericht liegt auf deinem Desktop.");
#else
      // Linux puts it in ~/Documents (problem_report.cpp ReportFolder), not on the desktop (CoL #135).
      const char* where = pictures > 1 ? Tr("Report saved in your Documents folder, the pictures follow.",
                                            "Bericht liegt im Ordner Dokumente, die Bilder folgen gleich.")
                          : pictures   ? Tr("Report saved in your Documents folder, the picture follows.",
                                            "Bericht liegt im Ordner Dokumente, das Bild folgt gleich.")
                                       : Tr("Report saved in your Documents folder.", "Der Bericht liegt im Ordner Dokumente.");
#endif
      ShowPortalToast(std::string(where) + "\n" +
                      Tr("Drop it into your Discord post or GitHub issue.",
                         "H\xC3\xA4ng ihn an deinen Discord- oder GitHub-Beitrag."));
    }
    Close();
  }

  std::function<void()> on_done_;
  bool done_ = false;
  bool saved_ = false;
  std::filesystem::path base_;  // the note's, also after it is saved
  std::shared_ptr<PictureCheck> check_;
  bool first_frame_ = true;
  bool next_ = false;
  int step_ = 0;                // the kind, since when, again after a restart
  int chosen_[3] = {-1, 0, 0};  // the row of each list; no kind at first
  char words_[200] = {};
  Note note_;
  std::unordered_map<uint64_t, Pad> pads_;
};

rex::ui::ImGuiDrawer* g_drawer = nullptr;
rex::ui::WindowedAppContext* g_app_context = nullptr;
std::unique_ptr<ProblemNoteDialog> g_dialog;  // UI thread only

}  // namespace

void RegisterProblemNote(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context) {
  g_drawer = drawer;
  g_app_context = app_context;
  // For a report without a note; the helpers load into the game later, so they are in the notes only.
  if (const std::string screens = ScreensText(); !screens.empty()) REXLOG_INFO("Screens: {}", screens);
  REXLOG_INFO("Settings that differ from the defaults: {}", ChangedSettingsText());
  // F12: the quick note. F12 is free in the games (the SDK has F3, F4, F7 and the backtick; the
  // menus F2, F4, F5, F6, F8, F9); F10 is a Windows menu key and Print a Windows screenshot key.
  // Under a debugger Windows takes F12 for itself (a break), so there the key does nothing.
  rex::ui::RegisterBind("bind_quick_problem_note", "F12",
                        "Note a problem at once: the picture, the place and the settings, no menu",
                        [] { QuickProblemNote(); });
}

std::string SettingForLog(const std::string& name, const std::string& value) {
  return Tame(value) && !OwnWords(name) ? value : "<own>";
}

std::string QuickProblemNoteKey() {
  std::string key = rex::cvar::GetFlagByName("bind_quick_problem_note");
  if (const auto comma = key.find(','); comma != std::string::npos) key.resize(comma);
  return key.empty() ? "F12" : key;
}

void QuickProblemNote() {
  // Not over a menu or the note dialog (the picture would be of the game behind it, the keys are
  // theirs). One note per press: the binds also get Windows' key repeats (about every 30 ms after
  // half a second), so a call within 0.7 s of the one before belongs to the same press or a double
  // press and is left out, the hold going on resetting that time.
  static Clock::time_point last_call{};
  const Clock::time_point now = Clock::now();
  const bool repeat = last_call != Clock::time_point{} && now - last_call < std::chrono::milliseconds(700);
  last_call = now;
  if (repeat || !g_drawer || g_dialog || menu_input::MenuOpen()) return;
  Note note = TakeNote("Picture or graphics (quick note, " + QuickProblemNoteKey() + ")", false);
  const std::string place = note.place;
  const std::filesystem::path base = note.base;
  const std::shared_ptr<PictureCheck> check = note.check;
  const SavedNote saved = SaveNote(std::move(note));
  const std::string& name = saved.name;
  if (saved.picture) {
    if (g_kept_pictures.size() >= kMaxKeptPictures) g_kept_pictures.erase(g_kept_pictures.begin());
    g_kept_pictures.push_back({base, saved.picture_file, saved.picture_done, check});
  }
  REXLOG_WARN("Problem noted by the player: quick note ({}.txt)", name);
  LogSession();
  if (!place.empty()) REXLOG_INFO("Where (problem note): {}", place);
  ShowPortalToast(saved.picture ? KeptText() : NotedText());
}

void OpenProblemNote() {
  if (!g_drawer || !g_app_context || g_dialog || menu_input::MenuOpen()) return;
  g_dialog = std::make_unique<ProblemNoteDialog>(g_drawer, [] {
    g_app_context->CallInUIThreadDeferred([] { g_dialog.reset(); });
  });
}

bool FinishProblemPictures(std::chrono::milliseconds limit) {
  const auto until = std::chrono::steady_clock::now() + limit;
  while (g_pictures_under_way.load() > 0 || PictureCheckUnderWay()) {
    if (std::chrono::steady_clock::now() >= until) return false;
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  }
  return true;
}

void ShutdownProblemNote() {
  g_dialog.reset();
  ShutdownPictureCheck();
  RemoveUnwantedList();
  // A log without this line is a session that crashed, hung or was ended from outside.
  if (g_drawer) REXLOG_INFO("Session: closed");
  g_drawer = nullptr;
}

}  // namespace skylanders
