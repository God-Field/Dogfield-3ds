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
static float easeOut(float t) { t = std::clamp(t, 0.0f, 1.0f); return 1 - (1 - t) * (1 - t); }
static float easeIn(float t) { t = std::clamp(t, 0.0f, 1.0f); return t * t; }

void App::renderTopBattle() {
    const auto& board = battle_->board();
    drawBackdrop(battle_->fogCover() == CoverState::On ? "fog" : battle_->isDark() ? "tiebreak" : "room", false);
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

    drawBoardSide(Side::Left);
    drawBoardSide(Side::Right);
    if (board.target) {
        const bool isRight = *board.target == Side::Right;
        paint_.setDepth(0.5f);
        const uint32_t color = battle_->isDark() ? INK : HOT_PINK;
        // The arrow is drawn to the right; the other way it is turned.
        paint_.icon(isRight ? "icons/target" : "icons/target-left", HALF - 13, 20, 26, color);
    }

    // The time of this turn
    paint_.setDepth(0.0f);
    if (battle_->isOwnTurn()) {
        const float total = battle_->turnTotalMs(), share = total > 0.0f ? std::clamp(battle_->turnRemainingMs() / total, 0.0f, 1.0f) : 1.0f;
        paint_.round(-8, 211, 8 + 296 * share, 7, 3, battle_->isTurnAlarming() ? RED : BRAND);
    }

    drawRoster();
    for (const auto& effect : battle_->effects()) drawEffect(effect);
    paint_.setAlpha(1.0f);
    drawBanners();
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
        const float arrival = 1 - easeOut(card.animT), left = x + CARD_LEFT + card.slide * std::fabs(card.slide) * HALF;
        const float height = CARD_WIDTH * 0.3f, y = CARD_TOP + offset - arrival * 10;
        paint_.setDepth(0.25f + i * 0.05f + arrival * 0.6f);
        // Fog hides a card until it lifts.
        const float seen = card.cover == CardCover::Closed ? 0 : card.cover == CardCover::Opening ? easeIn(card.coverMs / 500) : 1;
        if (seen > 0) {
            paint_.setAlpha(card.animT * seen);
            drawItemBubble(left, y, CARD_WIDTH, *card.model, display, card.disguised, arrival * (side == Side::Left ? -80 : 80));
        }
        if (card.former && card.formerMs < 750) {
            paint_.setAlpha(1 - easeIn(card.formerMs / 750));
            drawItemBubble(left, y, CARD_WIDTH, *card.former, {}, true);
        }
        if (card.cover != CardCover::None) {
            paint_.setAlpha(1 - (card.cover == CardCover::Opening ? seen : 0));
            paint_.round(left, y, CARD_WIDTH, height, 4, FOG);
        }
        if (card.glow != CardGlow::None) {
            const bool isPulse = card.glow == CardGlow::Pulse;
            const float t = card.glowMs / (isPulse ? 1000 : 500);
            paint_.setAlpha(std::clamp(1 - std::fabs(2 * t - 1), 0.0f, 1.0f));
            paint_.round(left, y, CARD_WIDTH, height, 4, isPulse ? itemColor(*card.model) : PAGE);
        }
        paint_.setAlpha(1.0f);
    }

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
    paint_.setDepth(-0.2f);
    float y = 24 + std::max(0.0f, (216 - step * fighters.size()) / 2);
    for (const auto& fighter : fighters) {
        const TeamLook& team = teamLook(fighter.team);
        const float x = ROSTER_LEFT, w = ROSTER_WIDTH, small = std::min(9.0f, line * 0.62f), large = std::min(13.0f, line * 0.86f);
        paint_.framed(x, y, w + 12, h, std::min(9.0f, line), team.ground, team.line, 1, 5);
        paint_.icon(team.icon, x + 4, y + (line - 8) / 2 + 1, 8, team.line);
        paint_.setAlpha(fighter.dead ? 0.4f : 1.0f);
        float room = w - 14;
        if (!fighter.guardian.empty()) {
            paint_.sprite("guardians/small/" + fighter.guardian, x + w - 21, y - 1, 22, 17.6f);
            room -= 20;
        }
        paint_.text(fighter.shownName(), x + 13, y + 1, room, line, {std::min(15.0f, line * 0.9f), fighter.dead ? TEXT : nameColor(fighter), true, Align::Center});
        if (isRated && fighter.hasRating) {
            paint_.text(std::to_string(fighter.rating), x + 6, y + line, 40, line - 1, {large, BLUE, true, Align::Center});
            paint_.text((fighter.ratingGain > 0 ? "+" : "") + std::to_string(fighter.ratingGain), x + 48, y + line, 32, line - 1,
                        {large, fighter.ratingGain > 0 ? GREEN_BRIGHT : fighter.ratingGain < 0 ? RED_DARK : TEXT, true, Align::Center});
        } else {
            const std::pair<const char*, int> stats[] = {{"hp", fighter.stats.hp}, {"mp", fighter.stats.mp}, {"cp", fighter.stats.cp}};
            for (int i = 0; i < 3; ++i) {
                static const float lefts[] = {4, 33, 63};
                paint_.text(i18n_.game(stats[i].first), x + lefts[i], y + line, 13, line - 1, {small, SLATE, true});
                paint_.text(std::to_string(stats[i].second), x + lefts[i] + (i == 2 ? 7 : 13), y + line, 15, line - 1, {large, TEXT, true, Align::Right});
            }
        }
        paint_.setAlpha(1.0f);
        float left = x + 1;
        for (const auto& curse : fighter.curses) {
            paint_.sprite("curses/small/" + curse, left, y + h - 7, 15, 15);
            left += 13;
        }
        if (fighter.isHidden()) paint_.round(x, y, w + 12, h, std::min(9.0f, line), FOG, 5);
        if (fighter.confusionCount > 0) {
            paint_.rect(x + 6, y, w, 2, ORANGE);
            paint_.rect(x + 6, y + h - 2, w, 2, ORANGE);
            paint_.rect(x, y + 6, 2, h - 12, ORANGE);
        }
        y += step;
    }
}

void App::drawEffect(const PlayingEffect& effect) {
    const float x = 13 + sideX(effect.side), w = 126, h = 72, radius = 12, ms = effect.elapsedMs;
    auto word = [&](const std::string& key) { return i18n_.effect(key); };
    auto curseCard = [&](const std::string& curse, float y) {
        paint_.round(x, y, w, h, radius, curseGround(curse));
        paint_.sprite("curses/medium/" + curse, x + w / 2 - 16, y + 2, 32, 32);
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
        const float y = effectY(130) - 75 * (1 - easeOut(ms / 300));
        paint_.round(x, y, w, h, radius, effect.isDark ? rgb(0xaa55cc) : TEXT);
        paint_.text(std::to_string(effect.amount), x + 8, y + 4, w - 16, 42, {42, RED_DARK, true, Align::Center, NEUTRAL});
        paint_.text(word("damage"), x + 10, y + 46, w - 20, 22, {18, RED_DARK, true, Align::Right, NEUTRAL});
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
        paint_.setDepth(0.3f + 0.5f * seen);
        paint_.standing("guardians/large/" + effect.guardian, left, y, 142, 142, 0);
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
    if (board.banner == "opening") {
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
