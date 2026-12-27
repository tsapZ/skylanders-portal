#include "portal/figure_saver.h"

#include <algorithm>
#include <system_error>
#include <thread>

namespace skylanders::portal {

std::optional<FigureSaver::Stamp> FigureSaver::StampOf(const std::filesystem::path& file) {
  std::error_code time_ec, size_ec;
  const Stamp stamp{std::filesystem::last_write_time(file, time_ec), std::filesystem::file_size(file, size_ec)};
  if (time_ec || size_ec) return std::nullopt;
  return stamp;
}

bool FigureSaver::ChangedSince(const Kept& kept, const std::filesystem::path& file, const std::optional<FigureData>& held) {
  if (!held) return false;
  if (kept.before) return *held != *kept.before;
  return kept.stamp && StampOf(file) != kept.stamp;
}

// `data` as a new copy among the file's backups; empty when that failed. mutex_ held.
std::filesystem::path FigureSaver::NewCopy(const std::filesystem::path& file, const FigureData& data, Clock::time_point now,
                                           SaveError* failure) {
  const std::filesystem::path dir = backup_dir_(file);
  std::error_code ec;
  std::filesystem::create_directories(dir, ec);
  // None goes for it: the next ordinary backup thins them out (BackUpFigureFile).
  const std::filesystem::path copy = UniqueFigurePath(dir, FigureBackupName());
  if (!SaveFigureFileAtomic(copy, data, failure, 1)) return {};
  saved_[copy] = now;
  return copy;
}

// mutex_ held.
bool FigureSaver::Write(const std::filesystem::path& file, const FigureData& data, int tries, SaveError* failure,
                        Clock::time_point now) {
  if (backup_dir_) {
    std::optional<FigureData> held = LoadFigureFile(file);
#ifdef _WIN32
    // There and not readable: somebody holds it. Nobody knows what is in it then, so it isn't written over.
    std::error_code ec;
    for (int i = 0; !held && std::filesystem::is_regular_file(file, ec) && std::filesystem::file_size(file, ec) == kFigureSize; ++i) {
      if (i + 1 >= tries) {
        if (failure) *failure = {SaveFailure::kInUse, 0};
        return false;
      }
      std::this_thread::sleep_for(std::chrono::milliseconds(50));
      held = LoadFigureFile(file);
    }
#endif
    const auto known = known_.find(file);
    if (held && *held != data && (known == known_.end() || known->second != *held)) {
      Aside& aside = aside_[file];
      if (aside.copy.empty() || now - aside.last > kSameOther || !SaveFigureFileAtomic(aside.copy, *held, nullptr, 1)) {
        const std::filesystem::path copy = NewCopy(file, *held, now, failure);
        if (copy.empty()) return false;
        aside.copy = copy;
        // A file nobody told this one about need not have been changed: no word then.
        if (known != known_.end()) changed_elsewhere_.push_back(file);
      }
      aside.last = saved_[aside.copy] = now;
      known_[file] = *held;  // it has its copy, also when the write below fails
    }
  }
  if (!SaveFigureFileAtomic(file, data, failure, tries)) return false;
  known_[file] = data;
  saved_[file] = now;
  return true;
}

void FigureSaver::Loaded(const std::filesystem::path& file, const FigureData& data) {
  std::lock_guard lock(mutex_);
  known_[file] = data;
  // Restored from a backup or edited while the game's own last state still waited for the file.
  if (const auto it = kept_.find(file); it != kept_.end() && backup_dir_) {
    if (it->second.data == data || !NewCopy(file, it->second.data, Clock::now(), nullptr).empty()) kept_.erase(it);
  }
}

bool FigureSaver::Put(const std::filesystem::path& file, const FigureData& data, Clock::time_point now) {
  std::lock_guard lock(mutex_);
  if (!SaveFigureFileAtomic(file, data)) return false;
  known_[file] = data;
  kept_.erase(file);
  saved_[file] = now;
  return true;
}

std::vector<std::filesystem::path> FigureSaver::TakeChangedElsewhere() {
  std::lock_guard lock(mutex_);
  return std::exchange(changed_elsewhere_, {});
}

bool FigureSaver::Save(const std::filesystem::path& file, const FigureData& data, int tries, SaveError* failure,
                       Clock::time_point now) {
  std::lock_guard lock(mutex_);
  if (Write(file, data, tries, failure, now)) {
    kept_.erase(file);
    return true;
  }
  const auto [it, first] = kept_.try_emplace(file, Kept{data, std::nullopt, std::nullopt, now + kFirstWait, kFirstWait});
  it->second.data = data;
  if (first && !(it->second.before = LoadFigureFile(file))) it->second.stamp = StampOf(file);
  return false;
}

std::optional<FigureData> FigureSaver::Unsaved(const std::filesystem::path& file) const {
  std::lock_guard lock(mutex_);
  const auto it = kept_.find(file);
  if (it == kept_.end()) return std::nullopt;
  // Put back from a backup or edited since: the file is the newer one (TryAgain drops this one).
  if (ChangedSince(it->second, file, LoadFigureFile(file))) return std::nullopt;
  return it->second.data;
}

std::vector<std::filesystem::path> FigureSaver::TryAgain(Clock::time_point now, bool all) {
  std::lock_guard lock(mutex_);
  std::vector<std::filesystem::path> done;
  for (auto it = kept_.begin(); it != kept_.end();) {
    Kept& kept = it->second;
    if (!all && now < kept.next) {
      ++it;
      continue;
    }
    kept.wait = std::min(kept.wait * 2, kLongestWait);
    kept.next = now + kept.wait;
    std::error_code ec;
    if (!std::filesystem::is_regular_file(it->first, ec)) {  // a drive taken out can come back
      ++it;
      continue;
    }
    const std::optional<FigureData> held = LoadFigureFile(it->first);
    if (ChangedSince(kept, it->first, held)) {
      if (backup_dir_ && *held != kept.data) {
        if (NewCopy(it->first, kept.data, now, nullptr).empty()) {
          ++it;
          continue;
        }
        changed_elsewhere_.push_back(it->first);
      }
      it = kept_.erase(it);
      continue;
    }
    if (!kept.before) kept.before = held;
    if (!Write(it->first, kept.data, 1, nullptr, now)) {
      ++it;
      continue;
    }
    done.push_back(it->first);
    it = kept_.erase(it);
  }
  return done;
}

std::vector<std::filesystem::path> FigureSaver::TakeQuiet(Clock::time_point now, bool all) {
  std::lock_guard lock(mutex_);
  std::vector<std::filesystem::path> quiet;
  for (auto it = saved_.begin(); it != saved_.end();) {
    if (all || now - it->second >= kQuiet) {
      quiet.push_back(it->first);
      it = saved_.erase(it);
    } else {
      ++it;
    }
  }
  return quiet;
}

bool FigureSaver::Busy() const {
  std::lock_guard lock(mutex_);
  return !kept_.empty() || !saved_.empty();
}

}  // namespace skylanders::portal
