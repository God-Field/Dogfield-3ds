#include "battle_director.hpp"
#include "decode.hpp"
#include <algorithm>
#include <cstdlib>

namespace gf {

static constexpr float MS_FAST    = 250.0f;
static constexpr float MS_NORMAL  = 500.0f;
static constexpr float MS_SLOW    = 750.0f;
static constexpr float MS_LONG    = 1000.0f;
static constexpr float MS_DISPLAY = 1500.0f;
static constexpr float MS_MESSAGE = 2000.0f;
static constexpr float MS_DEATH   = 2500.0f;

static constexpr int DISCARD_MODEL_ID   = 1;
static constexpr int SACRIFICE_MODEL_ID = 2;

// Fighter methods
bool Fighter::hasCurse(const std::string& c) const {
    return std::find(curses.begin(), curses.end(), c) != curses.end();
}

std::string Fighter::disease(const Rules& rules) const {
    for (const auto& c : curses) {
        if (isVisibleStatusEffect(c, rules)) return c;
    }
    return "";
}

void Fighter::addCurse(const std::string& c, const Rules& rules) {
    if (c.empty()) return;
    if (isVisibleStatusEffect(c, rules)) {
        std::string cur = disease(rules);
        if (!cur.empty()) removeCurse(cur);
    }
    if (!hasCurse(c)) curses.push_back(c);
}

void Fighter::removeCurse(const std::string& c) {
    curses.erase(std::remove(curses.begin(), curses.end(), c), curses.end());
}

void Fighter::addUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog) {
    bool added = false;
    for (const auto& slot : slots) {
        if (slot.used) continue;
        const auto* m = catalog.findById(slot.shownModelId());
        if (m && m->category == "miracles") {
            usedMiracles.push_back(m);
            added = true;
        }
    }
    if (added) {
        std::sort(usedMiracles.begin(), usedMiracles.end(), [](const ItemDefinition* a, const ItemDefinition* b) {
            return a->id < b->id;
        });
    }
}

void Fighter::removeUsedMiracles(const std::vector<ItemSlot>& slots, const ItemCatalog& catalog) {
    for (const auto& slot : slots) {
        if (!slot.used) continue;
        const auto* m = catalog.findById(slot.shownModelId());
        if (!m) continue;
        auto it = std::find(usedMiracles.begin(), usedMiracles.end(), m);
        if (it != usedMiracles.end()) usedMiracles.erase(it);
    }
}

void Fighter::loadFromStatus(const PlayerStatus& ps, const ItemCatalog& catalog, const Rules& rules) {
    curses.clear();
    stats = {ps.hp, ps.mp, ps.cp};
    for (const auto& c : ps.curses) addCurse(c, rules);
    guardian = ps.guardian;
    confusionCount = std::max(0, ps.confusionCount);
    usedMiracles.clear();
    for (const auto& slot : ps.items) {
        if (slot.used) {
            const auto* m = catalog.findById(slot.shownModelId());
            if (m) usedMiracles.push_back(m);
        }
    }
    std::sort(usedMiracles.begin(), usedMiracles.end(), [](const ItemDefinition* a, const ItemDefinition* b) {
        return a->id < b->id;
    });
    dead = ps.dead;
    if (dead) confusionCount = 0;
}

void HandCard::fill(const ItemSlot& slot, const ItemCatalog& catalog) {
    id = slot.id;
    model = slot.modelId > 0 ? catalog.findById(slot.modelId) : nullptr;
    fake = slot.fakeModelId > 0 ? catalog.findById(slot.fakeModelId) : nullptr;
    used = slot.used;
}

void BoardState::clear() {
    badges[0].reset();
    badges[1].reset();
    cards[0].clear();
    cards[1].clear();
    attackPanel.reset();
    defensePanel.reset();
    panelSide[0].reset();
    panelSide[1].reset();
    target.reset();
    guardian.clear();
    flash.reset();
    banner.clear();
    isReversed = false;
}

void BoardState::clearSide(Side s) {
    int idx = (int)s;
    cards[idx].clear();
    if (panelSide[idx] == s) {
        // clear panel on this side
    }
    if (attackSide() == s) attackPanel.reset();
    else defensePanel.reset();
}

// BattleSession
BattleSession::BattleSession(const ItemCatalog& catalog, const Rules& rules, std::string selfUserId, bool isDuel, bool hasTurnLimit)
    : catalog_(catalog), rules_(rules), selfUserId_(std::move(selfUserId)), isDuel_(isDuel)
{
    turnTotalMs_ = hasTurnLimit ? static_cast<float>(rules_.turnSeconds) * 1000.0f : 0.0f;
}

const Fighter* BattleSession::self() const {
    for (const auto& f : fighters_) {
        if (!selfUserId_.empty() && f.userId == selfUserId_) return &f;
    }
    return nullptr;
}

Fighter* BattleSession::findFighter(int id) {
    for (auto& f : fighters_) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

const Fighter* BattleSession::findFighter(int id) const {
    for (const auto& f : fighters_) {
        if (f.id == id) return &f;
    }
    return nullptr;
}

std::vector<const Fighter*> BattleSession::aliveFighters() const {
    std::vector<const Fighter*> out;
    for (const auto& f : fighters_) {
        if (!f.dead) out.push_back(&f);
    }
    return out;
}

std::vector<const Fighter*> BattleSession::enemiesOfSelf() const {
    std::vector<const Fighter*> out;
    const auto* s = self();
    if (!s) return out;
    for (const auto& f : fighters_) {
        if (!f.dead && f.isEnemyOf(*s)) out.push_back(&f);
    }
    return out;
}

bool BattleSession::canAbandon() const {
    const auto* s = self();
    return !isOver_ && s != nullptr && !s->dead;
}

std::optional<std::string> BattleSession::popSound() {
    if (soundQueue_.empty()) return std::nullopt;
    std::string s = std::move(soundQueue_.front());
    soundQueue_.pop_front();
    return s;
}

int BattleSession::addEffect(PlayingEffect eff) {
    eff.key = nextKey_++;
    effects_.push_back(std::move(eff));
    return eff.key;
}

PlayingEffect BattleSession::makeEffect(const std::string& kind, Side side, float ms) const {
    PlayingEffect eff;
    eff.kind = kind;
    eff.side = side;
    eff.durationMs = paced(ms);
    return eff;
}

void BattleSession::showCoins(Side from, Side to, int amount, float ms) {
    PlayingEffect eff = makeEffect("coins", to, ms);
    eff.fromSide = from;
    eff.toSide = to;
    eff.amount = amount;
    addEffect(eff);
}

void BattleSession::removeEffect(int key) {
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [key](const PlayingEffect& e) {
        return e.key == key;
    }), effects_.end());
}

// Cards the player picked are already on the board; the replay shows them again.
void BattleSession::clearOwnPreview(Side side) {
    const auto& badge = board_.badges[(int)side];
    if (self() && badge && badge->fighterId == self()->id) board_.cards[(int)side].clear();
}

