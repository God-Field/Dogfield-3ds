#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "game/rules_engine.hpp"
#include "theme.hpp"

// The top screen of a battle: the board with its two sides, and the prophets beside it.
// The original's board is 680 design pixels wide with halves of 340; here a half has 152 pixels.
namespace gf {

using namespace theme;

static constexpr float HALF = 152, CARD_LEFT = 5, CARD_WIDTH = 142, CARD_TOP = 45, CARD_STEP = 46, CARD_ROOM = 92;
static constexpr float PANEL_TOP = 186, PANEL_HEIGHT = 21, ROSTER_LEFT = 308, ROSTER_WIDTH = 88;
/** Effects keep the places of the original, which are measured from the top of the board. */
static constexpr float effectY(float design) { return 20 + design * 0.5f; }

static float sideX(Side side) { return side == Side::Left ? 0.0f : HALF; }
/** Near pictures look larger, and further away from the middle of the screen, which would push those at its edge out of it. */
static float nearness(float depth) { return 1 - depth * 0.125f; }
static float steadyX(float x, float depth) { return 200 + (x - 200) * nearness(depth); }
static float steadyY(float y, float depth) { return 120 + (y - 120) * nearness(depth); }
static float easeOut(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t); }
static float easeIn(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t; }

/** What the last hit does to the board: the attack leans in, the other side is pushed back, and all of it shakes. */
struct Impact {
    Side side = Side::Right;
    float push = 0, shakeX = 0, shakeY = 0;
};
static Impact impactOf(const BattleSession& battle) {
    Impact impact;
    for (const auto& effect : battle.effects()) {
        if (effect.kind != "damage" || effect.amount <= 0) continue;
        impact.side = effect.side;
        const float t = effect.elapsedMs / 380;
        if (t >= 1) continue;
        impact.push = std::sin(t * static_cast<float>(M_PI));
        const float strength = std::min(9.0f, 1.5f + effect.amount * 0.25f) * (1 - t) * (1 - t);
        impact.shakeX = std::sin(effect.elapsedMs * 0.075f) * strength;
        impact.shakeY = std::cos(effect.elapsedMs * 0.098f) * strength * 0.7f;
    }
    return impact;
}

const HandCard* App::previewedCard() const {
    const auto& command = battle_->command();
    if (battleTab_ != BattleTab::Hand || !battle_->isOwnTurn() || (command.phase != CommandPhase::Attack && command.phase != CommandPhase::Defense)) return nullptr;
    const auto& hand = battle_->hand();
    const int count = static_cast<int>(hand.size());
    const HandCard* card = selectedHandCursor_ >= 0 && selectedHandCursor_ < count ? &hand[selectedHandCursor_] : battle_->tradeCard() ? &*battle_->tradeCard() : nullptr;
    if (!card || !card->shown() || card->cover != CardCover::None) return nullptr;
    // A card that is no use now is only shown to somebody who went to it.
    const int slot = card == (battle_->tradeCard() ? &*battle_->tradeCard() : nullptr) ? -1 : selectedHandCursor_;
    if (!card->isChosen && !battle_->canChooseHandCard(slot) && heldSlot_ < 0 && selectedHandCursor_ == turnCursor_) return nullptr;
    // A chosen card lies on the board itself. Holding it shows it again, where it does not cover the defense.
    return card->isChosen && (command.phase == CommandPhase::Defense || heldSlot_ < 0) ? nullptr : card;
}

void App::prepareBattle() {
    if (!battle_->isOwnTurn()) turnCursor_ = selectedHandCursor_;
    const HandCard* card = previewedCard();
    if (card) {
        if (previewItem_ != card->shown()) previewMs_ = 0.0f;
        previewItem_ = card->shown();
        prepareCard(*previewItem_, card->fake != nullptr);
    }
    previewMs_ += frameMs_;
    previewSeen_ = std::clamp(previewSeen_ + (card ? frameMs_ : -frameMs_) / 150, 0.0f, 1.0f);

    // Those who take part come forward.
    const auto& board = battle_->board();
    for (const auto& fighter : battle_->fighters()) {
        bool isForward = battle_->isOwnTurn() && battle_->isAimedAt(fighter);
        if (const auto& badge = board.badges[static_cast<int>(board.targetSide())]) isForward |= badge->fighterId == fighter.id && badge->cover != CardCover::Closed;
        float& forward = rosterForward_[fighter.id];
        forward += ((isForward && !board.isOver ? 1.0f : 0.0f) - forward) * (1 - std::exp(-frameMs_ / 90));
    }

    // Fog closes and lifts within half a second, but is there at once in a battle that one comes back to.
    auto close = [&](int id, bool isClosed) {
        const auto [fog, isNew] = fogClosed_.try_emplace(id, isClosed ? 1.0f : 0.0f);
        if (!isNew) fog->second = std::clamp(fog->second + (isClosed ? frameMs_ : -frameMs_) / 500, 0.0f, 1.0f);
    };
    close(0, battle_->fogCover() == CoverState::On);
    for (const auto& fighter : battle_->fighters()) close(fighter.id, fighter.isHidden());
}

