#include "portal/shared_files.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iterator>
#include <set>
#include <system_error>
#include <thread>
#include <utility>

#ifdef _WIN32
#include <io.h>
#else
#include <unistd.h>
#endif

#include "portal/figure_catalog.h"
#include "portal/figure_file.h"
#include "portal/figure_wish.h"

namespace skylanders::portal {

namespace {

constexpr std::string_view kHeader = "shared progress 1";
constexpr std::string_view kEnd = "end";  // the last line: without it the file was cut off
constexpr std::chrono::milliseconds kNotesWait{500};

std::string Lower(std::string text) {
  std::ranges::transform(text, text.begin(), [](char c) { return c >= 'A' && c <= 'Z' ? char(c - 'A' + 'a') : c; });
  return text;
}

std::string Utf8(const std::filesystem::path& path) {
  const std::u8string text = path.generic_u8string();
  return std::string(text.begin(), text.end());
}

uint32_t Uid(const FigureData& data) {
  return uint32_t(data[0]) | uint32_t(data[1]) << 8 | uint32_t(data[2]) << 16 | uint32_t(data[3]) << 24;
}

// One file under two spellings. The system is only asked for files of the same name: it opens both, and a folder has hundreds.
bool SameFile(const std::filesystem::path& a, const std::filesystem::path& b) {
  if (a.lexically_normal() == b.lexically_normal()) return true;
  std::error_code ec;
  return Lower(Utf8(a.filename())) == Lower(Utf8(b.filename())) && std::filesystem::equivalent(a, b, ec);
}

// Only when the system says that nothing is there: a file or drive that can't be asked for a moment isn't gone.
bool IsGone(const std::filesystem::path& path) {
  std::error_code ec;
  return std::filesystem::status(path, ec).type() == std::filesystem::file_type::not_found;
}

// How a file goes by in the notes; empty when it isn't under the folder.
std::string KeyOf(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  const std::filesystem::path rel = file.lexically_normal().lexically_relative(figures_dir.lexically_normal());
  if (rel.empty() || *rel.begin() == ".." || rel == ".") return {};
  return Utf8(rel);
}
std::filesystem::path FileOf(const std::string& key, const std::filesystem::path& figures_dir) {
  return figures_dir / std::filesystem::path(std::u8string(key.begin(), key.end()));
}

// --- the notes' text ---

std::string HexText(std::span<const uint8_t> bytes) {
  static constexpr char kDigits[] = "0123456789abcdef";
  std::string out;
  for (const uint8_t b : bytes) {
    out += kDigits[b >> 4];
    out += kDigits[b & 15];
  }
  return out;
}
bool FromHex(std::string_view text, std::span<uint8_t> bytes) {
  if (text.size() != 2 * bytes.size()) return false;
  for (size_t i = 0; i < bytes.size(); ++i) {
    const char* at = text.data() + 2 * i;
    if (const auto r = std::from_chars(at, at + 2, bytes[i], 16); r.ec != std::errc() || r.ptr != at + 2) return false;
  }
  return true;
}

// The text up to the next `end`, taken off `text`.
std::string_view Take(std::string_view& text, char end) {
  const size_t at = text.find(end);
  const std::string_view part = text.substr(0, at);
  text = at == std::string_view::npos ? std::string_view() : text.substr(at + 1);
  return part;
}
template <typename T>
bool Number(std::string_view text, T& out, int base = 10) {
  const auto r = std::from_chars(text.data(), text.data() + text.size(), out, base);
  return !text.empty() && r.ec == std::errc() && r.ptr == text.data() + text.size();
}

std::string ProgressText(const std::optional<SharedProgress>& progress) {
  if (!progress) return "-";
  const SharedProgress& p = *progress;
  char text[96];
  std::snprintf(text, sizeof(text), "%u/%u/%u/%u/%u/%u/%u/%u/%u", unsigned(p.xp), unsigned(p.gold), unsigned(p.path),
                unsigned(p.upgrades), unsigned(p.path_upgrades[0]), unsigned(p.path_upgrades[1]), unsigned(p.wow_pows),
                unsigned(p.heroic), unsigned(p.giants_heroic));
  if (p.look == SharedLook{}) return text;
  return std::string(text) + "/" + HexText(p.look.hats) + "/" + HexText(p.look.nickname);
}
// False for a text that is none.
bool ReadProgress(std::string_view text, std::optional<SharedProgress>& out) {
  out.reset();
  if (text == "-") return true;
  SharedProgress p;
  if (!Number(Take(text, '/'), p.xp) || !Number(Take(text, '/'), p.gold) || !Number(Take(text, '/'), p.path) ||
      !Number(Take(text, '/'), p.upgrades) || !Number(Take(text, '/'), p.path_upgrades[0]) ||
      !Number(Take(text, '/'), p.path_upgrades[1]) || !Number(Take(text, '/'), p.wow_pows) ||
      !Number(Take(text, '/'), p.heroic) || !Number(Take(text, '/'), p.giants_heroic) || p.path > 2) {
    return false;
  }
  if (!text.empty() && (!FromHex(Take(text, '/'), p.look.hats) || !FromHex(text, p.look.nickname))) return false;
  out = p;
  return true;
}

// --- files ---

enum class NotesState {
  kNone,     // there are none yet
  kOurs,
  kBusy,     // not to be read now, or only a part of them
  kNewer,    // a newer version's
  kDamaged,
};
struct NotesRead {
  SharedNotes notes;
  NotesState state = NotesState::kNone;

