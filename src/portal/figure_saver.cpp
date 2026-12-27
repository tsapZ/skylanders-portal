#include "portal/figure_saver.h"

#include <algorithm>
#include <system_error>

namespace skylanders::portal {

bool FigureSaver::Save(const std::filesystem::path& file, const FigureData& data, int tries, SaveError* failure,
                       Clock::time_point now) {
  std::lock_guard lock(mutex_);
  if (SaveFigureFileAtomic(file, data, failure, tries)) {
    kept_.erase(file);
    saved_[file] = now;
    return true;
  }
  const auto [it, first] = kept_.try_emplace(file, Kept{data, std::nullopt, now + kFirstWait, kFirstWait});
  it->second.data = data;
  if (first) it->second.before = LoadFigureFile(file);
  return false;
}

std::optional<FigureData> FigureSaver::Unsaved(const std::filesystem::path& file) const {
  std::lock_guard lock(mutex_);
  const auto it = kept_.find(file);
  if (it == kept_.end()) return std::nullopt;
  // Put back from a backup or edited since: the file is the newer one (TryAgain drops this one).
  if (it->second.before) {
    if (const auto held = LoadFigureFile(file); held && *held != *it->second.before) return std::nullopt;
  }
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
    if (held && kept.before && *held != *kept.before) {
      it = kept_.erase(it);
      continue;
    }
    if (!kept.before) kept.before = held;
    if (!SaveFigureFileAtomic(it->first, kept.data, nullptr, 1)) {
      ++it;
      continue;
    }
    saved_[it->first] = now;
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