float App::fogAround(int fighterId) const {
    const auto found = fogClosed_.find(fighterId);
    if (found == fogClosed_.end()) return 0;
    return found->second * found->second * (3 - 2 * found->second);
}

void App::drawBattleBackdrop(bool isBottom) {
    const float fog = fogAround(0);
    if (fog < 1) drawBackdrop(battle_->isLastJudgment() ? "tiebreak" : "room", isBottom);
    if (fog <= 0) return;
    paint_.setAlpha(fog);
    drawBackdrop("fog", isBottom);
    paint_.setAlpha(1.0f);
}

/** Clouds before and behind the board. Fog brings more of them. */
void App::drawScenery(bool isFront) {
    const float fog = fogAround(0);
    if (isFront && fog <= 0) return;
    struct Cloud { float y, size, speed, depth; };
    static const Cloud behind[] = {{18, 190, 5, -1.1f}, {96, 230, 8, -0.9f}, {150, 170, 12, -0.7f}};
    static const Cloud before[] = {{182, 220, 14, 0.9f}, {8, 170, 19, 1.0f}};
    const Cloud* clouds = isFront ? before : behind;
    const bool isDark = battle_->isLastJudgment();
    auto toFog = [&](int from, int to) { return static_cast<uint32_t>(from + (to - from) * fog); };
    const uint32_t color = rgb(toFog(isDark ? 0xaa : 0xff, 0xee) << 16 | toFog(isDark ? 0x77 : 0xff, 0xf0) << 8 | toFog(isDark ? 0xcc : 0xff, 0xff));
    for (int i = 0; i < (isFront ? 2 : 3); ++i) {
        const Cloud& cloud = clouds[i];
        const float road = 400 + cloud.size, x = std::fmod(timeSec_ * cloud.speed + i * 230, road) - cloud.size;
        paint_.setDepth(cloud.depth);
        // Those in front are gone before they reach the values of the prophets.
        const float fade = isFront ? std::clamp((ROSTER_LEFT + 30 - x - cloud.size) / 80, 0.0f, 1.0f) : 1.0f;
        paint_.setAlpha(isFront ? 0.4f * fade * fog : 0.6f + 0.1f * fog);
        paint_.icon("icons/cloud", x, cloud.y, cloud.size, color);
    }
    paint_.setAlpha(1.0f);

    // The guardian of the prophet whose turn it is stands behind the cards.
    const auto& board = battle_->board();
    const auto& badge = board.badges[static_cast<int>(board.attackSide())];
    if (isFront || !badge || badge->cover == CardCover::Closed || !board.guardian.empty()) return;
    for (const auto& effect : battle_->effects()) if (effect.kind == "guardian") return;
    const Fighter* owner = battle_->findFighter(badge->fighterId);
    if (!owner || owner->guardian.empty() || owner->isHidden()) return;
    paint_.setDepth(-0.6f);
    paint_.setAlpha(0.55f);
    paint_.standing("guardians/large/" + owner->guardian, sideX(board.attackSide()) + 6, 48 + std::sin(timeSec_ * 1.7f) * 3, 140, 140, std::sin(timeSec_ * 0.9f) * 10);
    paint_.setAlpha(1.0f);
}