  bool Usable() const { return state == NotesState::kNone || state == NotesState::kOurs; }
};
NotesRead ReadNotes(const std::filesystem::path& figures_dir) {
  NotesRead out;
  const std::filesystem::path path = SharedNotesFile(figures_dir);
  std::error_code ec;
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    if (!IsGone(path)) out.state = NotesState::kBusy;
    return out;
  }
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  const std::uintmax_t size = std::filesystem::file_size(path, ec);
  bool damaged = false;
  if (ec || text.size() != size) {
    out.state = NotesState::kBusy;
  } else if (auto notes = ParseSharedNotes(text, &damaged)) {
    out.notes = std::move(*notes);
    out.state = NotesState::kOurs;
  } else {
    out.state = damaged ? NotesState::kDamaged : NotesState::kNewer;
  }
  return out;
}

// In one step, and on the disk before the figure is replaced: a power cut must not keep the figure and lose the note.
bool WriteNotes(const std::filesystem::path& figures_dir, const SharedNotes& notes) {
  const std::filesystem::path path = SharedNotesFile(figures_dir);
  const std::filesystem::path temp = std::filesystem::path(path) += ".new";
  const std::string text = SharedNotesText(notes);
#ifdef _WIN32
  std::FILE* out = _wfopen(temp.c_str(), L"wb");
#else
  std::FILE* out = std::fopen(temp.c_str(), "wb");
#endif
  if (!out) return false;
  bool written = std::fwrite(text.data(), 1, text.size(), out) == text.size() && std::fflush(out) == 0;
#ifdef _WIN32
  written = written && _commit(_fileno(out)) == 0;
#else
  written = written && fsync(fileno(out)) == 0;
#endif
  written = std::fclose(out) == 0 && written;
  std::error_code ec;
  for (int attempt = 0; written && attempt < 5; ++attempt) {
    std::filesystem::rename(temp, path, ec);
    if (!ec) return true;
    std::this_thread::sleep_for(std::chrono::milliseconds(50));  // a virus scanner has it for a moment
  }
  std::filesystem::remove(temp, ec);
  return false;
}

class NotesLock {
 public:
  explicit NotesLock(FiguresFolderUse& use) : use_(use), locked_(use.LockNotes(kNotesWait)) {}
  ~NotesLock() {
    if (alone_) use_.AllowOthers();
    if (locked_) use_.UnlockNotes();
  }
  explicit operator bool() const { return locked_; }
  bool Alone() { return alone_ = use_.Alone(); }

