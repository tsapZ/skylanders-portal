#include "portal/run_seller.h"

#include <charconv>

namespace skylanders::portal::run {
namespace {

constexpr std::string_view kClosed = "closed", kUsed = "used";

std::string Line(std::string_view what, uint32_t player, uint32_t visit) {
  return std::string(what) + ' ' + std::to_string(player) + ' ' + std::to_string(visit);
}

// Takes "<number>" and the blank after it off the front of `text`.
bool TakeNumber(std::string_view& text, uint32_t& out) {
  const auto [end, error] = std::from_chars(text.data(), text.data() + text.size(), out);
  if (error != std::errc()) return false;
  text.remove_prefix(size_t(end - text.data()));
  if (!text.empty()) {
    if (text.front() != ' ') return false;
    text.remove_prefix(1);
  }
  return true;
}

}  // namespace

SellerAnswer SellerDesk::TalkedTo(uint32_t player, bool may_open, uint64_t now_ms) {
  if (player >= kSellerPlayers) return {};
  if (holder_ != kNobody && holder_ != player) return {false, SellerLine::kBusy, 0};
  if (!may_open) return {false, SellerLine::kNotNow, 0};
  holder_ = player;
  used_ms_ = now_ms;
  return {true, SellerLine::kNone, ++visit_};
}

SellerFreed SellerDesk::Update(uint32_t players, uint64_t now_ms) {
  if (holder_ == kNobody) return SellerFreed::kNo;
  if (((players >> holder_) & 1) == 0) {
    holder_ = kNobody;
    return SellerFreed::kLeft;
  }
  if (now_ms > used_ms_ && now_ms - used_ms_ >= kTimeoutMs) {
    holder_ = kNobody;
    return SellerFreed::kTimeout;
  }
  return SellerFreed::kNo;
}

bool SellerDesk::Closed(uint32_t player, uint32_t visit) {
  if (!Has(player, visit)) return false;
  holder_ = kNobody;
  return true;
}

bool SellerDesk::Used(uint32_t player, uint32_t visit, uint64_t now_ms) {
  if (!Has(player, visit)) return false;
  used_ms_ = now_ms;
  return true;
}

std::string SellerDesk::ClosedText(uint32_t player, uint32_t visit) { return Line(kClosed, player, visit); }
std::string SellerDesk::UsedText(uint32_t player, uint32_t visit) { return Line(kUsed, player, visit); }

bool SellerDesk::Hear(std::string_view text, uint64_t now_ms) {
  const size_t blank = text.find(' ');
  if (blank == std::string_view::npos) return false;
  const std::string_view what = text.substr(0, blank);
  text.remove_prefix(blank + 1);
  uint32_t player = 0, visit = 0;
  if (!TakeNumber(text, player) || !TakeNumber(text, visit) || !text.empty()) return false;
  if (what == kClosed) return Closed(player, visit);
  if (what == kUsed) return Used(player, visit, now_ms);
  return false;
}

SellerPlace::Step SellerPlace::Update(bool wanted, bool in_hub, bool calm, bool there, uint64_t now_ms, bool gone) {
  if (!in_hub) {
    state_ = State::kAway;
    return Step::kNone;
  }
  switch (state_) {
    case State::kAway:
      state_ = State::kWaiting;
      since_ms_ = now_ms;
      tries_ = 0;
      return Step::kNone;
    case State::kWaiting:
      if (!wanted || !calm) {
        since_ms_ = now_ms;  // the wait starts over
        return Step::kNone;
      }
      if (now_ms - since_ms_ < kWaitMs) return Step::kNone;
      state_ = State::kMade;
      since_ms_ = now_ms;
      ++tries_;
      return Step::kMake;
    case State::kMade:
      waited_ms_ = now_ms - since_ms_;
      if (there) {
        state_ = State::kThere;
        tries_ = 0;
        return Step::kArrived;
      }
      if (gone && tries_ < kTries) {  // taken away before he was there: again after a new wait
        state_ = State::kWaiting;
        since_ms_ = now_ms;
        return Step::kNone;
      }
      if (waited_ms_ < kGiveUpMs) return Step::kNone;
      state_ = State::kDone;
      return Step::kGaveUp;
    case State::kThere:
      if (!there) {  // the game took him away without leaving the hub (another stage of it)
        state_ = State::kWaiting;
        since_ms_ = now_ms;
      }
      return Step::kNone;
    case State::kDone:
      return Step::kNone;
  }
  return Step::kNone;
}

}  // namespace skylanders::portal::run