void App::renderTopBattle() {
    const auto& board = battle_->board();
    drawBattleBackdrop(false);
    drawScenery(false);
    drawTitleBar(i18n_.modeName(roomMode_));

    if (battle_->hasStarted()) {
        // Turns until everybody dies
        const auto limit = battle_->doomLimit();
        const std::string count = std::to_string(battle_->doomCount()), rest = limit ? " /" + std::to_string(*limit) : "";
        const float w = limit ? 82 : 64, left = 152 - w / 2;
        paint_.round(left, 2, w, 16, 8, battle_->isDark() ? INK : MINT);
        const float name = paint_.width("G.F.", 13, true), total = name + paint_.width(count + rest, 13, true);
        paint_.text("G.F.", 152 - total / 2, 2, name + 1, 16, {13, ORANGE_DARK, true});
        paint_.text(count + rest, 152 - total / 2 + name, 2, 60, 16, {13, PINK_LIGHT, true});
    }

    if (config_.battleMotion) {
        const Impact impact = impactOf(*battle_);
        gfx_.setShake(std::round(impact.shakeX), std::round(impact.shakeY));
    }
    // The side that is hit moves behind the other one.
    drawBoardSide(board.targetSide());
    drawBoardSide(board.attackSide());
    if (board.target) {
        const bool isRight = *board.target == Side::Right;
        paint_.setDepth(0.5f);
        const uint32_t color = battle_->isDark() ? INK : HOT_PINK;
        // The arrow is drawn to the right; the other way it is turned.
        paint_.icon(isRight ? "icons/target" : "icons/target-left", HALF - 13, 20, 26, color);
    }

    drawRoster();
    drawScenery(true);
    if (previewItem_ && previewSeen_ > 0) {
        const float arrival = 1 - easeOut(previewMs_ / 220), left = sideX(board.targetSide()) + CARD_LEFT;
        const float depth = 0.7f + arrival * 0.4f;
        paint_.setDepth(depth);
        paint_.setAlpha(previewSeen_);
        drawCardPanel(steadyX(left + CARD_WIDTH / 2, depth), 113, 0.93f, std::sin(timeSec_ * 1.5f) * 5 + arrival * 60, std::sin(timeSec_ * 1.1f) * 2);
        paint_.setAlpha(1.0f);
    }
    for (const auto& effect : battle_->effects()) drawEffect(effect);
    paint_.setAlpha(1.0f);
    drawBanners();
    if (battle_->isOver() && isCupGame()) if (const auto note = cupNote(true)) {
        paint_.setDepth(0.7f);
        drawCupNote(52, 182, 200, 54, *note);
    }
    gfx_.setShake(0, 0);
    paint_.setDepth(0.0f);
}

void App::drawBoardSide(Side side) {
    const auto& board = battle_->board();
    const float x = sideX(side);
    const int index = static_cast<int>(side);

    if (const auto& badge = board.badges[index]) {
        paint_.setDepth(0.1f);
        if (badge->cover == CardCover::Closed) paint_.round(x + 8, 24, 126 + (side == Side::Right ? 8 : 0), 18, 9, FOG);
        else if (const Fighter* fighter = battle_->findFighter(badge->fighterId)) drawNameBadge(side == Side::Left ? 6 : HALF + 14, 24, 132, 18, *fighter);
    }

    if (!board.guardian.empty() && side == board.attackSide()) {
        paint_.setDepth(-0.3f);
        paint_.standing("guardians/large/" + board.guardian, x + CARD_LEFT, 44 + std::sin(timeSec_ * 2.4f) * 2, 142, 142, 5);
    }
    if (board.flash && *board.flash == side) {
        paint_.setDepth(0.1f);
        paint_.round(x + CARD_LEFT, 96, CARD_WIDTH, 84, 6, rgb(0xc5c500));
        paint_.text(i18n_.game("flash"), x + CARD_LEFT + 8, 96, CARD_WIDTH - 16, 84, {30, CREAM, true, Align::Center});
    }

    const bool moves = config_.battleMotion;
    const Impact impact = moves ? impactOf(*battle_) : Impact{};
    const bool isAttacking = side == board.attackSide(), isOwn = battle_->self() && board.badges[index] && board.badges[index]->fighterId == battle_->self()->id;
    // An attack leans towards whom it hits, who is pushed back.
    const float way = board.attackSide() == Side::Left ? 1 : -1;
    const float push = impact.side != board.targetSide() || !board.target ? 0 : isAttacking ? way * 26 * impact.push : way * 9 * impact.push;
    const float pushDepth = push == 0 ? 0 : (isAttacking ? 0.7f : -0.7f) * impact.push;

    const auto& cards = board.cards[index];
    const int count = static_cast<int>(cards.size());
    for (int i = 0; i < count; ++i) {
        const auto& card = cards[i];
        if (!card.model) continue;
        const float offset = count <= 3 ? i * CARD_STEP : i * CARD_ROOM / (count - 1);
        ItemDisplay display;
        display.damage = card.damage;
        display.hitRate = card.hitRate;
        display.mpBoost = card.mpBoost;
        display.cpTaken = card.cpTaken;
        display.counterCurse = card.counterCurse;
        display.isAttack = side == board.attackSide();
        if (display.isAttack && display.damage == 0 && board.attackPanel) display.damage = board.attackPanel->attack;
        const float arrival = 1 - easeOut(card.animT);
        // With motion, own cards rise from the hand below, and those of others come from beside the board.
        const float width = CARD_WIDTH * (moves ? 1 + 0.35f * arrival : 1), height = width * 0.3f;
        const float left = x + CARD_LEFT + card.slide * std::fabs(card.slide) * HALF + push - (width - CARD_WIDTH) / 2 + (moves && !isOwn ? 150 * arrival : 0);
        const float y = CARD_TOP + offset + (!moves ? -10 : isOwn ? 110 : -20) * arrival;
        paint_.setDepth(0.25f + i * 0.05f + arrival * (moves ? 1.0f : 0.6f) + pushDepth);
        // Fog hides a card until it lifts.
        const float seen = card.cover == CardCover::Closed ? 0 : card.cover == CardCover::Opening ? easeIn(card.coverMs / 500) : 1;
        if (seen > 0) {
            paint_.setAlpha(card.animT * seen);
            drawItemBubble(left, y, width, *card.model, display, card.disguised, arrival * (side == Side::Left ? -80 : 80));
        }
        if (card.former && card.formerMs < 750) {
            paint_.setAlpha(1 - easeIn(card.formerMs / 750));
            drawItemBubble(left, y, width, *card.former, {}, true);
        }
        if (card.cover != CardCover::None) {
            paint_.setAlpha(1 - (card.cover == CardCover::Opening ? seen : 0));
            paint_.round(left, y, width, height, 4, FOG);
        }
        if (card.glow != CardGlow::None) {
            const bool isPulse = card.glow == CardGlow::Pulse;
            const float t = card.glowMs / (isPulse ? 1000 : 500);
            paint_.setAlpha(std::clamp(1 - std::fabs(2 * t - 1), 0.0f, 1.0f));
            paint_.round(left, y, width, height, 4, isPulse ? itemColor(*card.model) : PAGE);
        }
        paint_.setAlpha(1.0f);
    }

    // While its owner is choosing, the sum of the own cards is on the button below.
    const auto phase = battle_->command().phase;
    const bool isOnButton = battle_->isOwnTurn() && ((phase == CommandPhase::Attack && side == board.attackSide()) || (phase == CommandPhase::Defense && side == board.targetSide()));
    if (isOnButton) return;
    paint_.setDepth(0.2f);
    if (board.attackPanel && side == board.attackSide()) {
        const PanelLook look = lookOfAttackPanel(*board.attackPanel, i18n_);
        if (look.valid) drawPanel(x + 14, PANEL_TOP, 124, PANEL_HEIGHT, look);
    }
    if (board.defensePanel && side == board.targetSide()) {
        const PanelLook look = lookOfDefensePanel(*board.defensePanel, i18n_);
        if (look.valid) drawPanel(x + 14, PANEL_TOP, 124, PANEL_HEIGHT, look);
    }
}