 private:
  FiguresFolderUse& use_;
  bool locked_, alone_ = false;
};

bool SameFigure(const FigureData& a, const FigureData& b) { return Uid(a) == Uid(b) && ReadFigureId(a) == ReadFigureId(b); }

std::filesystem::path CopyDir(const char* kind, const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  const std::filesystem::path backups = figures_dir.parent_path() / "Backups";
  return backups / kind / FigureBackupDir(file, figures_dir).lexically_relative(backups / "Figures");
}

// The copy from before this figure's first change, wherever it is by now: a file that was renamed or moved keeps the one of
// its old name, and a file of an old name can be another figure. `others`: the files that hold the same toy (a copied file has
// its serial number too); their copies are theirs. Empty when there is none.
std::filesystem::path FindFirstCopy(const std::filesystem::path& file, const FigureData& data,
                                    const std::vector<std::filesystem::path>& others, const std::filesystem::path& figures_dir) {
  const std::filesystem::path own = SharedFirstCopyDir(file, figures_dir);
  // The oldest one, should there be two.
  std::vector<std::filesystem::path> copies = ListFigureBackups(own);
  for (auto it = copies.rbegin(); it != copies.rend(); ++it) {
    if (const auto old = LoadFigureFile(*it); old && SameFigure(*old, data)) return *it;
  }
  std::set<std::filesystem::path> theirs = {own};
  for (const std::filesystem::path& other : others) theirs.insert(SharedFirstCopyDir(other, figures_dir));
  std::filesystem::path found;
  for (const FigureCatalogEntry& entry : ScanFigureCatalog(figures_dir.parent_path() / "Backups" / "Shared progress")) {
    if (theirs.contains(entry.path.parent_path()) || (!found.empty() && OlderFigureBackup(found, entry.path))) continue;
    if (const auto old = LoadFigureFileKept(entry.path, entry.mtime, entry.size); old && SameFigure(*old, data)) found = entry.path;
  }
  return found;
}

// A copy that was read back.
bool CopyTo(const std::filesystem::path& dir, const std::filesystem::path& file, const FigureData& data, int keep) {
  const std::filesystem::path copy = BackUpFigureFile(file, dir, keep);
  return !copy.empty() && LoadFigureFile(copy) == std::optional<FigureData>(data);
}

// --- the group ---

// What a file had when it was last counted. After a change that wasn't confirmed: the target or what it had before, whichever
// it holds or has gone on from. Where only the gold tells them apart (all versions at a level cap), the nearer amount.
std::optional<SharedProgress> SeenOf(const SharedNotes::File& note, const FigureData& data, const SharedRules& rules) {
  if (!note.target) return note.counted;
  SharedProgress has;
  if (ReadSharedProgress(data, has, rules) != SharedState::kOk) return note.counted;
  if (has == *note.target) return note.target;
  if (note.counted && note.counted->xp == kGivesNothing) return note.counted;
  if (!note.counted) return HasAll(has, *note.target) ? note.target : std::nullopt;  // it had never been played
  if (has == *note.counted || !HasAll(has, *note.target)) return note.counted;
  if (!HasAll(*note.counted, *note.target)) return note.target;
  const auto away = [&](const SharedProgress& p) { return std::abs(int(has.gold) - int(p.gold)); };
  return away(*note.target) <= away(*note.counted) ? note.target : note.counted;
}

struct Member {
  std::filesystem::path path;
  std::string key;
  FigureData data{};
};

// Each file's note, nullptr for one that has none. A file that was moved or renamed takes over the one of its old name: the
// same toy, where no file is any more, or this very one (Windows still finds "Spyro.dump" under "spyro.dump"; taken for a
// new figure, it would bring back gold that was spent). Only one file does: when it was moved to one place and copied to another, both would
// else count what was spent. That a figure is left out goes for all its copies.
std::vector<const SharedNotes::File*> NotesOf(const SharedNotes& notes, std::span<const Member> members, uint16_t character,
                                              const std::filesystem::path& figures_dir) {
  std::vector<const SharedNotes::File*> out(members.size(), nullptr);
  const auto fits = [&](const SharedNotes::File& f, const Member& m) { return f.character == character && f.uid == Uid(m.data); };
  std::set<const SharedNotes::File*> taken;
  for (size_t i = 0; i < members.size(); ++i) {
    const auto it = notes.files.find(members[i].key);
    if (it == notes.files.end() || !fits(it->second, members[i])) continue;
    out[i] = &it->second;
    taken.insert(out[i]);
  }
  for (size_t i = 0; i < members.size(); ++i) {
    if (out[i]) continue;
    for (const auto& [key, file] : notes.files) {
      if (!fits(file, members[i]) || (!file.left_out && taken.contains(&file))) continue;
      const std::filesystem::path old = FileOf(key, figures_dir);
      if (!IsGone(old) && !SameFile(old, members[i].path)) continue;
      out[i] = &file;
      taken.insert(&file);
      break;
    }
  }
  return out;
}

// All files of the Skylander, `file` first.
std::vector<Member> VersionsOf(const std::filesystem::path& file, const FigureData& data, uint16_t character,
                               const std::filesystem::path& dir, const SharedRules& rules) {
  std::vector<Member> members = {{file, KeyOf(file, dir), data}};
  for (const FigureCatalogEntry& entry : ScanFigureCatalog(dir)) {
    const std::string key = KeyOf(entry.path, dir);
    if (key == members.front().key || SameFile(entry.path, file)) continue;
    const auto other = LoadFigureFileKept(entry.path, entry.mtime, entry.size);
    if (other && SharedCharacter(ReadFigureId(*other), rules) == character && IsSharedFile(entry.path, *other, dir)) {
      members.push_back({entry.path, key, *other});
    }
  }
  return members;
}

SharedMember MemberOf(const Member& m, const SharedNotes::File* note, const SharedRules& rules) {
  SharedMember out;
  out.data = m.data;
  if (note) {
    out.seen = SeenOf(*note, m.data, rules);
    out.seen_seconds = note->seconds;
  }
  return out;
}

}  // namespace