void BattleSession::receive(const GameState& gs) {
    if (gs.updateCount < updateCount_) return;
    for (const auto& ps : gs.players) {
        if (auto* f = findFighter(ps.id)) f->isBot = ps.isBot;
    }
    if (gs.updateCount == updateCount_) return;

    if (gs.isOver && isDuel_) {
        for (const auto& ps : gs.players) {
            if (auto* f = findFighter(ps.id)) {
                if (!f->hasRating) {
                    f->rating = ps.rating;
                    f->ratingGain = ps.ratingGain;
                    f->hasRating = true;
                }
            }
        }
    }

    bool isNext = (gs.updateCount == updateCount_ + 1) && !gs.events.empty();
    bool isFirst = (updateCount_ == 0);
    updateCount_ = gs.updateCount;

    if (!isNext) {
        loadImmediate(gs);
        return;
    }

    if (isFirst) {
        fighters_.clear();
        for (const auto& ps : gs.players) {
            bool isJoining = false;
            for (const auto& ev : gs.events) {
                if (ev.action == "join" && ev.raw.contains("player")) {
                    auto jp = decodePlayerStatus(ev.raw["player"]);
                    if (jp.id == ps.id) { isJoining = true; break; }
                }
            }
            if (isJoining) continue;
            Fighter f;
            f.id = ps.id;
            f.userId = ps.userId;
            f.name = ps.name;
            f.alias = (!selfUserId_.empty() && ps.userId != selfUserId_) ? ps.alias : "";
            f.team = ps.team;
            f.isBot = ps.isBot;
            f.stats = {rules_.startingHp, rules_.startingMp, rules_.startingCp};
            fighters_.push_back(std::move(f));
        }
    }

    enqueueSnapshot(gs);
}

void BattleSession::loadImmediate(const GameState& gs) {
    steps_.clear();
    pendingSnapshots_.clear();
    effects_.clear();
    isPlaying_ = false;
    turnTimerActive_ = false;
    turnKickReady_ = false;
    stopCommand();

    doomLimit_ = gs.tiebreakGF;
    doomCount_ = gs.gf;
    hasStarted_ = true;
    isOver_ = gs.isOver;

    fighters_.clear();
    for (const auto& ps : gs.players) {
        Fighter f;
        f.id = ps.id;
        f.userId = ps.userId;
        f.name = ps.name;
        f.alias = (!selfUserId_.empty() && ps.userId != selfUserId_) ? ps.alias : "";
        f.team = ps.team;
        f.isBot = ps.isBot;
        f.loadFromStatus(ps, catalog_, rules_);
        if (gs.isOver && isDuel_) {
            f.rating = ps.rating;
            f.ratingGain = ps.ratingGain;
            f.hasRating = true;
        }
        fighters_.push_back(std::move(f));
    }

    if (const auto* s = self()) {
        for (const auto& ps : gs.players) {
            if (ps.id == s->id) {
                hand_.clear();
                for (const auto& slot : ps.items) {
                    HandCard hc;
                    hc.key = nextKey_++;
                    hc.fill(slot, catalog_);
                    if (slot.modelId > 0) hc.cover = CardCover::None;
                    hand_.push_back(hc);
                }
                arrangeHand();
                break;
            }
        }
        bool hasFog = s->hasCurse("fog") && !s->dead;
        fogCover_ = hasFog ? CoverState::On : CoverState::Off;
        for (auto& f : fighters_) {
            if (f.isEnemyOf(*s) && hasFog) f.fog = FogState::Closed;
        }
    }

    darknessCover_ = isLastJudgment() ? CoverState::On : CoverState::Off;
    board_.clear();

    if (gs.isOver) {
        board_.isOver = true;
        auto alive = aliveFighters();
        if (!alive.empty()) {
            int winTeam = alive[0]->team;
            for (const auto& f : fighters_) {
                if ((winTeam == 0 && f.id == alive[0]->id) || (winTeam != 0 && f.team == winTeam)) {
                    board_.winnerIds.push_back(f.id);
                }
            }
        }
        return;
    }

    if (gs.attackTurnPlayerId > 0) {
        Side atkSide = board_.attackSide();
        board_.badges[(int)atkSide] = BoardBadge{gs.attackTurnPlayerId, CardCover::None};
    }

    if (gs.attack.has_value()) {
        const auto& cmd = *gs.attack;
        board_.clear();
        board_.isReversed = cmd.reversed;
        Side atkSide = board_.attackSide();
        board_.badges[(int)atkSide] = BoardBadge{cmd.playerId, CardCover::None};
        board_.guardian = cmd.guardian;
        if (!cmd.guardian.empty()) {
            board_.cards[(int)atkSide].push_back(BoardCard{nextKey_++, nullptr});
            if (cmd.itemModelIds.size() == 1) board_.cards[(int)atkSide].push_back(BoardCard{nextKey_++, nullptr});
        }
        std::vector<const ItemDefinition*> models;
        for (int mid : cmd.itemModelIds) {
            const auto* m = catalog_.findById(mid);
            if (!m) continue;
            models.push_back(m);
            BoardCard bc;
            bc.key = nextKey_++;
            bc.model = m;
            bc.damage = cmd.attack;
            bc.hitRate = cmd.hitRate;
            bc.mpBoost = cmd.mp;
            bc.cpTaken = cmd.cp;
            bc.animT = 1.0f;
            board_.cards[(int)atkSide].push_back(bc);
        }
        board_.attackPanel = makeAttackPanel(models, false, cmd.attack, cmd.hitRate);
        if (cmd.targetPlayerId > 0) {
            Side tgtSide = board_.targetSide();
            if (cmd.targetPlayerId == cmd.playerId) {
                board_.target = atkSide;
            } else {
                board_.badges[(int)tgtSide] = BoardBadge{cmd.targetPlayerId, CardCover::None};
                board_.target = tgtSide;
            }
            if (cmd.buyingItemModelId > 0) {
                board_.cards[(int)tgtSide].push_back(BoardCard{nextKey_++, nullptr});
                BoardCard bc;
                bc.key = nextKey_++;
                bc.model = catalog_.findById(cmd.buyingItemModelId);
                bc.animT = 1.0f;
                board_.cards[(int)tgtSide].push_back(bc);
            }
        }
    }

    startTurn();
}

void BattleSession::enqueueSnapshot(const GameState& gs) {
    pendingSnapshots_.push_back(gs);
    if (!isPlaying_) {
        stopCommand();
        turnTimerActive_ = false;
        isPlaying_ = true;
        GameState next = std::move(pendingSnapshots_.front());
        pendingSnapshots_.pop_front();
        for (const auto& ev : next.events) enqueueEvent(ev);
        steps_.push_back({0.0f, [this, isOver = next.isOver, gsCopy = next]() {
            if (pendingSnapshots_.empty()) {
                isPlaying_ = false;
                if (!isOver) startTurn();
            } else {
                GameState n2 = std::move(pendingSnapshots_.front());
                pendingSnapshots_.pop_front();
                for (const auto& ev : n2.events) enqueueEvent(ev);
                steps_.push_back({0.0f, [this, isOver2 = n2.isOver]() {
                    isPlaying_ = false;
                    if (!isOver2) startTurn();
                }});
            }
        }});
    }
}

