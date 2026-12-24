#include "portal/shared_files.h"

#include <algorithm>
#include <charconv>
#include <chrono>
#include <cstdio>
#include <fstream>
#include <iterator>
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

// How a file goes by in the notes; empty when it isn't under the folder.
std::string KeyOf(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  const std::filesystem::path rel = file.lexically_normal().lexically_relative(figures_dir.lexically_normal());
  if (rel.empty() || *rel.begin() == ".." || rel == ".") return {};
  return Utf8(rel);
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
  std::snprintf(text, sizeof(text), "%u/%u/%u/%u/%u/%u/%u", unsigned(p.xp), unsigned(p.gold), unsigned(p.path),
                unsigned(p.upgrades), unsigned(p.path_upgrades[0]), unsigned(p.path_upgrades[1]), unsigned(p.wow_pows));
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
      !Number(Take(text, '/'), p.path_upgrades[1]) || !Number(Take(text, '/'), p.wow_pows) || p.path > 2) {
    return false;
  }
  if (!text.empty() && (!FromHex(Take(text, '/'), p.look.hats) || !FromHex(text, p.look.nickname))) return false;
  out = p;
  return true;
}

// --- files ---

struct NotesRead {
  SharedNotes notes;
  bool there = false;
  bool ours = true;  // false: a newer version's, or a file that can't be read now
};
NotesRead ReadNotes(const std::filesystem::path& figures_dir) {
  NotesRead out;
  const std::filesystem::path path = SharedNotesFile(figures_dir);
  std::ifstream in(path, std::ios::binary);
  if (!in.is_open()) {
    std::error_code ec;
    out.there = std::filesystem::exists(path, ec) || (ec && ec != std::errc::no_such_file_or_directory);
    out.ours = !out.there;
    return out;
  }
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  out.there = true;
  if (auto notes = ParseSharedNotes(text)) {
    out.notes = std::move(*notes);
  } else {
    out.ours = false;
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

// The copy from before the file's first change; made now if there is none of this figure yet (a file of the same name can
// have been another one's). `made`: it is new.
bool FirstCopy(const std::filesystem::path& file, const FigureData& data, const std::filesystem::path& figures_dir, bool& made) {
  made = false;
  const std::filesystem::path dir = SharedFirstCopyDir(file, figures_dir);
  for (const std::filesystem::path& copy : ListFigureBackups(dir)) {
    const auto old = LoadFigureFile(copy);
    if (old && Uid(*old) == Uid(data) && ReadFigureId(*old) == ReadFigureId(data)) return true;
  }
  const std::filesystem::path copy = BackUpFigureFile(file, dir, -1);
  if (copy.empty() || LoadFigureFile(copy) != std::optional<FigureData>(data)) return false;
  made = true;
  return true;
}

// --- the group ---

bool HasAll(const SharedProgress& p, const SharedProgress& of) {
  return p.xp >= of.xp && (p.upgrades & of.upgrades) == of.upgrades && (p.wow_pows & of.wow_pows) == of.wow_pows &&
         (p.path_upgrades[0] & of.path_upgrades[0]) == of.path_upgrades[0] &&
         (p.path_upgrades[1] & of.path_upgrades[1]) == of.path_upgrades[1];
}

// What a file had when it was last counted. After a change that wasn't confirmed: the target if it holds that, or if a game
// has gone on from there meanwhile.
std::optional<SharedProgress> SeenOf(const SharedNotes::File& note, const FigureData& data, const SharedRules& rules) {
  if (!note.target) return note.counted;
  SharedProgress has;
  if (ReadSharedProgress(data, has, rules) != SharedState::kOk) return std::nullopt;
  if (has == *note.target) return note.target;
  if (has == note.counted) return note.counted;
  return HasAll(has, *note.target) ? note.target : note.counted;
}

struct Member {
  std::filesystem::path path;
  std::string key;
  FigureData data{};
};

// The file's note. A file that was moved or renamed takes over the one of its old name: the same toy, where no file is any more.
const SharedNotes::File* NoteOf(const SharedNotes& notes, const Member& m, uint16_t character,
                                const std::filesystem::path& figures_dir) {
  const auto fits = [&](const SharedNotes::File& f) { return f.character == character && f.uid == Uid(m.data); };
  if (const auto it = notes.files.find(m.key); it != notes.files.end()) return fits(it->second) ? &it->second : nullptr;
  for (const auto& [key, file] : notes.files) {
    std::error_code ec;
    if (fits(file) && !std::filesystem::exists(figures_dir / std::filesystem::path(std::u8string(key.begin(), key.end())), ec)) {
      return &file;
    }
  }
  return nullptr;
}

}  // namespace

std::filesystem::path SharedNotesFile(const std::filesystem::path& figures_dir) {
  return figures_dir / "shared_progress.txt";
}

std::optional<SharedNotes> ParseSharedNotes(std::string_view text) {
  SharedNotes notes;
  bool first = true;
  while (!text.empty()) {
    std::string_view line = Take(text, '\n');
    if (!line.empty() && line.back() == '\r') line.remove_suffix(1);
    if (first) {
      first = false;
      if (line == kHeader) continue;
      // A newer version's, or else no notes at all (a file cut off or full of zeros): those start anew.
      if (line.starts_with(kHeader.substr(0, kHeader.size() - 1))) return std::nullopt;
      return notes;
    }
    if (line.empty() || line.front() == '#') continue;
    const std::string_view kind = Take(line, ' ');
    if (kind == "skylander") {
      uint16_t id = 0;
      std::optional<SharedProgress> p;
      if (Number(Take(line, ' '), id) && ReadProgress(line, p) && p) notes.characters[id] = *p;
    } else if (kind == "figure" || kind == "left-out") {
      SharedNotes::File file;
      file.left_out = kind == "left-out";
      if (!Number(Take(line, ' '), file.character) || !Number(Take(line, ' '), file.uid, 16)) continue;
      if (!ReadProgress(Take(line, ' '), file.counted) || !ReadProgress(Take(line, ' '), file.target)) continue;
      if (!line.empty()) notes.files[std::string(line)] = file;
    }
  }
  return notes;
}

std::string SharedNotesText(const SharedNotes& notes) {
  std::string out(kHeader);
  out += "\n# What the versions of each Skylander share, and what each figure file had the last time (Shared progress).\n"
         "# Written by the games. XP/gold/path/upgrades/first path/second path/Wow Pows\n";
  for (const auto& [id, progress] : notes.characters) {
    out += "skylander " + std::to_string(id) + " " + ProgressText(progress) + "\n";
  }
  for (const auto& [key, file] : notes.files) {
    char head[48];
    std::snprintf(head, sizeof(head), "%s %u %08X ", file.left_out ? "left-out" : "figure", unsigned(file.character),
                  unsigned(file.uid));
    out += head + ProgressText(file.counted) + " " + ProgressText(file.target) + " " + key + "\n";
  }
  return out;
}

bool IsSharedFile(const std::filesystem::path& file, const FigureData& data, const std::filesystem::path& figures_dir) {
  const std::string key = KeyOf(file, figures_dir);
  if (key.empty() || key.find('\n') != std::string::npos || !IsFigureFileName(file)) return false;
  if (Lower(key.substr(0, key.find('/'))) == "real" || IsRealToyFile(file, figures_dir)) return false;
  char uid[16];
  std::snprintf(uid, sizeof(uid), "%08x", unsigned(Uid(data)));
  // Also "<name> <uid> before.dump" and "<name> <uid> (2).dump".
  return Lower(Utf8(file.stem())).find(uid) == std::string::npos;
}

std::filesystem::path SharedFirstCopyDir(const std::filesystem::path& file, const std::filesystem::path& figures_dir) {
  const std::filesystem::path backups = figures_dir.parent_path() / "Backups";
  return backups / "Shared progress" / FigureBackupDir(file, figures_dir).lexically_relative(backups / "Figures");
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
  NotesRead read = ReadNotes(dir);
  if (!read.ours) return done(ShareResult::kFailed);
  SharedNotes& notes = read.notes;

  std::vector<Member> members = {{file, KeyOf(file, dir), *data}};
  for (const FigureCatalogEntry& entry : ScanFigureCatalog(dir)) {
    const std::string key = KeyOf(entry.path, dir);
    if (key == members.front().key || SameFile(entry.path, file)) continue;
    const auto other = LoadFigureFileKept(entry.path, entry.mtime, entry.size);
    if (other && SharedCharacter(ReadFigureId(*other), options.rules) == character && IsSharedFile(entry.path, *other, dir)) {
      members.push_back({entry.path, key, *other});
    }
  }

  std::vector<SharedMember> merge;
  std::vector<const Member*> of;
  SharedNotes next = notes;
  for (const Member& m : members) {
    const SharedNotes::File* note = NoteOf(notes, m, *character, dir);
    if (note && note->left_out) {
      if (&m == &members.front()) return done(ShareResult::kLeftOut);
      continue;
    }
    SharedMember member;
    member.data = m.data;
    member.on_portal = &m != &members.front();  // counts, but its bytes stay
    if (note) member.seen = SeenOf(*note, m.data, options.rules);
    merge.push_back(std::move(member));
    of.push_back(&m);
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

  next.characters[*character] = *shared;
  // The Skylander's files as they are now; notes of files that are gone go with them, those left out stay.
  std::erase_if(next.files, [&](const auto& entry) { return entry.second.character == *character && !entry.second.left_out; });
  for (size_t i = 0; i < merge.size(); ++i) {
    if (merge[i].state != SharedState::kOk && merge[i].state != SharedState::kNeverPlayed) continue;
    next.files[of[i]->key] = {*character, Uid(of[i]->data), merge[i].seen, std::nullopt, false};
  }
  report.before = before;
  report.now = mine.seen;

  if (mine.changed) {
    bool first = false;
    if (!FirstCopy(file, *data, dir, first)) return done(ShareResult::kNoCopy);
    if (!first && options.before_change) options.before_change(file);
    SharedNotes open = next;
    SharedNotes::File& note = open.files[members.front().key];
    note.target = mine.seen;
    note.counted = before;
    if (!WriteNotes(dir, open)) return done(ShareResult::kFailed);
    // Somebody may have written it since it was read (the launcher, a sync program): then it stays, and counts next time.
    if (LoadFigureFile(file) != data || !SaveFigureFileAtomic(file, mine.data)) return done(ShareResult::kFailed);
  }
  // Not written: the open note says the same, and the next change settles it.
  if (mine.changed || !read.there || SharedNotesText(next) != SharedNotesText(notes)) WriteNotes(dir, next);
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
                bool left_out) {
  const auto member = AsMember(file, figures_dir);
  if (!member) return true;
  const auto& [m, character] = *member;
  NotesLock lock(use);
  NotesRead read = ReadNotes(figures_dir);
  if (!read.there) return true;
  if (!lock || !read.ours) return false;
  if (const SharedNotes::File* note = NoteOf(read.notes, m, character, figures_dir)) {
    std::erase_if(read.notes.files, [note](const auto& entry) { return &entry.second == note; });
  }
  if (left_out) read.notes.files[m.key] = {character, Uid(m.data), std::nullopt, std::nullopt, true};
  return WriteNotes(figures_dir, read.notes);
}

}  // namespace

bool LeaveOutOfSharedProgress(const std::filesystem::path& file, FiguresFolderUse& use,
                              const std::filesystem::path& figures_dir) {
  return SetLeftOut(file, use, figures_dir, true);
}

bool LeaveOutOfSharedProgress(std::span<const std::filesystem::path> files, const std::filesystem::path& figures_dir) {
  std::error_code ec;
  if (files.empty() || !std::filesystem::exists(SharedNotesFile(figures_dir), ec)) return true;
  FiguresFolderUse use(figures_dir);
  bool all = true;
  for (const std::filesystem::path& file : files) all = SetLeftOut(file, use, figures_dir, true) && all;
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
  const SharedNotes::File* note = NoteOf(read.notes, member->first, member->second, figures_dir);
  return note && note->left_out;
}

void ShowShared(std::span<SharedView> files, const std::filesystem::path& figures_dir, const SharedRules& rules) {
  const NotesRead read = ReadNotes(figures_dir);
  if (!read.ours) return;
  std::map<uint16_t, std::vector<size_t>> groups;
  for (size_t i = 0; i < files.size(); ++i) {
    files[i].changed = false;
    if (!IsSharedFile(files[i].path, files[i].data, figures_dir)) continue;
    if (const auto character = SharedCharacter(ReadFigureId(files[i].data), rules)) groups[*character].push_back(i);
  }
  for (const auto& [character, all] : groups) {
    const auto known = read.notes.characters.find(character);
    if (all.size() < 2 && known == read.notes.characters.end()) continue;
    std::vector<SharedMember> merge;
    std::vector<size_t> of;
    for (const size_t i : all) {
      const Member m{files[i].path, KeyOf(files[i].path, figures_dir), files[i].data};
      const SharedNotes::File* note = NoteOf(read.notes, m, character, figures_dir);
      if (note && note->left_out) continue;
      SharedMember member;
      member.data = m.data;
      if (note) member.seen = SeenOf(*note, m.data, rules);
      merge.push_back(std::move(member));
      of.push_back(i);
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