std::filesystem::path SharedNotesFile(const std::filesystem::path& figures_dir) {
  return figures_dir / "shared_progress.txt";
}

std::optional<SharedNotes> ParseSharedNotes(std::string_view text, bool* damaged) {
  SharedNotes notes;
  bool first = true, whole = false;
  if (damaged) *damaged = false;
  const auto broken = [damaged]() -> std::optional<SharedNotes> {
    if (damaged) *damaged = true;
    return std::nullopt;
  };
  while (!text.empty()) {
    std::string_view line = Take(text, '\n');
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (first) {
      first = false;
      if (line == kHeader) continue;
      // A newer version's, or else a file cut off or full of zeros.
      if (line.starts_with(kHeader.substr(0, kHeader.size() - 1))) return std::nullopt;
      return broken();
    }
    if (line.find('\0') != std::string_view::npos) return broken();
    if (line.empty() || line.front() == '#') continue;
    if (line == kEnd) {
      whole = true;
      continue;
    }
    const std::string_view kind = Take(line, ' ');
    if (kind == "skylander") {
      uint16_t id = 0;
      std::optional<SharedProgress> p;
      if (!Number(Take(line, ' '), id) || !ReadProgress(line, p) || !p) return broken();
      notes.characters[id] = *p;
    } else if (kind == "figure" || kind == "left-out") {
      SharedNotes::File file;
      file.left_out = kind == "left-out";
      if (!Number(Take(line, ' '), file.character) || !Number(Take(line, ' '), file.uid, 16) ||
          !Number(Take(line, ' '), file.seconds) || !ReadProgress(Take(line, ' '), file.counted) ||
          !ReadProgress(Take(line, ' '), file.target) || line.empty()) {
        return broken();
      }
      notes.files[std::string(line)] = file;
    }
  }
  return whole ? std::optional(std::move(notes)) : broken();
}

std::string SharedNotesText(const SharedNotes& notes) {
  std::string out(kHeader);
  out += "\n# What the versions of each Skylander share, and what each figure file had the last time (Shared progress).\n"
         "# Written by the games. XP/gold/path/upgrades/first path/second path/Wow Pows, a figure's play time before them\n";
  for (const auto& [id, progress] : notes.characters) {
    out += "skylander " + std::to_string(id) + " " + ProgressText(progress) + "\n";
  }
  for (const auto& [key, file] : notes.files) {
    char head[64];
    std::snprintf(head, sizeof(head), "%s %u %08X %u ", file.left_out ? "left-out" : "figure", unsigned(file.character),
                  unsigned(file.uid), unsigned(file.seconds));
    out += head + ProgressText(file.counted) + " " + ProgressText(file.target) + " " + key + "\n";
  }
  return out + std::string(kEnd) + "\n";
}

bool IsSharedFile(const std::filesystem::path& file, const FigureData& data, const std::filesystem::path& figures_dir) {
  const std::string key = KeyOf(file, figures_dir);
  if (key.empty() || key.find('\n') != std::string::npos || !IsFigureFileName(file)) return false;
  if (Lower(key.substr(0, key.find('/'))) == "real" || IsRealToyFile(file, figures_dir) || !IsWholeTag(data)) return false;
  char uid[16];
  std::snprintf(uid, sizeof(uid), "%08x", unsigned(Uid(data)));
  // Also "<name> <uid> before.dump" and "<name> <uid> (2).dump".
  return Lower(Utf8(file.stem())).find(uid) == std::string::npos;
}

