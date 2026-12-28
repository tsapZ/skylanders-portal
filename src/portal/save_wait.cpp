#include "portal/save_wait.h"

#include <algorithm>

namespace skylanders::portal {

FigureSaves::Entry* FigureSaves::Find(uint32_t uid) {
  for (Entry& e : entries_) {
    if (e.uid.load(std::memory_order_acquire) == uid) return &e;
  }
  return nullptr;
}

FigureSaves::Entry* FigureSaves::Take(uint32_t uid) {
  std::lock_guard<std::mutex> lock(taking_);
  if (Entry* e = Find(uid)) return e;
  Entry* oldest = nullptr;
  for (Entry& e : entries_) {
    if (e.now.load()) continue;  // somebody waits for it
    if (!oldest || e.reports.load() < oldest->reports.load()) oldest = &e;
  }
  if (!oldest) return nullptr;
  oldest->uid.store(0);
  oldest->unsaved.store(false);
  oldest->whole.store(false);
  oldest->uid.store(uid, std::memory_order_release);
  return oldest;
}

bool FigureSaves::Report(uint32_t uid, bool unsaved, bool whole) {
  if (!uid) return false;
  Entry* e = Find(uid);
  if (!e && !(e = Take(uid))) return false;
  if (e->whole.load(std::memory_order_relaxed) != whole) e->whole.store(whole, std::memory_order_release);
  if (e->unsaved.load(std::memory_order_relaxed) != unsaved) e->unsaved.store(unsaved, std::memory_order_release);
  e->reports.store(count_.fetch_add(1, std::memory_order_relaxed) + 1, std::memory_order_release);
  return e->now.load(std::memory_order_acquire);
}

FigureSaves::State FigureSaves::Of(uint32_t uid) const {
  if (!uid) return {};
  for (const Entry& e : entries_) {
    if (e.uid.load(std::memory_order_acquire) != uid) continue;
    const uint64_t reports = e.reports.load(std::memory_order_acquire);
    return {true, e.unsaved.load(std::memory_order_acquire), e.whole.load(std::memory_order_acquire), reports};
  }
  return {};
}

bool FigureSaves::AnyUnsaved() const {
  for (const Entry& e : entries_) {
    if (e.unsaved.load(std::memory_order_relaxed)) return true;
  }
  return false;
}

void FigureSaves::WriteNow(uint32_t uid, bool now) {
  if (!uid) return;
  std::lock_guard<std::mutex> lock(taking_);
  if (Entry* e = Find(uid)) e->now.store(now, std::memory_order_release);
}

bool FigureSaves::AnyAsked() const {
  for (const Entry& e : entries_) {
    if (e.now.load(std::memory_order_relaxed)) return true;
  }
  return false;
}

FigureSaves& GameFigureSaves() {
  static FigureSaves saves;
  return saves;
}

void GameTime::Hold(Time now) {
  std::lock_guard<std::mutex> lock(mu_);
  if (holding_) return;
  holding_ = true;
  from_ = now;
}

void GameTime::Go(Time now) {
  std::lock_guard<std::mutex> lock(mu_);
  if (!holding_) return;
  holding_ = false;
  to_ = std::max(now, from_);
  held_ += to_ - from_;
}

GameTime::Time GameTime::At(Time when) const {
  std::lock_guard<std::mutex> lock(mu_);
  if (holding_) return std::min(when, from_) - held_;
  if (when >= to_) return when - held_;
  return std::min(when, from_) - (held_ - (to_ - from_));
}

SaveWait::End SaveWait::Step(std::span<const Figure> figures, Time now) {
  const auto ran = now - start_;
  if (figures.empty()) return waited_ ? End::kGone : End::kNothing;
  bool unsaved = false, silent = false, whole = true;
  std::optional<Time> written;
  for (const Figure& f : figures) {
    if (f.unsaved && !f.looked && ran >= kNoAnswer) {
      silent = true;
    } else {
      unsaved = unsaved || f.unsaved;
    }
    if (f.written && (!written || *f.written > *written)) written = f.written;
    // The game's word counts once it has looked again: what it said before the wait can be older than the last block.
    whole = whole && f.whole && f.looked;
  }
  const bool arriving = !whole && written && now - *written < kQuiet;
  // The game may begin its write only after it has nothing left to tell: the first block is still to come then.
  if (unsaved) {
    was_unsaved_ = true;
    cleared_.reset();
  } else if (was_unsaved_ && !cleared_) {
    cleared_ = now;
  }
  if (!unsaved && !arriving) {
    if (!waited_) return End::kNothing;
    if (silent) return End::kNoAnswer;
    if (whole || !cleared_ || now - *cleared_ >= kQuiet) return written && *written >= start_ - kQuiet ? End::kSaved : End::kNoBlock;
  }
  waited_ = true;
  if (ran >= kLongest) return End::kLongest;
  // `whole`: a save under way may pause for longer on a slow computer; cut off in the middle it would be lost.
  const bool writing = written && now - *written < (whole ? kLimit : kQuiet);
  if (ran >= kLimit && unsaved && !writing) return End::kLimit;
  return End::kNotYet;
}

bool MayHaveLost(SaveWait::End end) {
  return end == SaveWait::End::kNoAnswer || end == SaveWait::End::kLimit || end == SaveWait::End::kLongest;
}

std::string_view SaveWaitText(SaveWait::End end) {
  switch (end) {
    case SaveWait::End::kNothing: return "nothing was waiting to be written";
    case SaveWait::End::kSaved: return "its progress is written";
    case SaveWait::End::kNoBlock: return "the game has nothing left for it and wrote nothing";
    case SaveWait::End::kGone: return "it was taken off meanwhile";
    case SaveWait::End::kNoAnswer: return "the game no longer looks at it";
    case SaveWait::End::kLimit: return "the game didn't write in time";
    case SaveWait::End::kLongest: return "the game was still writing";
    default: return "it waits";
  }
}

}  // namespace skylanders::portal