void App::drawRoster() {
    // The name, the values under it, and the curses over the edge of the name.
    const auto& fighters = battle_->fighters();
    if (fighters.empty()) return;
    const float step = std::min(48.0f, 216.0f / fighters.size()), h = std::min(38.0f, step - 2), line = h / 2;
    const bool isRated = battle_->isOver() && roomMode_ == "duel";
    // Around a table: the ends of the row are further away, and those who take part come forward.
    const float half = (fighters.size() - 1) / 2.0f;
    struct CurseRow { const Fighter* fighter; float x, y, depth; };
    std::vector<CurseRow> curses;
    int index = 0;
    // Full rooms leave no more than a gap between the rows for the curses.
    const bool isTight = h < 30;
    float y = (isTight ? 22 : 24) + std::max(0.0f, (216 - step * fighters.size()) / 2);
    for (const auto& fighter : fighters) {
        const TeamLook& team = teamLook(fighter.team);
        const auto found = rosterForward_.find(fighter.id);
        const float forward = found == rosterForward_.end() ? 0 : found->second;
        const float bend = half < 1 ? 0 : std::pow((index++ - half) / half, 2.0f);
        paint_.setDepth(-0.1f - 0.4f * bend + 0.8f * forward);
        const float x = std::round(ROSTER_LEFT - 4 * forward), w = ROSTER_WIDTH, small = std::min(9.0f, line * 0.62f), large = std::min(13.0f, line * 0.86f);
        paint_.framed(x, y, w + 24, h, std::min(9.0f, line), team.ground, forward > 0.5f ? selectionColor() : team.line, forward > 0.5f ? 2 : 1, 5);
        paint_.icon(team.icon, x + 4, y + (line - 8) / 2 + 1, 8, team.line);
        // Behind fog, only the name is left, and moves to the middle.
        const float fog = fogAround(fighter.id), shown = fighter.dead ? 0.4f : 1.0f;
        float room = w - 14;
        paint_.setAlpha(shown * (1 - fog));
        if (!fighter.guardian.empty() && fog < 1) {
            drawArt("guardians/small/" + fighter.guardian, i18n_.guardianName(fighter.guardian), guardianColor(fighter.guardian), x + w - 21, y - 1, 22, 17.6f);
            room -= 20 * (1 - fog);
        }
        paint_.setAlpha(shown);
        paint_.text(fighter.shownName(), x + 13, y + 1 - fog, room, line + (h - line) * fog, {std::min(15.0f, line * 0.9f), fighter.dead ? TEXT : nameColor(fighter), true, Align::Center});
        if (isRated && fighter.hasRating) {
            paint_.text(std::to_string(fighter.rating), x + 6, y + line, 40, line - 1, {large, BLUE, true, Align::Center});
            paint_.text((fighter.ratingGain > 0 ? "+" : "") + std::to_string(fighter.ratingGain), x + 48, y + line, 32, line - 1,
                        {large, fighter.ratingGain > 0 ? GREEN_BRIGHT : fighter.ratingGain < 0 ? RED_DARK : TEXT, true, Align::Center});
        } else if (fog < 1) {
            paint_.setAlpha(shown * (1 - fog));
            const std::pair<const char*, int> stats[] = {{"hp", fighter.stats.hp}, {"mp", fighter.stats.mp}, {"cp", fighter.stats.cp}};
            for (int i = 0; i < 3; ++i) {
                static const float lefts[] = {4, 33, 63};
                paint_.text(i18n_.game(stats[i].first), x + lefts[i], y + line, 13, line - 1, {small, SLATE, true});
                paint_.text(std::to_string(stats[i].second), x + lefts[i] + (i == 2 ? 7 : 13), y + line, 15, line - 1, {large, TEXT, true, Align::Right});
            }
        }
        if (fog < 1) curses.push_back({&fighter, x + 4, isTight ? y + h - 4.5f : y + h - 7, paint_.depth()});
        paint_.setAlpha(fog);
        if (fog > 0) paint_.round(x, y, w + 24, h, std::min(9.0f, line), FOG, 5);
        paint_.setAlpha(1.0f);
        if (fighter.confusionCount > 0) {
            paint_.rect(x + 6, y, w, 2, ORANGE);
            paint_.rect(x + 6, y + h - 2, w, 2, ORANGE);
            paint_.rect(x, y + 6, 2, h - 12, ORANGE);
        }
        y += step;
    }
    // Over all rows, or the next one would cover them in a full room. There is space for five, the most that one can have.
    for (const auto& row : curses) {
        paint_.setDepth(row.depth);
        paint_.setAlpha(1 - fogAround(row.fighter->id));
        float left = row.x;
        for (const auto& curse : row.fighter->curses) {
            drawArt("curses/small/" + curse, i18n_.curseName(curse), curseColor(curse), left, row.y, isTight ? 11 : 16, isTight ? 11 : 16);
            left += isTight ? 13 : 16.5f;
        }
    }
    paint_.setAlpha(1.0f);
}