std::filesystem::path SharedFirstCopyDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  return CopyDir("Shared progress", file, figures_dir);
}
std::filesystem::path SharedChangeCopyDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  return CopyDir("Shared progress changes", file, figures_dir);
}

SharedCopies ListSharedCopies(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  SharedCopies out;
  out.changes = ListFigureBackups(SharedChangeCopyDir(file, figures_dir));
  const std::optional<FigureData> data = LoadFigureFile(file);
  if (!data || !IsWholeTag(*data)) {
    // Which figure it was can't be told any more: the copies under its name are what there is to get it back.
    if (const auto own = ListFigureBackups(SharedFirstCopyDir(file, figures_dir)); !own.empty()) out.first = own.back();
    return out;
  }
  std::vector<std::filesystem::path> others;
  for (const FigureCatalogEntry& entry : ScanFigureCatalog(figures_dir)) {
    const auto other = LoadFigureFileKept(entry.path, entry.mtime, entry.size);
    if (other && SameFigure(*other, *data) && !SameFile(entry.path, file)) others.push_back(entry.path);
  }
  out.first = FindFirstCopy(file, *data, others, figures_dir);
  return out;
}

ShareReport ShareInto(const std::filesystem::path& file, FiguresFolderUse& use, const ShareOptions& options) {
  ShareReport report;
  const auto done = [&report](ShareResult result) {
    report.result = result;
    return report;
  };
  const std::filesystem::path& dir = options.figures_dir;
  const std::optional<FigureData> data = LoadFigureFile(file);
  if (!data || !IsSharedFile(file, *data, dir)) return done(ShareResult::kNothing);
  const std::optional<uint16_t> character = SharedCharacter(ReadFigureId(*data), options.rules);
  if (!character) return done(ShareResult::kNothing);
  for (const std::filesystem::path& used : options.in_use) {
    if (SameFile(used, file)) return done(ShareResult::kInUse);
  }

  NotesLock lock(use);
  if (!lock || !lock.Alone()) return done(ShareResult::kOtherGame);
  const NotesRead read = ReadNotes(dir);
  if (!read.Usable()) return done(read.state == NotesState::kDamaged ? ShareResult::kNotesDamaged : ShareResult::kFailed);
  const SharedNotes& notes = read.notes;

  const std::vector<Member> members = VersionsOf(file, *data, *character, dir, options.rules);
  const std::vector<const SharedNotes::File*> own_notes = NotesOf(notes, members, *character, dir);
  if (own_notes.front() && own_notes.front()->left_out) return done(ShareResult::kLeftOut);
  std::vector<SharedMember> merge;
  std::vector<size_t> of;
  for (size_t i = 0; i < members.size(); ++i) {
    const SharedNotes::File* note = own_notes[i];
    if (note && note->left_out) continue;
    SharedMember member = MemberOf(members[i], note, options.rules);
    member.on_portal = i != 0;  // counts, but its bytes stay
    merge.push_back(std::move(member));
    of.push_back(i);
  }
  report.versions = merge.size();
  const auto known = notes.characters.find(*character);
  if (merge.size() < 2 && known == notes.characters.end()) return done(ShareResult::kNothing);

  std::optional<SharedProgress> before;
  if (SharedProgress has; ReadSharedProgress(*data, has, options.rules) == SharedState::kOk) before = has;
  const std::optional<SharedProgress> shared =
      MergeSharedProgress(merge, known == notes.characters.end() ? std::nullopt : std::optional(known->second),
                          std::nullopt, options.rules);
  if (!shared) return done(ShareResult::kNothing);
  const SharedMember& mine = merge.front();
  if (mine.state != SharedState::kOk && mine.state != SharedState::kNeverPlayed) return done(ShareResult::kNothing);

  SharedNotes next = notes;
  next.characters[*character] = *shared;
  // The Skylander's files as they are now. The note of a file that is gone goes with it, one of a file that can't be read just
  // now stays: without it what was spent on that figure would come back. Those left out stay.
  std::erase_if(next.files, [&](const auto& entry) {
    if (entry.second.character != *character || entry.second.left_out) return false;
    if (std::ranges::find(own_notes, &notes.files.at(entry.first)) != own_notes.end()) return true;  // written anew right below
    const std::filesystem::path path = FileOf(entry.first, dir);
    if (IsGone(path)) return true;
    const std::optional<FigureData> now = LoadFigureFile(path);
    return now && IsWholeTag(*now);  // another figure under its name
  });
  for (size_t i = 0; i < merge.size(); ++i) {
    const Member& m = members[of[i]];
    if (merge[i].state == SharedState::kOk || merge[i].state == SharedState::kNeverPlayed) {
      next.files[m.key] = {*character, Uid(m.data), merge[i].seen, std::nullopt, false, merge[i].seen_seconds};
    } else if (own_notes[of[i]]) {
      next.files[m.key] = *own_notes[of[i]];  // a save cut off: it may be put right
    }
  }
  report.before = before;
  report.now = mine.seen;

  if (mine.changed) {
    std::vector<std::filesystem::path> others;
    for (size_t i = 1; i < members.size(); ++i) {
      if (SameFigure(members[i].data, *data)) others.push_back(members[i].path);
    }
    const bool copied = FindFirstCopy(file, *data, others, dir).empty()
                            ? CopyTo(SharedFirstCopyDir(file, dir), file, *data, -1)
                            : CopyTo(SharedChangeCopyDir(file, dir), file, *data, kFigureBackups);
    if (!copied) return done(ShareResult::kNoCopy);
    const std::string& key = members.front().key;
    // What it had, for a change that doesn't come about; one that gives nothing goes on doing so.
    const std::optional<SharedProgress> old =
        own_notes.front() && own_notes.front()->counted && own_notes.front()->counted->xp == kGivesNothing
            ? own_notes.front()->counted
            : before;
    SharedNotes open = next;
    open.files[key].target = mine.seen;
    open.files[key].counted = old;
    if (!WriteNotes(dir, open)) return done(ShareResult::kFailed);
    // Somebody may have written it since it was read (the launcher, a sync program): then it stays, and counts next time.
    if (LoadFigureFile(file) != data || !SaveFigureFileAtomic(file, mine.data, nullptr, 5, true)) {
      // It has what it had, and the note says so: an open one would leave the next time guessing.
      next.files[key].counted = old;
      WriteNotes(dir, next);
      return done(ShareResult::kFailed);
    }
    report.written = mine.data;
  }
  // Not written: the open note says the same, and the next change settles it.
  if (mine.changed || read.state == NotesState::kNone || SharedNotesText(next) != SharedNotesText(notes)) WriteNotes(dir, next);
  return done(mine.changed ? ShareResult::kChanged : ShareResult::kUpToDate);
}