void BattleSession::enqueueEvent(const BattleEvent& ev) {
    const std::string& act = ev.action;

    if (act == "startGame") {
        steps_.push_back({MS_NORMAL, [this, ev]() {
            pushSound("start-game");
            doomCount_ = 0;
            board_.banner = "opening";
            if (self()) {
                hand_.clear();
                int count = rules_.initialItems;
                if (ev.raw.contains("itemCount") && ev.raw["itemCount"].is_number_integer()) {
                    count = ev.raw["itemCount"].get<int>();
                }
                for (int i = 0; i < count; ++i) {
                    HandCard hc;
                    hc.key = nextKey_++;
                    hc.cover = CardCover::Closed;
                    hand_.push_back(hc);
                }
            }
            hasStarted_ = true;
        }});
        steps_.push_back({MS_DISPLAY, []() {}});
    } else if (act == "gift") {
        steps_.push_back({0.0f, [this, ev]() {
            const auto* s = self();
            int pid = ev.playerId == 0 ? (board_.affectedSide() == board_.attackSide() ? board_.badges[(int)board_.attackSide()]->fighterId : board_.badges[(int)board_.targetSide()]->fighterId) : ev.playerId;
            if (!s || pid != s->id || !ev.item.has_value()) return;
            for (auto& hc : hand_) {
                if (!hc.model) {
                    hc.fill(*ev.item, catalog_);
                    hc.cover = CardCover::Opening;
                    pushSound("gift");
                    break;
                }
            }
        }});
        steps_.push_back({MS_FAST, [this]() {
            bool hasEmpty = false;
            for (auto& hc : hand_) {
                if (hc.cover == CardCover::Opening) hc.cover = CardCover::None;
                if (!hc.model) hasEmpty = true;
            }
            if (!hasEmpty) arrangeHand();
        }});
    } else if (act == "advanceGF") {
        steps_.push_back({MS_NORMAL, [this, ev]() {
            board_.clear();
            doomCount_++;
            if (doomLimit_.has_value() && doomCount_ == *doomLimit_) {
                pushSound("tiebreak");
                board_.banner = "apocalypse";
                darknessCover_ = CoverState::On;
            }
        }});
        steps_.push_back({MS_NORMAL, [this, ev]() {
            if (board_.banner == "apocalypse") board_.clear();
            Side atkSide = board_.attackSide();
            board_.badges[(int)atkSide] = BoardBadge{ev.playerId, CardCover::None};
            if (auto* f = findFighter(ev.playerId)) {
                if (f->confusionCount > 0) {
                    pushSound("confusion");
                    PlayingEffect eff;
                    eff.kind = "confusion";
                    eff.durationMs = paced(4 * MS_FAST);
                    addEffect(eff);
                } else {
                    if (!self() || f->id != self()->id) pushSound("turn-player");
                }
            }
        }});
    } else if (act == "useAttackItems") {
        if (ev.items.empty()) {
            steps_.push_back({MS_NORMAL, [this]() {
                pushSound("use-no-items");
                board_.attackPanel = makeAttackPanel({});
                auto atkBadge = board_.badges[(int)board_.attackSide()];
                if (atkBadge) {
                    if (auto* f = findFighter(atkBadge->fighterId)) {
                        if (self() && f->id == self()->id && f->confusionCount > 0) {
                            HandCard hc;
                            hc.key = nextKey_++;
                            hand_.push_back(hc);
                        }
                        if (f->confusionCount > 0) f->confusionCount--;
                    }
                }
            }});
        } else {
            for (size_t i = 0; i < ev.items.size(); ++i) {
                ItemSlot slot = ev.items[i];
                steps_.push_back({MS_NORMAL, [this, slot, i, evItems = ev.items]() {
                    size_t total = evItems.size();
                    pushSound("select-item");
                    const auto* m = catalog_.findById(slot.shownModelId());
                    Side atkSide = board_.attackSide();
                    if (i == 0) clearOwnPreview(atkSide);
                    BoardCard bc;
                    bc.key = nextKey_++;
                    bc.model = m;
                    bc.disguised = slot.isDisguised();
                    board_.cards[(int)atkSide].push_back(bc);
                    std::vector<const ItemDefinition*> models;
                    for (const auto& c : board_.cards[(int)atkSide]) {
                        if (c.model) models.push_back(c.model);
                    }
                    board_.attackPanel = makeAttackPanel(models);
                    if (i + 1 == total) {
                        auto atkBadge = board_.badges[(int)atkSide];
                        if (atkBadge) {
                            if (auto* f = findFighter(atkBadge->fighterId)) {
                                int mpCost = calculateMpCost(models);
                                changeMp(f->stats.hp, f->stats.mp, -mpCost, rules_);
                                if (models[0]->ability == "atkBy2xMP") {
                                    int atkVal = rules_.mpAttackMultiplier * f->stats.mp;
                                    f->stats.mp = 0;
                                    board_.attackPanel = makeAttackPanel(models, false, atkVal);
                                    pushSound("atk-by-2x-mp");
                                }
                                if (f->confusionCount > 0) f->confusionCount--;
                                if (self() && f->id == self()->id) {
                                    for (const auto& evSlot : evItems) {
                                        for (auto& hc : hand_) {
                                            if ((evSlot.id > 0 && hc.id == evSlot.id) ||
                                                (evSlot.id == 0 && hc.model && hc.model->id == evSlot.modelId)) {
                                                hc.isChosen = true;
                                                break;
                                            }
                                        }
                                    }
                                    settleHand(evItems[0].id);
                                    arrangeHand();
                                }
                            }
                        }
                    }
                }});
            }
        }
    } else if (act == "useDefenseItems") {
        if (ev.items.empty()) {
            steps_.push_back({MS_NORMAL, [this]() {
                pushSound("use-no-items");
                if (board_.attackPanel.has_value()) {
                    board_.defensePanel = makeDefensePanel({}, *board_.attackPanel);
                }
            }});
        } else {
            for (size_t i = 0; i < ev.items.size(); ++i) {
                steps_.push_back({MS_NORMAL, [this, slot = ev.items[i], i]() {
                    pushSound("select-item");
                    const auto* m = catalog_.findById(slot.shownModelId());
                    Side defSide = board_.affectedSide();
                    if (i == 0) clearOwnPreview(defSide);
                    BoardCard bc;
                    bc.key = nextKey_++;
                    bc.model = m;
                    bc.disguised = slot.isDisguised();
                    board_.cards[(int)defSide].push_back(bc);
                    if (m && m->ability == "filterAtkElement" && board_.attackPanel.has_value()) {
                        board_.attackPanel->isFiltered = true;
                    } else if (board_.attackPanel.has_value()) {
                        std::vector<const ItemDefinition*> defs;
                        for (const auto& c : board_.cards[(int)defSide]) {
                            if (c.model && c.model->ability != "filterAtkElement") defs.push_back(c.model);
                        }
                        board_.defensePanel = makeDefensePanel(defs, *board_.attackPanel);
                    }
                }});
            }
            steps_.push_back({0.0f, [this, ev]() {
                std::vector<const ItemDefinition*> models;
                for (const auto& slot : ev.items) {
                    if (const auto* m = catalog_.findById(slot.shownModelId())) models.push_back(m);
                }
                auto badge = board_.badges[(int)board_.affectedSide()];
                if (badge) {
                    if (auto* f = findFighter(badge->fighterId)) {
                        changeMp(f->stats.hp, f->stats.mp, -calculateMpCost(models), rules_);
                        f->addUsedMiracles(ev.items, catalog_);
                    }
                }
            }});
        }
    } else if (act == "setTargetPlayer") {
        steps_.push_back({MS_NORMAL, [this, ev]() {
            Side atkSide = board_.attackSide();
            Side tgtSide = board_.targetSide();
            int atkId = board_.badges[(int)atkSide] ? board_.badges[(int)atkSide]->fighterId : 0;
            int pid = ev.playerId == 0 ? atkId : ev.playerId;
            if (pid == atkId) {
                board_.target = atkSide;
            } else {
                board_.badges[(int)tgtSide] = BoardBadge{pid, CardCover::None};
                board_.target = tgtSide;
            }
            if (!self() || pid != self()->id) pushSound("target-player");
        }});
    } else if (act == "hit" || act == "miss") {
        steps_.push_back({MS_FAST + MS_SLOW, [this, act, ev]() {
            Side tgtSide = board_.targetSide();
            if (ev.playerId > 0) {
                Side atkSide = board_.attackSide();
                int atkId = board_.badges[(int)atkSide] ? board_.badges[(int)atkSide]->fighterId : 0;
                if (ev.playerId == atkId) board_.target = atkSide;
                else {
                    board_.badges[(int)tgtSide] = BoardBadge{ev.playerId, CardCover::None};
                    board_.target = tgtSide;
                }
            }
            pushSound(act == "hit" ? "hit" : "miss");
            PlayingEffect eff;
            eff.kind = "outcome";
            eff.text = act;
            eff.durationMs = paced(MS_FAST + MS_SLOW);
            addEffect(eff);
        }});
    } else if (act == "pray" || act == "block" || act == "safe" || act == "bounce" || act == "reflect" || act == "canNotBuy") {
        steps_.push_back({MS_NORMAL + MS_FAST, [this, act, ev]() {
            std::string word = act;
            if (act == "canNotBuy") word = "poor";
            pushSound(word == "poor" ? "poor" : word);
            PlayingEffect eff;
            eff.kind = "word";
            eff.text = word;
            eff.side = (act == "pray") ? Side::Left : board_.affectedSide();
            eff.durationMs = paced(MS_FAST + MS_SLOW);
            addEffect(eff);
            if (act == "bounce" || act == "reflect") {
                board_.isReversed = !board_.isReversed;
                board_.target.reset();
                board_.guardian.clear();
                board_.flash.reset();
            }
        }});
    } else if (act == "dealDamage" || act == "dealDarkDamage") {
        steps_.push_back({MS_LONG, [this, act, ev]() {
            bool isDark = (act == "dealDarkDamage");
            pushSound(isDark ? "deal-dark-damage" : "deal-damage");
            Side s = board_.affectedSide();
            int pid = ev.playerId > 0 ? ev.playerId : (board_.badges[(int)s] ? board_.badges[(int)s]->fighterId : 0);
            int dmg = ev.damage;
            if (auto* f = findFighter(pid)) {
                if (isDark) dmg = f->stats.hp;
                f->stats.hp = changeHp(f->stats.hp, -dmg, rules_);
            }
            PlayingEffect eff;
            eff.kind = "damage";
            eff.amount = dmg;
            eff.isDark = isDark;
            eff.side = s;
            eff.durationMs = paced(isDark ? 1750.0f : 1000.0f);
            addEffect(eff);
        }});
    } else if (act == "boostHP" || act == "boostMP" || act == "boostCP") {
        steps_.push_back({MS_LONG, [this, act, ev]() {
            std::string stat = act == "boostHP" ? "hp" : (act == "boostMP" ? "mp" : "cp");
            int val = act == "boostHP" ? ev.hp : (act == "boostMP" ? ev.mp : ev.cp);
            pushSound("boost-" + stat);
            Side s = board_.affectedSide();
            int pid = ev.playerId > 0 ? ev.playerId : (board_.badges[(int)s] ? board_.badges[(int)s]->fighterId : 0);
            if (auto* f = findFighter(pid)) {
                if (stat == "hp") f->stats.hp = changeHp(f->stats.hp, val, rules_);
                else if (stat == "mp") changeMp(f->stats.hp, f->stats.mp, val, rules_);
                else changeCp(f->stats.hp, f->stats.mp, f->stats.cp, val, rules_);
            }
            PlayingEffect eff;
            eff.kind = "stat";
            eff.text = stat;
            eff.amount = val;
            eff.side = s;
            eff.durationMs = paced(MS_LONG);
            addEffect(eff);
        }});
    } else if (act == "setHPOfEverybody") {
        steps_.push_back({0.0f, [this, ev]() {
            for (auto& f : fighters_) if (!f.dead) f.stats.hp = ev.hp;
        }});
    } else if (act == "boostCPOfEverybody") {
        steps_.push_back({MS_LONG, [this, ev]() {
            pushSound("boost-cp");
            for (auto& f : fighters_) if (!f.dead) changeCp(f.stats.hp, f.stats.mp, f.stats.cp, ev.cp, rules_);
        }});
    } else if (act == "collectCPOfEverybody") {
        steps_.push_back({0.0f, [this, ev]() {
            int sum = 0;
            for (auto& f : fighters_) if (!f.dead) { sum += f.stats.cp; f.stats.cp = 0; }
            if (auto* f = findFighter(ev.playerId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, sum, rules_);
        }});
    } else if (act == "takeCP") {
        steps_.push_back({MS_LONG, [this, ev]() {
            pushSound("move-cp");
            auto tgtB = board_.badges[(int)board_.targetSide()];
            auto atkB = board_.badges[(int)board_.attackSide()];
            if (tgtB) if (auto* f = findFighter(tgtB->fighterId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, -ev.cp, rules_);
            if (atkB) if (auto* f = findFighter(atkB->fighterId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, ev.cp, rules_);
            showCoins(board_.targetSide(), board_.attackSide(), ev.cp, MS_LONG);
        }});
    } else if (act == "exchange") {
        steps_.push_back({MS_DISPLAY, [this, ev]() {
            pushSound("exchange");
            auto atkB = board_.badges[(int)board_.attackSide()];
            if (atkB) {
                if (auto* f = findFighter(atkB->fighterId)) {
                    PlayingEffect eff = makeEffect("exchange", board_.attackSide(), MS_DISPLAY);
                    eff.team = f->team;
                    eff.before = f->stats;
                    f->stats = {ev.hp, ev.mp, ev.cp};
                    eff.after = f->stats;
                    addEffect(eff);
                }
            }
        }});
    } else if (act == "addCurse") {
        steps_.push_back({MS_NORMAL + MS_LONG, [this, ev]() {
            pushSound("add-curse");
            Side s = board_.affectedSide();
            int pid = board_.badges[(int)s] ? board_.badges[(int)s]->fighterId : 0;
            if (auto* f = findFighter(pid)) {
                f->addCurse(ev.curse, rules_);
                if (ev.curse == "fog" && self() && f->id == self()->id && !f->dead) {
                    fogCover_ = CoverState::On;
                    for (auto& other : fighters_) {
                        if (other.isEnemyOf(*f)) other.fog = FogState::Closed;
                    }
                }
            }
            PlayingEffect eff;
            eff.kind = "curse";
            eff.curse = ev.curse;
            eff.side = s;
            eff.durationMs = paced(MS_NORMAL + MS_LONG);
            addEffect(eff);
        }});
    } else if (act == "setCurseOfEverybody") {
        steps_.push_back({0.0f, [this, ev]() {
            for (auto& f : fighters_) {
                if (!f.dead) f.addCurse(ev.curse, rules_);
            }
            if (ev.curse == "fog" && self() && !self()->dead) {
                fogCover_ = CoverState::On;
                for (auto& other : fighters_) {
                    if (other.isEnemyOf(*self())) other.fog = FogState::Closed;
                }
            }
        }});
    } else if (act == "removeCurses") {
        steps_.push_back({MS_DISPLAY, [this, ev]() {
            pushSound("remove-curses");
            Side s = board_.affectedSide();
            int pid = board_.badges[(int)s] ? board_.badges[(int)s]->fighterId : 0;
            if (auto* f = findFighter(pid)) {
                for (const auto& c : ev.curses) f->removeCurse(c);
                if (self() && f->id == self()->id) {
                    if (std::find(ev.curses.begin(), ev.curses.end(), "fog") != ev.curses.end()) {
                        fogCover_ = CoverState::Off;
                        for (auto& other : fighters_) other.fog = FogState::Clear;
                    }
                    if (std::find(ev.curses.begin(), ev.curses.end(), "dream") != ev.curses.end()) {
                        for (auto& hc : hand_) hc.fake = nullptr;
                    }
                }
            }
            PlayingEffect eff = makeEffect("curses-removed", s, MS_DISPLAY);
            eff.curses = ev.curses;
            addEffect(eff);
        }});
    } else if (act == "disease" || act == "upgradeDisease") {
        steps_.push_back({MS_SLOW, [this, act, ev]() {
            pushSound(act == "disease" ? "disease" : "upgrade-disease");
            int pid = ev.playerId > 0 ? ev.playerId : (board_.badges[(int)board_.affectedSide()] ? board_.badges[(int)board_.affectedSide()]->fighterId : 0);
            if (auto* f = findFighter(pid)) {
                if (act == "upgradeDisease" && !ev.curse.empty()) f->addCurse(ev.curse, rules_);
                PlayingEffect eff = makeEffect("disease", board_.affectedSide(), MS_SLOW);
                eff.curse = f->disease(rules_);
                if (!eff.curse.empty()) addEffect(eff);
            }
        }});
    } else if (act == "setGuardian" || act == "removeGuardian" || act == "setGuardianOfEverybody") {
        steps_.push_back({MS_LONG, [this, act, ev]() {
            if (act == "setGuardian") {
                pushSound("set-guardian");
                Side s = board_.affectedSide();
                int pid = board_.badges[(int)s] ? board_.badges[(int)s]->fighterId : 0;
                if (auto* f = findFighter(pid)) f->guardian = ev.guardian;
                PlayingEffect eff = makeEffect("guardian", s, MS_LONG);
                eff.guardian = ev.guardian;
                eff.move = "arrives";
                addEffect(eff);
            } else if (act == "removeGuardian") {
                pushSound("remove-guardian");
                int pid = ev.playerId > 0 ? ev.playerId : (board_.badges[(int)board_.affectedSide()] ? board_.badges[(int)board_.affectedSide()]->fighterId : 0);
                if (auto* f = findFighter(pid)) {
                    PlayingEffect eff = makeEffect("guardian", board_.affectedSide(), MS_LONG);
                    eff.guardian = f->guardian;
                    eff.move = "leaves";
                    if (!eff.guardian.empty()) addEffect(eff);
                    f->guardian.clear();
                }
            } else {
                size_t idx = 0;
                for (auto& f : fighters_) {
                    if (!f.dead && idx < ev.guardians.size()) f.guardian = ev.guardians[idx++];
                }
            }
        }});
    } else if (act == "die") {
        steps_.push_back({MS_DEATH, [this, ev]() {
            pushSound("die");
            Side s = board_.affectedSide();
            int pid = ev.playerId > 0 ? ev.playerId : (board_.badges[(int)s] ? board_.badges[(int)s]->fighterId : 0);
            if (auto* f = findFighter(pid)) {
                f->dead = true;
                f->confusionCount = 0;
                if (self() && f->id == self()->id) {
                    fogCover_ = CoverState::Off;
                    for (auto& other : fighters_) other.fog = FogState::Clear;
                }
            }
            PlayingEffect eff;
            eff.kind = "death";
            eff.side = s;
            eff.durationMs = paced(MS_DEATH);
            addEffect(eff);
        }});
    } else if (act == "endGame") {
        steps_.push_back({MS_NORMAL, [this]() {
            board_.clear();
            fogCover_ = CoverState::Off;
            for (auto& f : fighters_) {
                f.confusionCount = 0;
                f.fog = FogState::Clear;
            }
            auto alive = aliveFighters();
            pushSound(alive.empty() ? "draw-game" : "win-game");
            isOver_ = true;
            board_.isOver = true;
            if (!alive.empty()) {
                int winTeam = alive[0]->team;
                for (const auto& f : fighters_) {
                    if ((winTeam == 0 && f.id == alive[0]->id) || (winTeam != 0 && f.team == winTeam)) {
                        board_.winnerIds.push_back(f.id);
                    }
                }
            }
            stopCommand();
        }});
    } else if (act == "discard" || act == "sacrifice") {
        steps_.push_back({MS_NORMAL, [this, act]() {
            pushSound(act == "sacrifice" ? "sacrifice" : "remove-items");
            Side atkSide = board_.attackSide();
            if (board_.cards[(int)atkSide].size() > 1) {
                board_.cards[(int)atkSide].resize(1);
            }
        }});
    } else if (act == "buy" || act == "setBought" || act == "sell" || act == "addItem" || act == "removeItems" || act == "removeUsedMiracles" || act == "replaceItems" || act == "removeSomething" || act == "phenomenon" || act == "attackByGuardian" || act == "attackDyingly" || act == "useDevilItem" || act == "revive" || act == "attractDanger" || act == "nextAttack" || act == "syncPlayer" || act == "join" || act == "leave") {
        steps_.push_back({MS_NORMAL, [this, act, ev]() {
            if (act == "buy" && ev.item.has_value()) {
                pushSound("show-removed-item");
                Side s = board_.affectedSide();
                board_.clearSide(s);
                board_.cards[(int)s].push_back(BoardCard{nextKey_++, nullptr});
                board_.cards[(int)s].push_back(BoardCard{nextKey_++, catalog_.findById(ev.item->shownModelId())});
            } else if (act == "setBought") {
                pushSound("buy");
                board_.guardian.clear();
                board_.cards[(int)board_.attackSide()].clear();
                if (ev.bought && ev.item.has_value()) {
                    const auto* m = catalog_.findById(ev.item->shownModelId());
                    int price = m ? m->price : 0;
                    auto atkB = board_.badges[(int)board_.attackSide()];
                    auto tgtB = board_.badges[(int)board_.affectedSide()];
                    if (atkB) if (auto* f = findFighter(atkB->fighterId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, -price, rules_);
                    if (tgtB) if (auto* f = findFighter(tgtB->fighterId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, price, rules_);
                    showCoins(board_.attackSide(), board_.affectedSide(), price, MS_NORMAL);
                }
            } else if (act == "sell" && ev.item.has_value()) {
                pushSound("move-cp");
                const auto* m = catalog_.findById(ev.item->shownModelId());
                int price = m ? m->price : 0;
                auto atkB = board_.badges[(int)board_.attackSide()];
                auto tgtB = board_.badges[(int)board_.affectedSide()];
                if (tgtB) if (auto* f = findFighter(tgtB->fighterId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, -price, rules_);
                if (atkB) if (auto* f = findFighter(atkB->fighterId)) changeCp(f->stats.hp, f->stats.mp, f->stats.cp, price, rules_);
                showCoins(board_.affectedSide(), board_.attackSide(), price, MS_NORMAL);
            } else if (act == "addItem" && ev.item.has_value()) {
                pushSound("add-item");
                board_.guardian.clear();
                board_.cards[(int)board_.attackSide()].clear();
                auto atkB = board_.badges[(int)board_.attackSide()];
                if (atkB && self() && atkB->fighterId == self()->id) {
                    HandCard hc;
                    hc.key = nextKey_++;
                    hc.fill(*ev.item, catalog_);
                    hc.cover = CardCover::None;
                    hand_.push_back(hc);
                    arrangeHand();
                }
            } else if (act == "removeItems" || act == "removeUsedMiracles" || act == "removeSomething") {
                pushSound("remove-items");
                Side s = board_.affectedSide();
                board_.clearSide(s);
                if (auto tgtB = board_.badges[(int)s]) {
                    if (auto* f = findFighter(tgtB->fighterId)) {
                        if (act == "removeUsedMiracles") f->removeUsedMiracles(ev.items, catalog_);
                        if (self() && f->id == self()->id) {
                            for (const auto& sl : ev.items) {
                                hand_.erase(std::remove_if(hand_.begin(), hand_.end(), [&](const HandCard& hc) {
                                    return hc.id == sl.id;
                                }), hand_.end());
                            }
                            arrangeHand(true);
                        }
                    }
                }
            } else if (act == "phenomenon") {
                pushSound("phenomenon");
                board_.cards[(int)board_.attackSide()].push_back(BoardCard{nextKey_++, catalog_.findById(ev.itemModelId)});
            } else if (act == "attackByGuardian" && ev.attack.has_value()) {
                pushSound("attack-by-guardian");
                board_.clear();
                Side atkSide = board_.attackSide();
                board_.badges[(int)atkSide] = BoardBadge{ev.attack->playerId, CardCover::None};
                board_.guardian = ev.attack->guardian;
                std::vector<const ItemDefinition*> models;
                for (int mid : ev.attack->itemModelIds) {
                    const auto* m = catalog_.findById(mid);
                    if (m) {
                        models.push_back(m);
                        board_.cards[(int)atkSide].push_back(BoardCard{nextKey_++, m});
                    }
                }
                board_.attackPanel = makeAttackPanel(models, false, ev.attack->attack, ev.attack->hitRate);
            } else if (act == "attackDyingly" && ev.attack.has_value() && ev.item.has_value()) {
                pushSound("attack-dyingly");
                board_.clear();
                Side atkSide = board_.attackSide();
                board_.badges[(int)atkSide] = BoardBadge{ev.attack->playerId, CardCover::None};
                const auto* m = catalog_.findById(ev.item->shownModelId());
                if (m) {
                    board_.cards[(int)atkSide].push_back(BoardCard{nextKey_++, m});
                    board_.attackPanel = makeAttackPanel({m}, false, ev.attack->attack, ev.attack->hitRate);
                }
            } else if (act == "useDevilItem" && ev.item.has_value()) {
                pushSound("devil-to-deal-damage-1");
                board_.clear();
                board_.badges[(int)Side::Right] = BoardBadge{ev.playerId, CardCover::None};
                board_.cards[(int)Side::Right].push_back(BoardCard{nextKey_++, catalog_.findById(ev.item->shownModelId())});
            } else if (act == "revive" && ev.item.has_value()) {
                pushSound("revive");
                Side s = board_.affectedSide();
                board_.clearSide(s);
                board_.cards[(int)s].push_back(BoardCard{nextKey_++, catalog_.findById(ev.item->shownModelId())});
            } else if (act == "attractDanger" && ev.item.has_value()) {
                pushSound("attract-danger");
                Side s = board_.affectedSide();
                board_.cards[(int)s].push_back(BoardCard{nextKey_++, catalog_.findById(ev.item->shownModelId())});
            } else if (act == "replaceItems" && self() && ev.playerId == self()->id) {
                pushSound("redraw");
                addEffect(makeEffect("redraw", board_.affectedSide(), MS_NORMAL));
                size_t idx = 0;
                for (auto& hc : hand_) {
                    if (hc.model && idx < ev.items.size()) {
                        hc.fill(ev.items[idx++], catalog_);
                    }
                }
                arrangeHand();
            } else if (act == "leave") {
                fighters_.erase(std::remove_if(fighters_.begin(), fighters_.end(), [pid = ev.playerId](const Fighter& f) {
                    return f.id == pid;
                }), fighters_.end());
            } else if (act == "syncPlayer" && ev.raw.contains("player")) {
                auto ps = decodePlayerStatus(ev.raw["player"]);
                if (auto* f = findFighter(ps.id)) {
                    f->loadFromStatus(ps, catalog_, rules_);
                }
            }
        }});
    }
}

void BattleSession::update(float dtMs) {
    // Animate board cards
    for (int s = 0; s < 2; ++s) {
        for (auto& bc : board_.cards[s]) {
            if (bc.animT < 1.0f) {
                bc.animT = std::min(1.0f, bc.animT + dtMs / paced(MS_FAST));
            }
        }
    }

    // Update effects
    for (auto& eff : effects_) eff.elapsedMs += dtMs;
    effects_.erase(std::remove_if(effects_.begin(), effects_.end(), [](const PlayingEffect& e) {
        return e.elapsedMs >= e.durationMs;
    }), effects_.end());

    // Process event steps
    if (isPlaying_) {
        if (stepTimerMs_ > 0.0f) {
            stepTimerMs_ -= dtMs;
        }
        while (stepTimerMs_ <= 0.0f && !steps_.empty()) {
            Step step = std::move(steps_.front());
            steps_.pop_front();
            if (step.action) step.action();
            if (step.waitMs > 0.0f) {
                stepTimerMs_ = paced(step.waitMs);
                break;
            }
        }
    }

    // Update turn timer
    if (turnTimerActive_ && !isOver_) {
        const bool wasAlarming = isTurnAlarming();
        turnRemainingMs_ -= dtMs;
        if (isOwnTurn() && isTurnAlarming() && !wasAlarming) pushSound("time-gauge-alarm");
        if (turnRemainingMs_ <= 0.0f) {
            turnRemainingMs_ = 0.0f;
            turnKickReady_ = true;
        }
    }
}

void BattleSession::startTurn() {
    if (isOver_) return;
    Side atkSide = board_.attackSide();
    Side tgtSide = board_.targetSide();
    auto atkBadge = board_.badges[(int)atkSide];
    auto tgtBadge = board_.badges[(int)tgtSide];
    bool isOffer = !board_.cards[(int)tgtSide].empty();
    bool isDefense = tgtBadge.has_value() && !isOffer;
    int activeId = isDefense ? tgtBadge->fighterId : (atkBadge ? atkBadge->fighterId : 0);

    const auto* s = self();
    turnRemainingMs_ = turnTotalMs_;
    turnTimerActive_ = turnTotalMs_ > 0.0f;
    turnKickReady_ = false;

    if (!s || activeId != s->id) {
        stopCommand();
        return;
    }

    pushSound("start-turn");
    if (tgtBadge.has_value() && isOffer) {
        board_.guardian.clear();
        board_.cards[(int)atkSide].clear();
        startCommand(CommandPhase::Purchase);
    } else {
        startCommand(isDefense ? CommandPhase::Defense : CommandPhase::Attack);
    }
}

void BattleSession::startCommand(CommandPhase phase) {
    command_.chosenIndices.clear();
    command_.aimPlayerId = 0;
    command_.exchange.reset();
    command_.alertKey.clear();
    command_.incoming = (phase == CommandPhase::Defense) ? board_.attackPanel : std::nullopt;
    command_.phase = phase;

    for (auto& hc : hand_) {
        hc.isChosen = false;
        hc.chosenOrder = 0;
    }

    if (phase == CommandPhase::Attack) {
        HandCard tc;
        tc.key = 0;
        tc.id = 0;
        tc.model = catalog_.findById(isLastJudgment() ? SACRIFICE_MODEL_ID : DISCARD_MODEL_ID);
        tc.cover = CardCover::None;
        tradeCard_ = tc;
    } else {
        tradeCard_.reset();
    }

    if (phase != CommandPhase::Purchase) {
        updateCommandPanels();
    }
}

void BattleSession::stopCommand() {
    for (auto& hc : hand_) {
        hc.isChosen = false;
        hc.chosenOrder = 0;
    }
    if (tradeCard_) {
        tradeCard_->isChosen = false;
        tradeCard_->chosenOrder = 0;
    }
    command_.chosenIndices.clear();
    command_.aimPlayerId = 0;
    command_.exchange.reset();
    command_.phase = CommandPhase::None;
    tradeCard_.reset();
}

bool BattleSession::canChooseHandCard(int handIndex) const {
    if (command_.phase != CommandPhase::Attack && command_.phase != CommandPhase::Defense) return false;
    const HandCard* hc = (handIndex == -1)
        ? (tradeCard_ ? &(*tradeCard_) : nullptr)
        : (handIndex >= 0 && handIndex < (int)hand_.size() ? &hand_[handIndex] : nullptr);
    if (!hc || !hc->model) return false;
    if (hc->isChosen) return true;

    std::vector<const ItemDefinition*> selected;
    for (int idx : command_.chosenIndices) {
        const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
        if (c->shown()) selected.push_back(c->shown());
    }
    CommandSelectionContext ctx;
    ctx.mode = (command_.phase == CommandPhase::Defense) ? CommandMode::Defense : CommandMode::Normal;
    ctx.hasFlashCurse = self() && self()->hasCurse("flash");
    ctx.candidateHasSelectionOverlay = hc->used;
    if (ctx.mode == CommandMode::Defense && command_.incoming.has_value()) {
        ctx.incomingAttack = IncomingAttackContext{command_.incoming->items, command_.incoming->canHurt()};
    }
    return isDiscardOrSaleCommand(selected, *hc->shown(), ctx);
}

void BattleSession::toggleHandCard(int handIndex) {
    if (isPlaying_ || !canChooseHandCard(handIndex)) return;
    HandCard* hc = (handIndex == -1) ? &(*tradeCard_) : &hand_[handIndex];
    pushSound(hc->isChosen ? "cancel-item" : "select-item");

    if (hc->isChosen) {
        auto it = std::find(command_.chosenIndices.begin(), command_.chosenIndices.end(), handIndex);
        if (it != command_.chosenIndices.end()) {
            if (it == command_.chosenIndices.begin() && command_.phase == CommandPhase::Attack) {
                for (int idx : command_.chosenIndices) {
                    HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
                    c->isChosen = false;
                    c->chosenOrder = 0;
                }
                command_.chosenIndices.clear();
            } else {
                hc->isChosen = false;
                hc->chosenOrder = 0;
                command_.chosenIndices.erase(it);
            }
        }
        if (command_.chosenIndices.empty()) command_.exchange.reset();
    } else {
        // Pop incompatible cards from back
        CommandSelectionContext ctx;
        ctx.mode = (command_.phase == CommandPhase::Defense) ? CommandMode::Defense : CommandMode::Normal;
        ctx.hasFlashCurse = self() && self()->hasCurse("flash");
        ctx.candidateHasSelectionOverlay = hc->used;
        if (ctx.mode == CommandMode::Defense && command_.incoming.has_value()) {
            ctx.incomingAttack = IncomingAttackContext{command_.incoming->items, command_.incoming->canHurt()};
        }
        while (!command_.chosenIndices.empty()) {
            std::vector<const ItemDefinition*> trial;
            for (int idx : command_.chosenIndices) {
                const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
                trial.push_back(c->shown());
            }
            if (canApplyCommand(trial, *hc->shown(), ctx)) break;
            int popped = command_.chosenIndices.back();
            command_.chosenIndices.pop_back();
            HandCard* pc = (popped == -1) ? &(*tradeCard_) : &hand_[popped];
            pc->isChosen = false;
            pc->chosenOrder = 0;
        }
        hc->isChosen = true;
        command_.chosenIndices.push_back(handIndex);

        if (command_.phase == CommandPhase::Attack && command_.chosenIndices.size() == 1) {
            const auto* s = self();
            if (hc->shown()->ability == "exchange" && s) {
                command_.exchange = s->stats;
            } else {
                command_.exchange.reset();
            }
            if (hc->shown()->isDirectTargetCommand()) {
                auto enemies = enemiesOfSelf();
                bool aimedAtEnemy = false;
                for (const auto* e : enemies) if (e->id == command_.aimPlayerId) aimedAtEnemy = true;
                if (!aimedAtEnemy && !enemies.empty()) {
                    aimAt(enemies[std::rand() % enemies.size()]->id);
                }
            } else {
                aimAt(0);
            }
        }
    }

    for (size_t i = 0; i < command_.chosenIndices.size(); ++i) {
        HandCard* c = (command_.chosenIndices[i] == -1) ? &(*tradeCard_) : &hand_[command_.chosenIndices[i]];
        c->chosenOrder = static_cast<int>(i + 1);
    }

    // Mirror chosen cards onto the board
    Side ownSide = (command_.phase == CommandPhase::Defense) ? board_.targetSide() : board_.attackSide();
    board_.cards[(int)ownSide].clear();
    for (int idx : command_.chosenIndices) {
        const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
        BoardCard bc;
        bc.key = nextKey_++;
        bc.model = c->shown();
        bc.disguised = (c->fake != nullptr);
        bc.animT = 1.0f;
        board_.cards[(int)ownSide].push_back(bc);
    }
    updateCommandPanels();
}

void BattleSession::aimAt(int fighterId) {
    if (isPlaying_ || command_.phase != CommandPhase::Attack || command_.aimPlayerId == fighterId) return;
    command_.aimPlayerId = fighterId;
    pushSound("target-player");
    const auto* s = self();
    bool isOther = (fighterId != 0 && (!s || fighterId != s->id));
    Side tgtSide = board_.targetSide();
    if (isOther) {
        const auto* f = findFighter(fighterId);
        board_.badges[(int)tgtSide] = BoardBadge{fighterId, (f && f->isHidden()) ? CardCover::Closed : CardCover::None};
        board_.target = tgtSide;
    } else {
        board_.badges[(int)tgtSide].reset();
        board_.target = (fighterId == 0) ? std::nullopt : std::optional<Side>(board_.attackSide());
    }
}

void BattleSession::changeExchange(bool isMp, int delta) {
    if (!command_.exchange.has_value()) return;
    pushSound("increase");
    int maxT = isMp ? rules_.maxMp : rules_.maxCp;
    int& curT = isMp ? command_.exchange->mp : command_.exchange->cp;
    auto res = transferStat(command_.exchange->hp, curT, delta, rules_.maxHp, maxT);
    command_.exchange->hp = res.hp;
    curT = res.target;
}

void BattleSession::updateCommandPanels() {
    std::vector<const ItemDefinition*> attackers;
    for (const auto& c : board_.cards[(int)board_.attackSide()]) {
        if (c.model) attackers.push_back(c.model);
    }
    if (command_.phase == CommandPhase::Defense && command_.incoming.has_value()) {
        bool filtered = false;
        if (!command_.chosenIndices.empty()) {
            int firstIdx = command_.chosenIndices[0];
            const HandCard* fc = (firstIdx == -1) ? &(*tradeCard_) : &hand_[firstIdx];
            filtered = (fc->shown() && fc->shown()->ability == "filterAtkElement");
        }
        board_.attackPanel = makeAttackPanel(attackers, filtered, command_.incoming->attack, command_.incoming->hitRate);
        std::vector<const ItemDefinition*> defenders;
        for (const auto& c : board_.cards[(int)board_.targetSide()]) {
            if (c.model) defenders.push_back(c.model);
        }
        board_.defensePanel = makeDefensePanel(defenders, *board_.attackPanel);
    } else {
        int atk = 0;
        if (!attackers.empty() && attackers[0]->ability == "atkBy2xMP" && self()) {
            atk = std::max(0, rules_.mpAttackMultiplier * (self()->stats.mp - calculateMpCost(attackers)));
        }
        board_.attackPanel = makeAttackPanel(attackers, false, atk, 0);
    }
}

std::optional<nlohmann::json> BattleSession::buildSubmitCommand(std::string& outAlert) {
    if (isPlaying_ || (command_.phase != CommandPhase::Attack && command_.phase != CommandPhase::Defense)) {
        return std::nullopt;
    }
    std::vector<const ItemDefinition*> models;
    std::vector<int> itemIds;
    for (int idx : command_.chosenIndices) {
        const HandCard* c = (idx == -1) ? &(*tradeCard_) : &hand_[idx];
        if (c->shown()) models.push_back(c->shown());
        if (c->id > 0) itemIds.push_back(c->id);
    }
    const auto* s = self();
    int mp = s ? s->stats.mp : 0;
    bool hasWeapon = false;
    for (const auto& hc : hand_) {
        if (hc.shown() && hc.shown()->category == "weapons") { hasWeapon = true; break; }
    }
    outAlert = validateItemAction(
        models, mp,
        command_.phase == CommandPhase::Defense ? CommandMode::Defense : CommandMode::Normal,
        hasWeapon);
    if (!outAlert.empty()) {
        pushSound("alert");
        return std::nullopt;
    }

    pushSound("command");
    CommandPayloadInput payload;
    payload.itemIds = itemIds;
    if (command_.exchange.has_value()) {
        payload.mp = command_.exchange->mp;
        payload.cp = command_.exchange->cp;
    }
    if (command_.aimPlayerId > 0) {
        payload.targetPlayerId = command_.aimPlayerId;
    }
    stopCommand();
    return createCommandPayload(payload);
}

nlohmann::json BattleSession::buildPurchaseCommand(bool bought) {
    pushSound("command");
    CommandPayloadInput payload;
    payload.bought = bought;
    stopCommand();
    return createCommandPayload(payload);
}

void BattleSession::arrangeHand(bool keepOrder) {
    std::vector<std::pair<int, HandCard>> ranked;
    for (int i = 0; i < (int)hand_.size(); ++i) {
        const auto& hc = hand_[i];
        int r = !hc.model ? (100000 + i)
            : (hc.used ? 200000 : 0) + (keepOrder ? 0 : 100 * hc.shown()->id) + i;
        ranked.push_back({r, hc});
    }
    std::sort(ranked.begin(), ranked.end(), [](const auto& a, const auto& b) {
        return a.first < b.first;
    });
    hand_.clear();
    for (auto& p : ranked) hand_.push_back(std::move(p.second));
}

void BattleSession::settleHand(int commandCardId) {
    std::string ability;
    if (commandCardId > 0) {
        for (const auto& hc : hand_) {
            if (hc.id == commandCardId && hc.model) { ability = hc.model->ability; break; }
        }
    }
    bool keepsMiracles = !isRemovalAction(ability);
    std::vector<HandCard> next;
    for (auto& hc : hand_) {
        if (!hc.isChosen) {
            next.push_back(hc);
            continue;
        }
        if (hc.shown() && hc.shown()->category == "miracles" && keepsMiracles) {
            hc.used = true;
            hc.isChosen = false;
            hc.chosenOrder = 0;
            next.push_back(hc);
        } else {
            if (ability != "discard" && !(ability == "sell" && hc.id != commandCardId)) {
                HandCard empty;
                empty.key = nextKey_++;
                next.push_back(empty);
            }
        }
    }
    hand_ = std::move(next);
}

} // namespace gf