void App::drawEffect(const PlayingEffect& effect) {
    const float x = 13 + sideX(effect.side), w = 126, h = 72, radius = 12, ms = effect.elapsedMs;
    auto word = [&](const std::string& key) { return i18n_.effect(key); };
    auto curseCard = [&](const std::string& curse, float y) {
        paint_.round(x, y, w, h, radius, curseGround(curse));
        drawArt("curses/medium/" + curse, i18n_.curseName(curse), curseColor(curse), x + w / 2 - 16, y + 2, 32, 32);
        paint_.text(i18n_.curseName(curse), x + 6, y + 32, w - 12, 34, {25, TEXT, true, Align::Center, NEUTRAL});
    };
    auto coin = [&](float left, float y, int amount) {
        paint_.round(left, y, 72, 72, 36, KHAKI);
        paint_.round(left + 4, y + 4, 64, 64, 32, YELLOW_PALE);
        paint_.text(fillField(word("cp"), "cp", std::to_string(amount)), left + 5, y, 62, 72, {30, TEXT, true, Align::Center});
    };
    paint_.setDepth(0.8f);

    if (effect.kind == "outcome") {
        const bool isHit = effect.text == "hit", isDark = effect.text == "darkcloud";
        const float y = effectY(55) + (isDark ? 0 : (isHit ? -25 : 25) * (1 - easeOut(ms / 250)));
        const uint32_t ink = isHit ? RED_DARK : isDark ? rgb(0xffeeff) : TEXT, ground = isHit ? rgb(0xffcccc) : isDark ? rgb(0xaa55cc) : YELLOW_WHISPER;
        paint_.framed(HALF + 13, y, w, 48, radius, ground, isDark ? ground : ink, 2);
        paint_.text(word(effect.text), HALF + 21, y, w - 16, 48, {32, ink, true, Align::Center});
    } else if (effect.kind == "cup-game") {
        // Between whom, and how often each of them has won
        const float seen = std::min({1.0f, ms / 150, std::max(0.0f, (2000 - ms) / 200)});
        paint_.setAlpha(seen);
        paint_.framed(10, 70, 284, effect.isAlone ? 108 : 86, 12, CREAM_YELLOW, ORANGE_DARK, 3);
        paint_.text(roundName(1 << std::clamp(effect.round - 1, 0, 10)), 20, 75, 264, 28, {22, ORANGE_DARK, true, Align::Center});
        paint_.text(effect.names[0], 20, 104, 92, 44, {22, TEXT, true, Align::Center});
        paint_.text(std::to_string(effect.amount) + " : " + std::to_string(effect.amount2), 114, 104, 76, 44, {32, HOT_PINK, true, Align::Center});
        paint_.text(effect.names[1], 192, 104, 92, 44, {22, TEXT, true, Align::Center});
        if (effect.isAlone) paint_.text(i18n_.text("mod:tournament", "switched"), 20, 148, 264, 24, {16, BRAND, true, Align::Center});
        paint_.setAlpha(1);
    } else if (effect.kind == "word") {
        uint32_t ground = rgb(0x008888), ink = rgb(0xddeeee), line = ground;
        const std::string& name = effect.text;
        if (name == "bounce") ground = line = rgb(0xeebb00), ink = CREAM;
        else if (name == "reflect") ground = line = rgb(0xff3399), ink = rgb(0xffeeff);
        else if (name == "block") ground = line = GREEN, ink = MINT;
        else if (name == "safe") ground = MINT, ink = line = GREEN;
        else if (name == "poor") ground = CREAM, ink = line = ROSE;
        const float y = effectY(name == "poor" ? 200 : 130) + 25 * (1 - easeOut(ms / 250));
        paint_.framed(x, y, w, h, radius, ground, line, 4);
        paint_.text(word(name), x + 9, y, w - 18, h, {34, ink, true, Align::Center});
    } else if (effect.kind == "damage") {
        // With motion, it comes out of the screen, and great damage is larger.
        const float landing = easeOut(ms / 300), great = std::clamp((effect.amount - 8) / 25.0f, 0.0f, 1.0f) * 0.22f;
        const float s = config_.battleMotion ? 1 + great + 0.5f * (1 - landing) : 1;
        const float left = x - w * (s - 1) / 2, y = effectY(130) - (config_.battleMotion ? 0 : 75 * (1 - landing)) - h * (s - 1) / 2;
        if (config_.battleMotion) paint_.setDepth(1.0f + 0.8f * (1 - landing));
        paint_.round(left, y, w * s, h * s, radius, effect.isDark ? rgb(0xaa55cc) : TEXT);
        paint_.text(std::to_string(effect.amount), left + 8 * s, y + 4 * s, (w - 16) * s, 42 * s, {42 * s, RED_DARK, true, Align::Center, NEUTRAL});
        paint_.text(word("damage"), left + 10 * s, y + 46 * s, (w - 20) * s, 22 * s, {18 * s, RED_DARK, true, Align::Right, NEUTRAL});
    } else if (effect.kind == "stat") {
        const float y = effectY(80) + 25 * (1 - easeOut(ms / 1000));
        if (effect.text == "cp") coin(x + (w - 72) / 2, y, effect.amount);
        else {
            const bool isHp = effect.text == "hp";
            paint_.round(x, y, w, h, radius, isHp ? GREEN_BRIGHT : PERIWINKLE);
            paint_.text(fillField(word(effect.text), effect.text, std::to_string(effect.amount)), x + 7, y, w - 14, h, {38, isHp ? MINT : LAVENDER, true, Align::Center});
        }
    } else if (effect.kind == "coins" || effect.kind == "item") {
        // An item and its price pass each other. Without another prophet they only move up or down.
        const bool isItem = effect.kind == "item", isStill = effect.fromSide == effect.toSide;
        const float t = easeOut(ms / 750), from = sideX(effect.fromSide), to = sideX(effect.toSide), left = from + (to - from) * t;
        float start = isItem ? (effect.isAlone ? 260 : 160) : (effect.isAlone ? 125 : 225), end = start;
        if (isStill && isItem) end = effect.isAlone ? 160 : 260;
        else if (isStill && !effect.isAlone) end = 100;
        const float y = effectY(start + (end - start) * t);
        if (!isItem) coin(40 + left, y, effect.amount);
        else if (effect.model) drawItemBubble(CARD_LEFT + left, y, CARD_WIDTH, *effect.model);
    } else if (effect.kind == "purchase") {
        const float y = effectY(effect.isBought ? 60 : 260);
        paint_.framed(x - 8, y, 142, 45, 9, ROSE, CREAM, 2);
        paint_.text(i18n_.game(effect.isBought ? "doBuy" : "doNotBuy"), x, y, 126, 45, {30, CREAM, true, Align::Center});
    } else if (effect.kind == "removal") {
        // Lost cards fall away in their places, and offerings rise.
        const int count = static_cast<int>(effect.models.size());
        const float t = easeIn(ms / 500);
        for (int i = 0; i < count && t < 1; ++i) if (effect.models[i]) {
            const float offset = count <= 3 ? i * CARD_STEP : i * CARD_ROOM / (count - 1);
            paint_.setAlpha(1 - t);
            drawItemBubble(sideX(effect.side) + CARD_LEFT, CARD_TOP + offset + (effect.isOffering ? -45 : 45) * t, CARD_WIDTH, *effect.models[i]);
        }
        paint_.setAlpha(1.0f);
    } else if (effect.kind == "curse") {
        // It falls, springs up again and lands.
        const float t = ms / 750, top = effectY(80);
        curseCard(effect.curse, t < 0.667f ? top - 75 + 100 * easeOut(t * 1.5f) : top + 25 * (1 - easeIn((t - 0.667f) * 3)));
    } else if (effect.kind == "disease") {
        curseCard(effect.curse, effectY(80) + (effectY(130) - effectY(80)) * easeIn(ms / 750));
    } else if (effect.kind == "disease-worse") {
        // The next stage pushes the old one down.
        const float y = effectY(130), t = ms < effect.delayMs ? 0 : easeOut((ms - effect.delayMs) / 500);
        if (t < 1) {
            paint_.setAlpha(1 - t);
            curseCard(effect.curse, y + h * t);
        }
        if (t > 0) {
            paint_.setAlpha(t);
            curseCard(effect.curse2, y - h * (1 - t));
        }
        paint_.setAlpha(1.0f);
    } else if (effect.kind == "heaven") {
        // The curse opens like a gate, with the ascension behind it.
        const float y = effectY(130), t = ms < effect.delayMs ? 0 : std::min(1.0f, (ms - effect.delayMs) / 750);
        if (t <= 0) curseCard(effect.curse, y);
        else {
            paint_.round(x, y, w, h, radius, RED_BRIGHT);
            paint_.text(word("upgradeHeaven"), x + 6, y, w - 12, h, {34, ROSE_WHISPER, true, Align::Center});
            const float half = h / 2 * (1 - t);
            if (half >= 2) {
                paint_.round(x, y, w, half, std::min(radius, half / 2), curseGround(effect.curse));
                paint_.round(x, y + h - half, w, half, std::min(radius, half / 2), curseGround(effect.curse));
            }
        }
    } else if (effect.kind == "curses-removed") {
        for (size_t i = 0; i < effect.curses.size(); ++i) {
            const float t = (ms - i * 500) / 1500;
            if (t < 0 || t > 1) continue;
            paint_.setAlpha(1 - easeIn(t));
            curseCard(effect.curses[i], effectY(185) - 100 * easeIn(t));
            paint_.setAlpha(1.0f);
        }
    } else if (effect.kind == "guardian") {
        float left = x - 8, y = effectY(55), seen = 1;
        if (effect.move == "arrives") {
            const float t = easeOut(ms / 2000);
            y += 60 * (1 - t);
            seen = std::min(1.0f, t * 2);
        } else if (effect.move == "attacks") left -= 150 * (1 - easeOut(ms / 500));
        else {
            const float t = easeIn(ms / 1000);
            y += 60 * t;
            seen = 1 - t;
        }
        paint_.setAlpha(seen);
        const float depth = 0.3f + 0.5f * seen, size = 142 * nearness(depth);
        paint_.setDepth(depth);
        paint_.standing("guardians/large/" + effect.guardian, steadyX(left + 71, depth) - size / 2, steadyY(y + 71, depth) - size / 2, size, size, 0);
        paint_.setAlpha(1.0f);
    } else if (effect.kind == "exchange") {
        // The values before, an arrow, and the values after
        auto bar = [&](float y, const StatValues& values) {
            const TeamLook& team = teamLook(effect.team);
            paint_.framed(52, y, 200, 26, 13, team.ground, team.line, 1, 5);
            const std::pair<const char*, int> stats[] = {{"hp", values.hp}, {"mp", values.mp}, {"cp", values.cp}};
            for (int i = 0; i < 3; ++i) {
                paint_.text(i18n_.game(stats[i].first), 62 + i * 62, y, 22, 26, {14, SLATE, true});
                paint_.text(std::to_string(stats[i].second), 78 + i * 62, y, 38, 26, {19, TEXT, true, Align::Right});
            }
        };
        bar(98, effect.before);
        if (ms > effect.durationMs * 0.2f) paint_.icon("icons/swap", 136, 122, 32, OLIVE_BRIGHT);
        if (ms > effect.durationMs * 0.4f) bar(152, effect.after);
    } else if (effect.kind == "confusion") {
        const float y = effectY(130) + 33 * std::sin(ms / effect.durationMs * -6.2832f);
        paint_.round(x, y, w, h, radius, ORANGE);
        paint_.framed(x + 5, y + 5, w - 10, h - 10, 9, ORANGE, PEACH, 5);
        paint_.framed(x + 15, y + 15, w - 30, h - 30, 6, ORANGE, PEACH, 5);
        paint_.text(word("confusion"), x + 5, y, w - 10, h, {36, TEXT, true, Align::Center, PEACH});
    } else if (effect.kind == "redraw") {
        const float open = easeIn(ms / 1000), height = 100 * open, y = effectY(105) + (100 - height) / 2;
        paint_.framed(x, y, w, height, radius, PEACH, ORANGE, 5);
        if (open > 0.4f) paint_.text(word("redraw"), x + 9, effectY(105), w - 18, 100, {32, CREAM, true, Align::Center, ORANGE});
    } else if (effect.kind == "death") {
        const float y = effectY(155) - 200 * easeIn(ms / effect.durationMs);
        paint_.round(x - 8, y, 142, 100, radius, RED_BRIGHT);
        paint_.text(word("die"), x - 2, y, 130, 100, {44, ROSE_WHISPER, true, Align::Center, TEXT});
    }
}