namespace {

// The file as a member, with its Skylander; nullopt when it doesn't share.
std::optional<std::pair<Member, uint16_t>> AsMember(const std::filesystem::path& file,
                                                    const std::filesystem::path& figures_dir) {
  const std::optional<FigureData> data = LoadFigureFile(file);
  if (!data || !IsSharedFile(file, *data, figures_dir)) return std::nullopt;
  const std::optional<uint16_t> character = SharedCharacter(ReadFigureId(*data));
  if (!character) return std::nullopt;
  return std::pair(Member{file, KeyOf(file, figures_dir), *data}, *character);
}

// The file's note taken out, and `left_out` put in its place or nothing.
bool SetLeftOut(const std::filesystem::path& file, FiguresFolderUse& use, const std::filesystem::path& figures_dir,
                bool left_out, bool also_first = false) {
  const auto member = AsMember(file, figures_dir);
  if (!member) return true;
  const auto& [m, character] = *member;
  NotesLock lock(use);
  NotesRead read = ReadNotes(figures_dir);
  if (read.state == NotesState::kNone && !also_first) return true;
  if (!lock || !read.Usable()) return false;
  if (const SharedNotes::File* note = NotesOf(read.notes, {&m, 1}, character, figures_dir).front()) {
    std::erase_if(read.notes.files, [note](const auto& entry) { return &entry.second == note; });
  }
  if (left_out) read.notes.files[m.key] = {character, Uid(m.data), std::nullopt, std::nullopt, true};
  return WriteNotes(figures_dir, read.notes);
}

}  // namespace

bool LeaveOutOfSharedProgress(const std::filesystem::path& file, FiguresFolderUse& use,
                              const std::filesystem::path& figures_dir, bool also_first) {
  return SetLeftOut(file, use, figures_dir, true, also_first);
}

bool LeaveOutOfSharedProgress(std::span<const std::filesystem::path> files, const std::filesystem::path& figures_dir,
                              bool also_first) {
  if (files.empty() || (!also_first && IsGone(SharedNotesFile(figures_dir)))) return true;
  FiguresFolderUse use(figures_dir);
  bool all = true;
  for (const std::filesystem::path& file : files) all = SetLeftOut(file, use, figures_dir, true, also_first) && all;
  return all;
}

