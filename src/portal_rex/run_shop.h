#pragma once
// The page of a run's shop, opened by the seller in the hub (run_seller.h, SellerTalkedTo). It belongs to the player who talked
// to him; the purse and the stock are the run's, so what one player buys is there for all. The game stands still behind it, but
// plays on while a friend plays along in their own copy.
//
// It closes with B, when the seller's desk was given to somebody else or freed (the player left, a cutscene began), and after
// SellerDesk::kTimeoutMs without a press, so nobody keeps the shop from the others.

#include <cstdint>

namespace rex::ui {
class ImGuiDrawer;
class WindowedAppContext;
}  // namespace rex::ui

namespace skylanders::run {

// RegisterPortalMenu and ShutdownPortalMenu call these.
void RegisterShopPage(rex::ui::ImGuiDrawer* drawer, rex::ui::WindowedAppContext* app_context);
void ShutdownShopPage();

// `player` (0-3) has the shop for this visit (portal::run::SellerAnswer). Any thread. With a friend's own copy linked, only on
// the PC that player sits at. A page that can't open gives the shop back at once.
void OpenShopPage(uint32_t player, uint32_t visit);

}  // namespace skylanders::run