void App::drawBanners() {
    const auto& board = battle_->board();
    paint_.setDepth(0.7f);
    const auto& effects = battle_->effects();
    const bool isCovered = std::any_of(effects.begin(), effects.end(), [](const PlayingEffect& effect) { return effect.kind == "cup-game"; });
    if (isCovered) {
        // The game of a tournament has its own words then.
    } else if (board.banner == "opening") {
        paint_.round(10, 74, 284, 92, 12, BRAND);
        paint_.paragraph(i18n_.game("opening"), 18, 78, 268, 84, {27, MINT, true, Align::Center}, 1.4f, true);
    } else if (board.banner == "apocalypse") {
        paint_.round(10, 84, 284, 76, 12, INK);
        paint_.text(i18n_.game("tiebreak"), 18, 90, 268, 32, {27, ORANGE_DARK, true, Align::Center});
        paint_.text(i18n_.game("tiebreakBody"), 18, 122, 268, 32, {27, PINK_LIGHT, true, Align::Center});
    }
    if (!board.isOver) return;
    const bool isDraw = board.winnerIds.empty();
    paint_.round(10, 56, 284, 60, 12, isDraw ? PURPLE_BRIGHT : HOT_PINK);
    paint_.text(i18n_.game(isDraw ? "endingDraw" : "endingWin"), 20, 56, 264, 60, {40, isDraw ? LAVENDER : ROSE_WHISPER, true, Align::Center});
    const int count = static_cast<int>(board.winnerIds.size()), columns = count > 3 ? 2 : 1;
    for (int i = 0; i < count; ++i) {
        const Fighter* winner = battle_->findFighter(board.winnerIds[i]);
        if (!winner) continue;
        const float w = columns == 1 ? 180 : 138;
        drawNameBadge(columns == 1 ? 62 : 10 + (i % 2) * 146, 124 + (i / columns) * 25, w, 21, *winner);
    }
}

void App::drawFloatingMessages() {
    paint_.setDepth(0.9f);
    for (const auto& message : floatingMessages_) {
        const float y = 240 - 290 * message.ageMs / 12000.0f;
        paint_.text(message.sender, 8, y, 384, 20, {15, BRAND, true, Align::Left, MINT});
        paint_.text(message.text, 8, y + 19, 384, 20, {17, message.isTeam ? PERIWINKLE : MINT, true, Align::Left, message.isTeam ? MINT : TEXT});
    }
}

} // namespace gf