bool TakeBackIntoSharedProgress(const std::filesystem::path& file, FiguresFolderUse& use,
                                const std::filesystem::path& figures_dir) {
  return SetLeftOut(file, use, figures_dir, false);
}

bool IsLeftOutOfSharedProgress(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  const auto member = AsMember(file, figures_dir);
  if (!member) return false;
  const NotesRead read = ReadNotes(figures_dir);
  const SharedNotes::File* note = NotesOf(read.notes, {&member->first, 1}, member->second, figures_dir).front();
  return note && note->left_out;
}

bool IsSharedSkylander(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  const auto member = AsMember(file, figures_dir);
  return member && ReadNotes(figures_dir).notes.characters.contains(member->second);
}

bool ShareOnlyThis(const std::filesystem::path& file, FiguresFolderUse& use, const std::filesystem::path& figures_dir,
                   const SharedRules& rules) {
  const auto member = AsMember(file, figures_dir);
  if (!member) return false;
  const auto& [m, character] = *member;
  SharedProgress has;  // a figure never played: from the start
  uint32_t seconds = 0;
  if (const SharedState state = ReadSharedProgress(m.data, has, rules, &seconds);
      state != SharedState::kOk && state != SharedState::kNeverPlayed) {
    return false;
  }
  NotesLock lock(use);
  const NotesRead read = ReadNotes(figures_dir);
  if (!lock || !read.Usable()) return false;
  SharedProgress nothing;
  nothing.xp = kGivesNothing;
  SharedNotes next = read.notes;
  // Those that can't be read just now too.
  for (auto& [key, note] : next.files) {
    if (note.character == character && !note.left_out) note = {character, note.uid, nothing};
  }
  const std::vector<Member> members = VersionsOf(file, m.data, character, figures_dir, rules);
  const std::vector<const SharedNotes::File*> notes = NotesOf(read.notes, members, character, figures_dir);
  for (size_t i = 1; i < members.size(); ++i) {
    if (!notes[i] || !notes[i]->left_out) next.files[members[i].key] = {character, Uid(members[i].data), nothing};
  }
  // A note taken over from its old name goes: it would leave the figure out, or give nothing, under this one.
  std::erase_if(next.files, [&](const auto& entry) {
    const auto old = read.notes.files.find(entry.first);
    return old != read.notes.files.end() && &old->second == notes.front();
  });
  next.files[m.key] = {character, Uid(m.data), has, std::nullopt, false, seconds};
  next.characters[character] = has;
  return WriteNotes(figures_dir, next);
}

void ShowShared(std::span<SharedView> files, const std::filesystem::path& figures_dir, const SharedRules& rules) {
  const NotesRead read = ReadNotes(figures_dir);
  if (!read.Usable()) return;
  std::map<uint16_t, std::vector<size_t>> groups;
  for (size_t i = 0; i < files.size(); ++i) {
    files[i].changed = false;
    if (!IsSharedFile(files[i].path, files[i].data, figures_dir)) continue;
    if (const auto character = SharedCharacter(ReadFigureId(files[i].data), rules)) groups[*character].push_back(i);
  }
  for (const auto& [character, all] : groups) {
    const auto known = read.notes.characters.find(character);
    if (all.size() < 2 && known == read.notes.characters.end()) continue;
    std::vector<Member> members;
    for (const size_t i : all) members.push_back({files[i].path, KeyOf(files[i].path, figures_dir), files[i].data});
    const std::vector<const SharedNotes::File*> own_notes = NotesOf(read.notes, members, character, figures_dir);
    std::vector<SharedMember> merge;
    std::vector<size_t> of;
    for (size_t i = 0; i < members.size(); ++i) {
      if (own_notes[i] && own_notes[i]->left_out) continue;
      merge.push_back(MemberOf(members[i], own_notes[i], rules));
      of.push_back(all[i]);
    }
    if (!MergeSharedProgress(merge, known == read.notes.characters.end() ? std::nullopt : std::optional(known->second),
                             std::nullopt, rules)) {
      continue;
    }
    for (size_t i = 0; i < merge.size(); ++i) {
      if (!merge[i].changed) continue;
      files[of[i]].data = merge[i].data;
      files[of[i]].changed = true;
    }
  }
}

}  // namespace skylanders::portal
