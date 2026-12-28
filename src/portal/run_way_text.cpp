#include "portal/run_way_text.h"
#include "portal/texts.h"

#include <algorithm>

namespace skylanders::run_way_text {

namespace {

namespace logic = portal::run;
using logic::Mode;
using logic::ModeValues;

constexpr Line kOn{"On", "An"};
constexpr Line kOff{"Off", "Aus"};

std::string_view ValueIn(const ModeValues& values, std::string_view name) {
  const auto it = std::find_if(values.begin(), values.end(), [&](const auto& value) { return value.first == name; });
  return it == values.end() ? std::string_view() : std::string_view(it->second);
}
bool On(const ModeValues& values, std::string_view name) { return ValueIn(values, name) == "true"; }
bool HasNumber(const ModeValues& values, std::string_view name) {
  const std::string_view value = ValueIn(values, name);
  return !value.empty() && value != "0";
}
// run_shop_every: 1, always, also without the setting.
int ShopEvery(const ModeValues& values) {
  const std::string_view value = ValueIn(values, "run_shop_every");
  return value == "2" ? 2 : value == "3" ? 3 : 1;
}
std::string EveryText(int every, bool german) {
  if (every <= 1) return german ? "Immer" : texts::T("Always");
  if (german) return "Alle " + std::to_string(every) + " Level";
  return texts::T(every == 2 ? "Every 2nd level" : "Every 3rd level");
}
bool IsRun(Mode mode) { return mode == Mode::kSoulGems || mode == Mode::kNuzlocke; }

// Finished levels bring Skylanders by themselves or by a choice.
bool LevelsBring(const ModeValues& values) { return On(values, "run_level_random") || On(values, "run_level_pick"); }

// Soul Gems bring Skylanders. The values say it for the run that goes too (logic::WithRules).
bool GemsBring(const PageState& state) {
  const Mode mode = logic::ModeOf(state.values);
  return mode == Mode::kSoulGems || (mode == Mode::kNuzlocke && On(state.values, "run_nuzlocke_gems"));
}

// Parts of a group's short text, "Only this game, second chance": the first with a capital.
std::string Parts(const std::vector<std::string>& parts, const Line& none, bool german) {
  if (parts.empty()) return none.In(german);
  std::string out;
  for (const std::string& part : parts) out += (out.empty() ? "" : ", ") + part;
  if (out[0] >= 'a' && out[0] <= 'z') out[0] = char(out[0] - 'a' + 'A');
  return out;
}

// run_packs with the shop as it is set: without one nobody can buy a pack.
logic::PackWay PacksBy(const ModeValues& values) {
  const std::string_view value = ValueIn(values, "run_packs");
  return logic::PackWayOf(value.size() == 1 ? value[0] - '0' : 0, On(values, "run_shop"));
}

std::string PacksInfo(const PageState& state, bool german) {
  if (!state.game.empty() && logic::PacksOf(state.game).empty()) {
    return german ? "Hier gibt es keine, in den anderen Spielen schon" : texts::T("This game has none, the other five do");
  }
  switch (PacksBy(state.values)) {
    case logic::PackWay::kShop: return german ? "Eins ist im Shop, nach der Story sind alle offen" : texts::T("The shop has one, after the story all are open");
    case logic::PackWay::kLevels:
      return german ? "Jedes dritte neue Level \xC3\xB6" "ffnet das n\xC3\xA4" "chste" : texts::T("Every third new level opens the next one");
    case logic::PackWay::kStory:
      return german ? "Alle offen, wenn die Story geschafft ist" : texts::T("All open once the story is finished");
    case logic::PackWay::kOpen: break;
  }
  return german ? "Du kannst sie von Anfang an spielen" : texts::T("You can play them from the start");
}

std::string TeamSizeText(const ModeValues& values, bool german) {
  if (!HasNumber(values, "run_team_size")) return german ? "Kein Limit" : texts::T("No limit");
  return (german ? "h\xC3\xB6" "chstens " : texts::T("at most ")) + std::string(ValueIn(values, "run_team_size"));
}

// Two Skylanders of `game` whose Soul Gems can be mixed up, for the example.
std::pair<std::string, std::string> TwoWithGems(std::string_view game) {
  if (game.empty()) game = "Spyro's Adventure";
  std::vector<std::string> names = logic::GemSkylanders(game);
  std::erase_if(names, [&](const std::string& name) { return logic::IsStarter(game, name); });
  if (names.size() < 2) return {"Stealth Elf", "Wrecking Ball"};
  return {names.front(), names[names.size() / 2]};
}

std::string RandomInfo(const PageState& state, bool german) {
  const bool pick = On(state.values, "run_level_pick"), gems = GemsBring(state);
  constexpr Line kNotUsed{"Not used: you choose the one of each level", "Ohne Wirkung: Den einen pro Level w\xC3\xA4hlst du"};
  constexpr Line kAfterChoice{"You choose first, the rest come at random", "Erst w\xC3\xA4hlst du, der Rest kommt zuf\xC3\xA4llig"};
  constexpr Line kOnePerLevel{"Each new level brings one", "Jedes neue Level bringt einen"};
  constexpr Line kWithoutGem{"New levels bring those without a Soul Gem", "Neue Level bringen die ohne Seelenstein"};
  if (pick) return (gems ? kAfterChoice : kNotUsed).In(german);
  return (gems ? kWithoutGem : kOnePerLevel).In(german);
}

std::string WayInfo(const PageState& state, bool german) {
  constexpr Line kByLevels{"Levels bring them, Soul Gems don't", "Level bringen sie, Seelensteine nicht"};
  constexpr Line kByGems{"Soul Gems bring theirs, new levels the others", "Seelensteine bringen ihren, Level die anderen"};
  constexpr Line kByGemsAlone{"Soul Gems bring theirs, new levels nobody", "Seelensteine bringen ihren, neue Level niemanden"};
  if (const Line* hint = ModeHint(state); hint && !state.run.lost && !GemsBring(state)) return hint->In(german);
  if (!GemsBring(state)) return kByLevels.In(german);
  return (LevelsBring(state.values) ? kByGems : kByGemsAlone).In(german);
}

std::string ItemsInfo(std::string_view game, bool german) {
  if (game == "Trap Team") return german ? "Auch Fallen, aber nie Wasser und Leben" : texts::T("Traps too, but never Water and Life");
  if (game == "Imaginators") {
    return german ? "Auch Kristalle, aber dein erster geht immer" : texts::T("Crystals too, but your first one always works");
  }
  return german ? "Neue Level schalten sie nach und nach frei" : texts::T("New levels unlock them bit by bit");
}

// The groups in the page's order.
constexpr PageRow kRuleGroups[] = {PageRow::kNewSkylanders, PageRow::kShardsAndShop, PageRow::kLockedAtFirst,
                                   PageRow::kWhenOneFalls, PageRow::kExtraRules};

// How many rows `group` has when everything in it is on.
size_t MostRows(PageRow group, const ModeValues& values, const Offers& offers) {
  if (group == PageRow::kShardsAndShop) {
    return (logic::ModeOf(values) != Mode::kSoulGems ? 2 : offers.seller ? 4 : 3) + (offers.stars ? 1 : 0);
  }
  return GroupRows(group, values, offers).size();
}

std::string GroupValue(PageRow group, const ModeValues& values, bool german) {
  const Mode mode = logic::ModeOf(values);
  std::vector<std::string> on;
  const auto add = [&](bool is, const Line& line) {
    if (is) on.emplace_back(line.In(german));
  };
  switch (group) {
    case PageRow::kNewSkylanders: {
      const bool gems = mode == Mode::kSoulGems || On(values, "run_nuzlocke_gems"), levels = LevelsBring(values);
      if (gems && levels) return german ? "Seelensteine, Level" : texts::T("Soul Gems, levels");
      if (gems || levels) return (gems ? kGems : kLevels).In(german);
      if (On(values, "run_shop")) return german ? "Nur der Shop" : texts::T("Only the shop");
      return german ? "Niemand" : texts::T("Nobody");
    }
    case PageRow::kShardsAndShop:
      if (On(values, "run_shop") && ShopEvery(values) > 1) {
        return german ? "Shop alle " + std::to_string(ShopEvery(values)) + " Level" : std::string(texts::T(ShopEvery(values) == 2 ? "Shop every 2nd level" : "Shop every 3rd level"));
      }
      if (On(values, "run_shop") && On(values, "run_seller") && mode == Mode::kSoulGems) {
        return german ? "An, H\xC3\xA4ndler im Hub" : texts::T("On, seller in the hub");
      }
      return (On(values, "run_shop") ? kOn : kOff).In(german);
    case PageRow::kLockedAtFirst:
      add(On(values, "run_items_locked"), {"magic items", "Magische Objekte"});
      add(PacksBy(values) != logic::PackWay::kOpen, {"adventure packs", "Abenteuer-Pakete"});
      return Parts(on, {"Nothing", "Nichts"}, german);
    case PageRow::kWhenOneFalls:
      add(On(values, "run_fall_here"), {"only this game", "nur dieses Spiel"});
      add(On(values, "run_second_chance"), {"second chance", "zweite Chance"});
      add(On(values, "run_versions_apart"), {"one version", "eine Version"});
      return Parts(on, {"Gone in all six games", "In allen sechs Spielen weg"}, german);
    case PageRow::kExtraRules:
      if (HasNumber(values, "run_team_size")) on.push_back(TeamSizeText(values, german));
      add(On(values, "run_no_healing"), {"no healing", "keine Heilung"});
      add(On(values, "run_gates_open"), {"gates open", "Tore offen"});
      return Parts(on, {"None", "Keine"}, german);
    case PageRow::kRules: return german ? "Fest" : texts::T("Fixed");
    default: return {};
  }
}

}  // namespace

std::string With(const Line& line, bool german, std::initializer_list<std::string> values) {
  std::string out;
  std::string_view left = line.In(german);
  for (const std::string& value : values) {
    const size_t at = left.find("%s");
    if (at == std::string_view::npos) break;
    out.append(left.substr(0, at)).append(value);
    left.remove_prefix(at + 2);
  }
  return out.append(left);
}

std::string NameList(const std::vector<std::string>& names, bool german) {
  std::string out;
  for (size_t i = 0; i < names.size(); ++i) {
    if (i > 0) out += i + 1 == names.size() ? (german ? " und " : texts::T(" and ")) : ", ";
    out += names[i];
  }
  return out;
}

const Line& ModeName(Mode mode) {
  switch (mode) {
    case Mode::kChallenge: return kChallenge;
    case Mode::kSoulGems: return kSoulGemRun;
    case Mode::kNuzlocke: return kNuzlocke;
    default: return kNormal;
  }
}

const Line& ModeText(Mode mode, const ModeValues& values) {
  switch (mode) {
    case Mode::kChallenge: return On(values, "run_no_healing") ? kChallengeRulesInfo : kChallengeInfo;
    case Mode::kSoulGems: return kSoulGemRunInfo;
    case Mode::kNuzlocke: return kNuzlockeInfo;
    default: return kNormalInfo;
  }
}

RunNumbers NumbersOf(const logic::RunState& run, std::string_view game, const ModeValues& values) {
  RunNumbers out;
  if (On(values, "run_shop")) out.shop_in = logic::ShopOpensIn(run, ShopEvery(values));
  const bool shop = On(values, "run_shop") && out.shop_in == 0;
  out.begun = logic::RunBegun(run);
  out.goes = logic::RunGoes(run);
  out.lost = logic::RunLost(run, shop);
  out.lost_here = out.lost && !game.empty() && !logic::WholeOf(run, game).open.empty();
  out.first_taken = run.starters != 0;
  out.chance_used = run.chances > 0;
  // The file doesn't name the starters of a Soul Gem run; they are in it all the same.
  out.in_run = logic::SplitList(run.nuzlocke ? run.open : logic::WithStarters(run.open, game)).size();
  out.fallen = logic::SplitList(run.fallen).size();
  if (!run.versions.empty() && !game.empty()) out.fallen += logic::FallenVersions(run, game).size();
  out.levels = logic::SplitList(run.done).size();
  out.shards = run.coins;
  return out;
}

std::string LevelsText(size_t levels, bool german) {
  return std::to_string(levels) + (german ? " Level geschafft" : texts::T(levels == 1 ? " level finished" : " levels finished"));
}

std::string NumbersText(const PageState& state, bool german) {
  if (!state.run.begun) return {};
  const std::string in_run = std::to_string(state.run.in_run) + (german ? " dabei, " : texts::T(" in the run, "));
  if (logic::ModeOf(state.values) != Mode::kNuzlocke) return in_run + LevelsText(state.run.levels, german);
  return in_run + std::to_string(state.run.fallen) + (german ? " gefallen" : texts::T(" fallen"));
}

const Line* ModeHint(const PageState& state) {
  static constexpr Line kOver{"Run over: everyone fell. Start a new run", "Durchlauf vorbei: Alle gefallen. Fang neu an"};
  static constexpr Line kOverHere{"Run over in this game. Start a new run", "In diesem Spiel vorbei. Fang neu an"};
  static constexpr Line kNoWay{"Nobody new joins: turn on levels or the shop", "Niemand kommt dazu: Schalte Level oder Shop ein"};
  static constexpr Line kNoWayFixed{"Nobody new joins. For other rules start a new run", "Niemand kommt dazu. Andere Regeln: Fang neu an"};
  static constexpr Line kOnlyGems{"Only Soul Gems bring new Skylanders now", "Neue Skylander kommen nur durch Seelensteine"};
  if (!IsRun(logic::ModeOf(state.values))) return nullptr;
  if (state.run.lost) return state.run.lost_here ? &kOverHere : &kOver;
  if (LevelsBring(state.values) || On(state.values, "run_shop")) return nullptr;
  return GemsBring(state) ? &kOnlyGems : state.stage == Stage::kFixed ? &kNoWayFixed : &kNoWay;
}

RowKind KindOf(PageRow row) {
  switch (row) {
    case PageRow::kMode: return RowKind::kMode;
    case PageRow::kNewSkylanders:
    case PageRow::kShardsAndShop:
    case PageRow::kLockedAtFirst:
    case PageRow::kWhenOneFalls:
    case PageRow::kExtraRules:
    case PageRow::kRules: return RowKind::kGroup;
    case PageRow::kStartRun:
    case PageRow::kOpenShop:
    case PageRow::kRunCode:
    case PageRow::kNewRun: return RowKind::kOpen;
    case PageRow::kWay:
    case PageRow::kRedraw:
    case PageRow::kShopEvery:
    case PageRow::kPacks:
    case PageRow::kTeamSize: return RowKind::kSteps;
    default: return RowKind::kSwitch;
  }
}

std::string_view SettingOf(PageRow row) {
  switch (row) {
    case PageRow::kWay: return "run_nuzlocke_gems";
    case PageRow::kGemRandom: return "run_gem_random";
    case PageRow::kGemFinish: return "run_gem_finish";
    case PageRow::kLevelRandom: return "run_level_random";
    case PageRow::kPick: return "run_level_pick";
    case PageRow::kStarsMore: return "run_stars_more";
    case PageRow::kStarShards: return "run_star_shards";
    case PageRow::kRedraw: return "run_redraw";
    case PageRow::kShop: return "run_shop";
    case PageRow::kShopEvery: return "run_shop_every";
    case PageRow::kShopMissed: return "run_shop_missed";
    case PageRow::kSeller: return "run_seller";
    case PageRow::kItemsLocked: return "run_items_locked";
    case PageRow::kPacks: return "run_packs";
    case PageRow::kFallHere: return "run_fall_here";
    case PageRow::kSecondChance: return "run_second_chance";
    case PageRow::kVersionsApart: return "run_versions_apart";
    case PageRow::kTeamSize: return "run_team_size";
    case PageRow::kNoHealing: return "run_no_healing";
    case PageRow::kGatesOpen: return "run_gates_open";
    default: return {};
  }
}

std::vector<PageRow> GroupRows(PageRow group, const ModeValues& values, const Offers& offers) {
  const Mode mode = logic::ModeOf(values);
  const bool nuzlocke = mode == Mode::kNuzlocke;
  std::vector<PageRow> rows;
  const auto add = [&](PageRow row, bool there = true) {
    if (there) rows.push_back(row);
  };
  switch (group) {
    case PageRow::kRules:
      for (const PageRow one : kRuleGroups) {
        for (const PageRow row : GroupRows(one, values, offers)) add(row, row != PageRow::kSeller);
      }
      break;
    case PageRow::kNewSkylanders:
      if (!IsRun(mode)) break;
      add(PageRow::kWay, nuzlocke);
      add(PageRow::kGemRandom, !nuzlocke && offers.gem_random);  // a Nuzlocke run's gems always bring their own
      add(PageRow::kGemFinish, !nuzlocke || On(values, "run_nuzlocke_gems"));
      add(PageRow::kLevelRandom);
      add(PageRow::kPick);
      add(PageRow::kStarsMore, offers.stars);
      add(PageRow::kRedraw, nuzlocke);
      break;
    case PageRow::kShardsAndShop:
      if (!IsRun(mode)) break;
      add(PageRow::kShop);
      add(PageRow::kShopEvery, On(values, "run_shop"));
      add(PageRow::kStarShards, offers.stars && On(values, "run_shop"));
      add(PageRow::kShopMissed, !nuzlocke && On(values, "run_shop"));  // a Nuzlocke run's shop has no gem Skylanders
      add(PageRow::kSeller, !nuzlocke && offers.seller && On(values, "run_shop"));  // he only knows a Soul Gem run so far
      break;
    case PageRow::kLockedAtFirst:
      add(PageRow::kItemsLocked, IsRun(mode));
      add(PageRow::kPacks, IsRun(mode));
      break;
    case PageRow::kWhenOneFalls:
      if (!nuzlocke) break;
      add(PageRow::kFallHere);
      add(PageRow::kSecondChance);
      add(PageRow::kVersionsApart);
      break;
    case PageRow::kExtraRules:
      if (mode == Mode::kNormal) break;  // no rules at all (the owner, 2026-12-24); with one it is a Challenge
      add(PageRow::kTeamSize);
      add(PageRow::kNoHealing, offers.no_healing);
      add(PageRow::kGatesOpen, offers.gates);
      break;
    default: break;
  }
  return rows;
}

std::vector<PageRow> FirstPage(const ModeValues& values, const Offers& offers, Stage stage) {
  const Mode mode = logic::ModeOf(values);
  std::vector<PageRow> rows;
  if (stage != Stage::kSetup) {
    rows.push_back(PageRow::kMode);
    if (IsRun(mode) && On(values, "run_shop")) rows.push_back(PageRow::kOpenShop);
  }
  if (stage == Stage::kFixed) {
    const std::vector<PageRow> shop = GroupRows(PageRow::kShardsAndShop, values, offers);
    if (std::find(shop.begin(), shop.end(), PageRow::kSeller) != shop.end()) rows.push_back(PageRow::kSeller);  // no rule
    rows.insert(rows.end(), {PageRow::kRules, PageRow::kRunCode, PageRow::kNewRun});
    return rows;
  }
  for (const PageRow group : kRuleGroups) {
    const std::vector<PageRow> in = GroupRows(group, values, offers);
    if (in.empty()) continue;
    rows.push_back(MostRows(group, values, offers) == 1 ? in.front() : group);
  }
  if (mode != Mode::kNormal) rows.push_back(PageRow::kRunCode);
  if (IsRun(mode)) rows.push_back(stage == Stage::kSetup ? PageRow::kStartRun : PageRow::kNewRun);
  return rows;
}

std::string RowLabel(PageRow row, const ModeValues& values, bool german) {
  const auto tr = [&](const char* en, const char* de) { return std::string(texts::Pick(german, en, de)); };
  switch (row) {
    case PageRow::kMode: return tr("Mode: ", "Modus: ") + ModeName(logic::ModeOf(values)).In(german);
    case PageRow::kOpenShop: return tr("Shop", "Shop");
    case PageRow::kNewSkylanders: return tr("New Skylanders", "Neue Skylander");
    case PageRow::kShardsAndShop: return tr("Light Shards and shop", "Lichtsplitter und Shop");
    case PageRow::kLockedAtFirst: return tr("Locked at first", "Anfangs gesperrt");
    case PageRow::kWhenOneFalls: return tr("When one falls", "Wenn einer f\xC3\xA4llt");
    case PageRow::kExtraRules: return tr("Extra rules", "Extraregeln");
    case PageRow::kRunCode: return tr("Run code", "Durchlauf-Code");
    case PageRow::kNewRun: return kNewRun.In(german);
    case PageRow::kRules: return tr("Rules", "Regeln");
    case PageRow::kStartRun: return german ? "Start" : texts::T("Start", "Starten");  // not the button Start
    case PageRow::kWay: return tr("New ones by", "Neue kommen durch");
    case PageRow::kGemRandom: return tr("Random Skylander in a Soul Gem", "Zuf\xC3\xA4lliger Skylander im Seelenstein");
    case PageRow::kGemFinish: return tr("Replays: gem counts at the end", "Wiederholt: Stein erst am Ende");
    case PageRow::kLevelRandom: return tr("Random Skylander after a level", "Zuf\xC3\xA4lliger Skylander nach einem Level");
    case PageRow::kStarsMore: return tr("All stars bring one more", "Alle Sterne bringen noch einen");
    case PageRow::kStarShards: return tr("Light Shards for new stars", "Lichtsplitter f\xC3\xBCr neue Sterne");
    case PageRow::kPick: return tr("Pick one of three after a level", "Nach einem Level einen aus drei w\xC3\xA4hlen");
    case PageRow::kRedraw: return tr("Draw the elements again", "Elemente neu ziehen");
    case PageRow::kShop: return tr("Light Shards and a shop", "Lichtsplitter und ein Shop");
    case PageRow::kShopEvery: return tr("How often the shop is there", "Wie oft der Shop da ist");
    case PageRow::kShopMissed: return tr("Missed Soul Gems first", "Verpasste Seelensteine zuerst");
    case PageRow::kSeller: return tr("Seller in the hub", "H\xC3\xA4ndler im Hub");
    case PageRow::kItemsLocked: return tr("Magic items locked at first", "Magische Objekte anfangs gesperrt");
    case PageRow::kPacks: return tr("Adventure packs", "Abenteuer-Pakete");
    case PageRow::kFallHere: return tr("Gone only in this game", "Nur in diesem Spiel weg");
    case PageRow::kSecondChance: return tr("One second chance", "Eine zweite Chance");
    case PageRow::kVersionsApart: return tr("Versions fall one by one", "Versionen fallen einzeln");
    case PageRow::kTeamSize: return tr("Different Skylanders per level", "Verschiedene Skylander pro Level");
    case PageRow::kNoHealing: return tr("No healing", "Keine Heilung");
    case PageRow::kGatesOpen: return tr("Elemental Gates open for everyone", "Elementartore offen f\xC3\xBCr alle");
  }
  return {};
}

std::string RowValue(PageRow row, const ModeValues& values, bool german) {
  switch (KindOf(row)) {
    case RowKind::kGroup: return GroupValue(row, values, german);
    case RowKind::kSwitch: return (On(values, SettingOf(row)) ? kOn : kOff).In(german);
    case RowKind::kSteps: break;
    default: return {};
  }
  if (row == PageRow::kWay) return (On(values, "run_nuzlocke_gems") ? kGems : kLevels).In(german);
  if (row == PageRow::kTeamSize) return TeamSizeText(values, german);
  if (row == PageRow::kShopEvery) return EveryText(ShopEvery(values), german);
  if (row == PageRow::kPacks) {
    switch (PacksBy(values)) {
      case logic::PackWay::kShop: return german ? "Im Shop" : texts::T("In the shop");
      case logic::PackWay::kLevels: return EveryText(int(logic::kPackEvery), german);
      case logic::PackWay::kStory: return german ? "Nach der Story" : texts::T("After the story");
      case logic::PackWay::kOpen: break;
    }
    return german ? "Offen" : texts::T("Open");
  }
  if (!HasNumber(values, "run_redraw")) return german ? "Nie" : texts::T("Never");
  return std::string(ValueIn(values, "run_redraw")) + "x";
}

std::string RowInfo(PageRow row, const PageState& state, bool german) {
  const auto tr = [&](const char* en, const char* de) { return std::string(texts::Pick(german, en, de)); };
  switch (row) {
    case PageRow::kMode: {
      // While the run goes its numbers stand in the row itself.
      const std::string numbers = state.stage == Stage::kFixed ? std::string() : NumbersText(state, german);
      const Line* hint = ModeHint(state);
      const std::string says = (hint ? *hint : ModeText(logic::ModeOf(state.values), state.values)).In(german);
      return numbers.empty() ? says : says + "\n" + numbers;
    }
    case PageRow::kOpenShop:
      if (state.run.shop_in == 1) return tr("Opens after your next new level", "\xC3\x96" "ffnet nach deinem n\xC3\xA4" "chsten neuen Level");
      if (state.run.shop_in > 1) {
        return With({"Opens after %s more new levels", "\xC3\x96" "ffnet nach %s weiteren neuen Leveln"}, german,
                    {std::to_string(state.run.shop_in)});
      }
      return tr("You have ", "Du hast ") + ShardsWord(state.run.shards, german);
    case PageRow::kNewSkylanders: return tr("How new ones join your run", "So kommen neue in deinen Durchlauf");
    case PageRow::kShardsAndShop:
      return tr("What new levels bring, and where you spend it", "Was neue Level bringen und wo du es ausgibst");
    case PageRow::kLockedAtFirst: return tr("What you have to unlock first", "Was du erst freischalten musst");
    case PageRow::kWhenOneFalls:
      // Falling off a ledge doesn't count: said once, here and with the mode.
      return tr("When one is out of health: what happens then", "Wenn einer ersch\xC3\xB6pft ist: Was dann passiert");
    case PageRow::kExtraRules: return tr("Harder or easier, as you like", "Schwerer oder leichter, wie du willst");
    case PageRow::kRunCode: return tr("Your rules as a code for friends", "Deine Regeln als Code f\xC3\xBCr Freunde");
    case PageRow::kNewRun:
      return tr("Your run starts again, in all six games", "Dein Durchlauf beginnt neu, in allen sechs Spielen");
    case PageRow::kRules:
      return tr("To look at. A new run can have others", "Zum Ansehen. Ein neuer Durchlauf kann andere haben");
    case PageRow::kStartRun: return tr("A new run begins with these rules", "Mit diesen Regeln beginnt ein neuer Durchlauf");
    case PageRow::kWay: return WayInfo(state, german);
    case PageRow::kGemRandom: {
      // The thing itself with an example: the short text said only the small print (the owner didn't understand it, 2026-12-26).
      const auto [gem, joins] = TwoWithGems(state.game);
      return With({"On: the Soul Gems are mixed up. The gem of %s may bring %s, in every run somebody else. Off: each gem brings its "
                   "own Skylander.",
                   "An: Die Seelensteine sind vertauscht. Aus dem von %s kommt vielleicht %s, in jedem Durchlauf jemand anderes. "
                   "Aus: Jeder bringt seinen eigenen Skylander."},
                  german, {gem, joins});
    }
    case PageRow::kGemFinish:
      return tr("In a finished level: finish it again for its gem", "In geschafften Leveln z\xC3\xA4hlt ein Stein erst am Ende");
    case PageRow::kLevelRandom: return RandomInfo(state, german);
    case PageRow::kStarsMore:
      return logic::ModeOf(state.values) == Mode::kNuzlocke
                 ? tr("All stars of a level: the last fallen one is back", "Alle Sterne holen den zuletzt Gefallenen zur\xC3\xBC" "ck")
                 : tr("All stars of a level: you choose one more", "Alle Sterne eines Levels: Du w\xC3\xA4hlst noch einen");
    case PageRow::kStarShards:
      return tr("10 for each new star, 20 more for all of a level", "10 je neuem Stern, 20 mehr f\xC3\xBCr alle im Level");
    case PageRow::kPick:
      // Without the shop nothing takes Light Shards, so there are none for turning a choice down either.
      return On(state.values, "run_shop") ? tr("You choose who joins, or take Light Shards", "Du w\xC3\xA4hlst, wer dazukommt, oder Lichtsplitter")
                                          : tr("You choose who joins", "Du w\xC3\xA4hlst, wer dazukommt");
    case PageRow::kRedraw:
      return state.run.first_taken && state.stage != Stage::kFixed ? tr("From your next run on, you have your first one", "Erst im n\xC3\xA4" "chsten Durchlauf, du hast schon einen")
                                   : tr("At the start, three others to choose from", "Am Anfang drei andere zur Auswahl");
    case PageRow::kShop: return tr("New levels bring Light Shards to buy Skylanders", "Neue Level bringen Lichtsplitter zum Einkaufen");
    case PageRow::kShopEvery:
      return ShopEvery(state.values) == 1
                 ? tr("New offers after every new level", "Neue Angebote nach jedem neuen Level")
                 : tr("It goes again when you finish the next new level", "Mit dem n\xC3\xA4" "chsten neuen Level ist er wieder weg");
    case PageRow::kShopMissed:
      return tr("The shop has gems of finished levels first", "Der Shop hat zuerst Steine aus geschafften Leveln");
    case PageRow::kSeller: return tr("Talk to them there; the shop here stays open too", "Sprich dort mit ihm; der Shop hier bleibt offen");
    case PageRow::kItemsLocked: return ItemsInfo(state.game, german);
    case PageRow::kPacks: return PacksInfo(state, german);
    case PageRow::kFallHere:
      return tr("Who falls from now on stays in the other five", "Wer ab jetzt f\xC3\xA4llt, bleibt in den anderen f\xC3\xBCnf");
    case PageRow::kSecondChance:
      return state.run.chance_used ? tr("Already used in this run", "In diesem Durchlauf schon verbraucht")
                                   : tr("The next one to fall stays, only once per run", "Wer als N\xC3\xA4" "chstes f\xC3\xA4llt, bleibt, nur einmal");
    case PageRow::kVersionsApart:
      return tr("Spyro falls, Legendary Spyro is still there", "F\xC3\xA4llt Spyro, ist Legendary Spyro noch da");
    case PageRow::kTeamSize:
      return tr("How many different ones each player may use in a level", "So viele darf jeder Spieler in einem Level einsetzen");
    case PageRow::kNoHealing:
      return tr("Food heals nobody; a new level gives a quarter", "Kein Essen heilt; ein neues Level gibt ein Viertel");
    case PageRow::kGatesOpen:
      if (state.game == "Trap Team") {
        return tr("In a run or a Challenge everyone opens them, not only Trap Masters of that element",
                  "Im Durchlauf und in der Herausforderung \xC3\xB6" "ffnet sie jeder, nicht nur ein Trap Master des Elements");
      }
      return tr("In a run or a Challenge every Skylander opens them, whatever their element",
                "Im Durchlauf und in der Herausforderung \xC3\xB6" "ffnet sie jeder Skylander, egal welches Element");
  }
  return {};
}

bool RowFixed(PageRow row, const PageState& state) {
  return state.stage == Stage::kFixed && logic::IsRunRule(SettingOf(row), logic::ModeOf(state.values) == Mode::kNuzlocke);
}

bool RowIdle(PageRow row, const PageState& state) {
  return row == PageRow::kLevelRandom && On(state.values, "run_level_pick") && !GemsBring(state);
}

std::string RulesText(const ModeValues& values, bool german) {
  const Offers offers{On(values, "run_gem_random"), On(values, "run_seller"), On(values, "run_no_healing"), true,
                      On(values, "run_gates_open")};
  std::string out;
  for (const PageRow group : kRuleGroups) {
    for (const PageRow row : GroupRows(group, values, offers)) {
      out += (out.empty() ? "" : "\n") + RowLabel(row, values, german) + texts::Colon() + RowValue(row, values, german);
    }
  }
  return out;
}

std::string NewRunText(const PageState& state, bool german) {
  constexpr Line kGone{"Gone: who joined, the levels that counted, Light Shards and unlocked items, in all six games. Your saves "
                       "and figures stay.",
                       "Weg sind: wer dabei war, die gez\xC3\xA4hlten Level, Lichtsplitter und freigeschaltete Objekte, in allen sechs "
                       "Spielen. Spielst\xC3\xA4nde und Figuren bleiben."};
  constexpr Line kOldGems{" Soul Gems already found in a save don't come back, so it's best to start a new save.",
                          " Seelensteine, die ein Spielstand schon hat, kommen nicht wieder. Am besten beginnst du einen neuen "
                          "Spielstand."};
  // This game keeps them for all its saves together.
  constexpr Line kOldGemsAllSaves{" Soul Gems you already have don't come back.",
                                  " Seelensteine, die du schon hast, kommen nicht wieder."};
  std::string out = kGone.In(german);
  // By the setting: the new run goes by it, not by what the old one began with.
  if (logic::ModeOf(state.values) == Mode::kSoulGems || On(state.values, "run_nuzlocke_gems")) {
    out += (state.game == "SuperChargers" ? kOldGemsAllSaves : kOldGems).In(german);
  }
  return out;
}

const Line& CodeQuestion(Mode mode, bool begun) {
  static constexpr Line kAgain{"You start again with it: the run you have is deleted, for all six games. Saves and figures stay.",
                               "Damit f\xC3\xA4ngst du neu an: Der Durchlauf, den du hast, wird f\xC3\xBCr alle sechs Spiele gel\xC3\xB6scht. "
                               "Spielst\xC3\xA4nde und Figuren bleiben."};
  static constexpr Line kFresh{"You start a new run with it.", "Damit f\xC3\xA4ngst du einen neuen Durchlauf an."};
  static constexpr Line kRules{"Counts from the next level on.", "Gilt ab dem n\xC3\xA4" "chsten Level."};
  if (!IsRun(mode)) return kRules;
  return begun ? kAgain : kFresh;
}

std::string StartText(const PageState& state, bool german) {
  std::vector<std::string> names;
  if (!state.game.empty()) {
    for (const std::string_view name : logic::StartersOf(state.game)) names.emplace_back(name);
  }
  if (names.empty()) names.emplace_back(german ? "den Startern" : texts::T("the starters"));
  constexpr Line kStart{"Soul Gem run: you start with %s. ", "Seelenstein-Durchlauf: Du startest mit %s. "};
  constexpr Line kBoth{"Soul Gems and new levels bring the others.", "Seelensteine und neue Level bringen die anderen."};
  constexpr Line kGemsAlone{"Soul Gems bring the others.", "Seelensteine bringen die anderen."};
  return With(kStart, german, {NameList(names, german)}) + (LevelsBring(state.values) ? kBoth : kGemsAlone).In(german);
}

std::string ShardsWord(uint32_t shards, bool german) {
  return std::to_string(shards) + (german ? " Lichtsplitter" : texts::T(shards == 1 ? " Light Shard" : " Light Shards"));
}

std::string ShardsText(uint32_t shards, bool german) {
  return With({"You have %s.", "Du hast %s."}, german, {ShardsWord(shards, german)});
}

std::string ShardsLeftText(uint32_t shards, bool german) {
  return With({"You have %s left.", "Du hast noch %s."}, german, {ShardsWord(shards, german)});
}

std::string ShardsMissingText(uint32_t missing, bool german) {
  constexpr Line kOne{"Not enough Light Shards: %s more needed.", "Zu wenig Lichtsplitter: Es fehlt noch %s."};
  constexpr Line kMore{"Not enough Light Shards: %s more needed.", "Zu wenig Lichtsplitter: Es fehlen noch %s."};
  return With(missing == 1 ? kOne : kMore, german, {std::to_string(missing)});
}

std::string WareText(std::string_view element, uint32_t price, bool german) {
  return texts::PlainSpaces(With({"%s Skylander. Joins your run for %s.", "Element %s. Kommt f\xC3\xBCr %s mit."}, german,
                                 {std::string(element), ShardsWord(price, german)}));
}

std::string ShopClosedText(uint32_t levels, bool german) {
  if (levels == 1) {
    return german ? "Der Shop \xC3\xB6" "ffnet nach deinem n\xC3\xA4" "chsten neuen Level." : texts::T("The shop opens after your next new level.");
  }
  return With({"The shop opens after %s more new levels.", "Der Shop \xC3\xB6" "ffnet nach %s weiteren neuen Leveln."}, german,
              {std::to_string(levels)});
}

std::string LevelShardsText(uint32_t brought, uint32_t now, bool shop_open, bool german) {
  std::string out = With({"Level finished: %s for you, now you have %s.", "Level geschafft: %s f\xC3\xBCr dich, jetzt hast du %s."}, german,
              {ShardsWord(brought, german), std::to_string(now)});
  if (shop_open) out += " " + std::string(kShopOpenNow.In(german));
  return out;
}

std::string NewStarsText(uint32_t stars, uint32_t brought, uint32_t now, const std::vector<std::string>& back, bool german) {
  if (brought == 0 && back.empty()) return {};
  std::string out = stars == 1 ? german ? "Ein neuer Stern" : texts::T("One new star")
                               : std::to_string(stars) + (german ? " neue Sterne" : texts::T(" new stars"));
  out += brought == 0 ? "." : With({": %s for you, now you have %s.", ": %s f\xC3\xBCr dich, jetzt hast du %s."}, german,
                                  {ShardsWord(brought, german), std::to_string(now)});
  if (!back.empty()) {
    out += With({back.size() == 1 ? " %s is back." : " %s are back.", back.size() == 1 ? " %s ist wieder da." : " %s sind wieder da."},
                german, {NameList(back, german)});
  }
  return out;
}

std::string PackLockedText(const std::string& name, logic::PackWay way, uint32_t levels, bool german) {
  if (way == logic::PackWay::kShop) {
    return With({"%s is still locked: buy it in the shop or finish the story.",
                 "%s ist noch gesperrt: Kauf es im Shop oder schaff die Story."}, german, {name});
  }
  if (way == logic::PackWay::kStory) {
    return With({"%s opens once the story is finished.", "%s \xC3\xB6" "ffnet, wenn die Story geschafft ist."}, german, {name});
  }
  if (levels == 1) {
    return With({"%s opens after your next new level.", "%s \xC3\xB6" "ffnet nach deinem n\xC3\xA4" "chsten neuen Level."},
                german, {name});
  }
  return With({"%s opens after %s more new levels.", "%s \xC3\xB6" "ffnet nach %s weiteren neuen Leveln."}, german,
              {name, std::to_string(levels)});
}

std::string LockedText(std::string_view name, const LockedWays& ways, bool german) {
  const std::string who(name);
  if (ways.gem && ways.random_gem) {
    std::string out = With({"%s is still locked: one of the Soul Gems brings this Skylander.",
                            "%s ist noch gesperrt und steckt in irgendeinem Seelenstein."},
                           german, {who});
    if (ways.shop) out += german ? " Oder schau in den Shop." : texts::T(" Or look in the shop.");
    return out;
  }
  std::vector<std::string> how;
  if (ways.gem && ways.game == "SuperChargers") {  // it has none in its levels
    how.emplace_back(german ? "kauf den Seelenstein in der Akademie" : texts::T("buy the Soul Gem in the Academy"));
  } else if (ways.gem) {
    how.emplace_back(german ? "finde den Seelenstein" : texts::T("find the Soul Gem"));
  }
  if (ways.levels) how.emplace_back(german ? "schaff neue Level" : texts::T("finish new levels"));
  if (ways.shop) how.emplace_back(german ? "schau in den Shop" : texts::T("look in the shop"));
  // The rules can't be changed in a run that goes, so no "turn it on".
  if (how.empty()) {
    how.emplace_back(german ? "mit deinen Regeln kommt hier niemand dazu (Optionen > Spielmodus)"
                            : texts::T("your rules bring nobody here (Options > Game mode)"));
  }
  std::string all;
  for (size_t i = 0; i < how.size(); ++i) {
    if (i > 0) all += i + 1 == how.size() ? (german ? " oder " : texts::T(" or ")) : ", ";
    all += how[i];
  }
  if (german) all[0] = char(all[0] - 'a' + 'A');
  return With({"%s is still locked: %s.", "%s ist noch gesperrt: %s."}, german, {who, all});
}

}  // namespace skylanders::run_way_text
