#include "portal_rex/run_seller.h"

#include <mutex>
#include <string>

#include <rex/chrono/clock.h>
#include <rex/cvar.h>
#include <rex/logging.h>

#if __has_include(<rex/system/guest_turns_link.h>)
#include <rex/system/guest_turns_log.h>
#define SKYLANDERS_LINKED_COPIES 1
#endif

namespace skylanders::run {
namespace {

using portal::run::SellerAnswer;
using portal::run::SellerDesk;
using portal::run::SellerFreed;
using portal::run::SellerLine;
using portal::run::SellerPlace;

std::mutex g_mutex;  // all below
SellerDesk g_desk;
SellerPlace g_place;
bool g_may_open = false;  // the last frame's
uint64_t g_used_told_ms = 0;

// The game's own clock: with two linked copies it is the same in both.
uint64_t Now() { return rex::chrono::Clock::QueryGuestUptimeMillis(); }

bool Linked() {
#ifdef SKYLANDERS_LINKED_COPIES
  static const bool linked = rex::system::GuestTurnsLinked();
  return linked;
#else
  return false;
#endif
}

void Heard(const std::string& text) {
  std::lock_guard lock(g_mutex);
  const uint32_t before = g_desk.holder();
  if (g_desk.Hear(text, Now()) && before != g_desk.holder()) {
    REXLOG_INFO("Seller: player {} closed the shop", before + 1);
  }
}

// What the page says: to both copies through the link, else straight in.
void Say(const std::string& text) {
#ifdef SKYLANDERS_LINKED_COPIES
  if (Linked()) {
    rex::system::GuestTurnsPost("seller", text);
    return;
  }
#endif
  Heard(text);
}

}  // namespace

SellerOrders SellerFrame(const SellerSight& sight) {
#ifdef SKYLANDERS_LINKED_COPIES
  // Here and not at the first word: the other copy's may come first.
  [[maybe_unused]] static const bool listening = [] {
    if (Linked()) {
      rex::system::SetGuestTurnsHandler("seller", [](uint32_t, const std::string& text) { Heard(text); });
    }
    return true;
  }();
#endif
  SellerOrders orders;
  std::lock_guard lock(g_mutex);
  const uint64_t now = Now();
  g_may_open = sight.in_hub && sight.may_open;
  const uint32_t holder = g_desk.holder();
  if (holder != SellerDesk::kNobody && (!sight.in_hub || sight.cutscene)) {
    REXLOG_INFO("Seller: the shop is free, {}", sight.in_hub ? "a cutscene began" : "the hub is gone");
    g_desk.Clear();
  }
  switch (g_desk.Update(sight.players, now)) {
    case SellerFreed::kLeft:
      REXLOG_INFO("Seller: the shop is free, player {} left or fell", holder + 1);
      break;
    case SellerFreed::kTimeout:
      REXLOG_INFO("Seller: the shop is free, no sign of player {} for {} s", holder + 1, SellerDesk::kTimeoutMs / 1000);
      break;
    case SellerFreed::kNo:
    case SellerFreed::kClosed:
      break;
  }
  // Only there while the shop is (run_shop_every); with two linked copies he stays, their run files may differ.
  const bool wanted = REXCVAR_GET(run_seller) && (REXCVAR_GET(run_shop_every) <= 1 || Linked() || ShopOpen());
  switch (g_place.Update(wanted, sight.in_hub, sight.calm, sight.there, now, sight.gone)) {
    case SellerPlace::Step::kMake:
      orders.make = true;
      if (!Linked()) orders.element = SellerElement();
      break;
    case SellerPlace::Step::kArrived:
      REXLOG_INFO("Seller: the character is there after {} ms", g_place.waited_ms());
      break;
    case SellerPlace::Step::kGaveUp:
      REXLOG_WARN("Seller: no character came");
      break;
    case SellerPlace::Step::kNone:
      break;
  }
  return orders;
}

SellerAnswer SellerTalkedTo(uint32_t player) {
  SellerAnswer answer;
  uint32_t holder;
  {
    std::lock_guard lock(g_mutex);
    holder = g_desk.holder();
    answer = g_desk.TalkedTo(player, g_may_open, Now());
  }
  REXLOG_INFO("Seller: talked to by player {}", player + 1);
  if (answer.open) {
    // The wares are this PC's run file's: with two linked copies nothing the game does may depend on them.
    std::string wares;
    for (const SellerWare& ware : SellerWares()) wares += (wares.empty() ? "" : ", ") + ware.skylander;
    if (wares.empty() && !Linked()) answer.line = SellerLine::kNothingLeft;
    REXLOG_INFO("Seller: the shop opens for player {}: {}", player + 1, wares.empty() ? "nothing in stock" : wares);
  } else if (answer.line == SellerLine::kBusy) {
    REXLOG_INFO("Seller: player {} has to wait, player {} has the shop", player + 1, holder + 1);
  } else if (answer.line == SellerLine::kNotNow) {
    REXLOG_INFO("Seller: the shop can't open now");
  }
  return answer;
}

bool SellerHolds(uint32_t player, uint32_t visit) {
  std::lock_guard lock(g_mutex);
  return g_desk.Holds(player, visit);
}

void SellerClosed(uint32_t player, uint32_t visit) { Say(SellerDesk::ClosedText(player, visit)); }

void SellerUsed(uint32_t player, uint32_t visit) {
  {
    // Every ten seconds is enough, so a page can say it in every frame.
    std::lock_guard lock(g_mutex);
    const uint64_t now = Now();
    if (g_used_told_ms != 0 && now >= g_used_told_ms && now - g_used_told_ms < 10'000) return;
    g_used_told_ms = now;
  }
  Say(SellerDesk::UsedText(player, visit));
}

}  // namespace skylanders::run
