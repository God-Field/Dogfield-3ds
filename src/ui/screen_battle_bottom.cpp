#include "app.hpp"
#include <algorithm>
#include <cmath>
#include <vector>
#include "game/rules_engine.hpp"
#include "theme.hpp"

// The bottom screen of a battle: the hand, and what the player does with it.
namespace gf {

using namespace theme;

static constexpr float ACTIONS_TOP = 194, ACTIONS_HEIGHT = 42, SLIDE_MS = 300, LIFT_MS = 90;
static float easeOut(float t) { t = 1 - std::clamp(t, 0.0f, 1.0f); return 1 - t * t * t; }
// The discard card is a button of its own, always in the corner.
static constexpr float DISCARD_LEFT = 4, DISCARD_SIZE = 42;

/**
 * Up to ten cards are large. More make them smaller: a full hand of 18 fills three rows.
 * A room can allow up to 99 cards, for which they shrink further, and lose their labels in the end.
 */
struct HandGrid { int columns; float size, label, stepX, stepY, left, top; };
static HandGrid gridFor(int count) {
    if (count <= 10) return {5, 61, 14, 63, 80, 3.5f, 28};
    if (count <= 12) return {6, 52, 14, 53, 70, 1.5f, 42};
    if (count <= 21) return {7, 42, 11, 45, 54, 4, 27};
    if (count <= 36) return {9, 29, 10, 35, 40, 5, 27};
    if (count <= 65) return {13, 22, 9, 24, 32, 5, 27};
    return {15, 19, 0, 21, 20, 3, 27};
}

void App::leaveBattle() {
    audio_.play("click");
    if (battle_->canAbandon()) sheet_ = Sheet::Abandon;
    else if (isCupGame()) openCupRoom(cup_.hub);
    else leaveRoom();
}

void App::submitCommand() {
    if (!battle_->isOwnTurn()) return;
    std::string alert;
    const auto command = battle_->buildSubmitCommand(alert);
    if (command) {
        exchangeOpen_ = false;
        sendRoomAction("submit-command", {{"command", *command}});
    } else if (!alert.empty()) {
        setStatus(i18n_.alert(alert), 2200.0f);
    }
}

void App::answerOffer(bool isBuying) {
    if (!battle_->isOwnTurn()) return;
    sendRoomAction("submit-command", {{"command", battle_->buildPurchaseCommand(isBuying)}});
}

bool App::canPlayAgain() const {
    const bool isOwner = !roomState_.users.empty() && roomState_.users[0].userId == net_.userId();
    return battle_->isOver() && !isCupGame() && page_ == Page::Room && roomMode_ != "duel" && (!roomIsPrivate_ || isOwner);
}

void App::playAgain() {
    audio_.play("click");
    sendRoomAction("reset-game");
}

void App::aimAtNextEnemy(int step) {
    const auto enemies = battle_->aimTargets();
    if (enemies.empty() || battle_->command().phase != CommandPhase::Attack) return;
    const int count = static_cast<int>(enemies.size());
    int at = -1;
    for (int i = 0; i < count; ++i) if (enemies[i]->id == battle_->command().aimPlayerId) at = i;
    battle_->aimAt(enemies[at < 0 ? (step > 0 ? 0 : count - 1) : (at + step + count) % count]->id);
}

void App::toggleCard(int slot) {
    selectedHandCursor_ = slot;
    const bool isTrade = slot == static_cast<int>(battle_->hand().size());
    battle_->toggleHandCard(isTrade ? -1 : slot);
    exchangeOpen_ = battle_->command().exchange.has_value();
}

void App::updateBattle(float) {
    if (input_.pressed(KEY_Y)) return openBible();
    if (input_.pressed(KEY_START)) return leaveBattle();

    if (exchangeOpen_) {
        updateFocus(161, 76, KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT, true);
        if (input_.pressed(KEY_X)) submitCommand();
        if (input_.pressed(KEY_B) && !battle_->command().chosenIndices.empty()) toggleCard(selectedHandCursor_);
        return;
    }
    if (input_.pressed(KEY_ZL)) battleTab_ = BattleTab::Hand;
    else if (input_.pressed(KEY_ZR)) battleTab_ = battleTab_ == BattleTab::Roster && roomIsPrivate_ ? BattleTab::Chat : BattleTab::Roster;
    if (input_.pressed(KEY_L)) aimAtNextEnemy(-1);
    if (input_.pressed(KEY_R)) aimAtNextEnemy(1);

    if (battleTab_ == BattleTab::Chat) {
        // The Circle Pad scrolls, and the D-pad goes through the buttons.
        const float pad = std::abs(input_.circle.dy) > 20 ? input_.circle.dy * frameMs_ * 0.0015f : 0.0f;
        chatScroll_ = std::max(0.0f, chatScroll_ + input_.dragDy + pad);
        updateFocus(157, 224, KEY_DUP | KEY_DDOWN | KEY_DLEFT | KEY_DRIGHT);
    } else if (battleTab_ == BattleTab::Roster) {
        updateFocus(160, 40);
    }
    if (battleTab_ != BattleTab::Hand) {
        if (input_.pressed(KEY_B)) {
            audio_.play("click");
            battleTab_ = BattleTab::Hand;
        }
        return;
    }

    if (input_.pressed(KEY_B) && (!battle_->self() || (battle_->isOver() && isCupGame()))) return leaveBattle();

    const int count = static_cast<int>(battle_->hand().size()) + (battle_->tradeCard() ? 1 : 0);
    if (count > 0) {
        const int cards = static_cast<int>(battle_->hand().size()), columns = gridFor(cards).columns;
        int& cursor = selectedHandCursor_;
        cursor = std::clamp(cursor, 0, count - 1);
        if (input_.pressed(KEY_RIGHT)) cursor = (cursor + 1) % count;
        if (input_.pressed(KEY_LEFT)) cursor = (cursor + count - 1) % count;
        // The discard card lies below the last row.
        if (input_.pressed(KEY_DOWN)) cursor = cursor + columns < cards ? cursor + columns : cards < count ? cards : cursor;
        else if (input_.pressed(KEY_UP)) cursor = cursor == cards ? std::max(0, cards - 1) : cursor >= columns ? cursor - columns : cursor;
        if (input_.pressed(KEY_A)) toggleCard(cursor);
    }
    if (input_.pressed(KEY_X)) {
        if (battle_->isOver() && isCupGame()) readyForCup();
        else if (canPlayAgain()) playAgain();
        else if (battle_->command().phase == CommandPhase::Purchase) answerOffer(true);
        else submitCommand();
    }
    if (input_.pressed(KEY_B) && battle_->command().phase == CommandPhase::Purchase) answerOffer(false);
}

void App::renderBottomBattle() {
    drawBattleBackdrop(true);
    // Whoever only watches has no hand, and sees how everybody stands instead.
    if (battleTab_ == BattleTab::Hand && !battle_->self() && !canPlayAgain()) {
        drawWideRoster();
    } else if (battleTab_ == BattleTab::Hand) {
        drawHand();
        if (exchangeOpen_ && battle_->command().exchange) drawExchange();
        drawActions();
    } else if (battleTab_ == BattleTab::Roster) {
        drawWideRoster();
    } else if (battleTab_ == BattleTab::Chat) {
        drawChat();
    } else if (cup_.cup) {
        const auto note = cupNote(false);
        if (note) drawCupNote(60, 25, 200, 34, *note);
        drawBracket(4, note ? 60 : 26, 312, note ? 178 : 212);
    }
    drawBattleBar();
}

void App::drawBattleBar() {
    paint_.rect(0, 0, 320, 22, BRAND);
    if (drawBarButton(4, 2, 44, "back")) return leaveBattle();
    // The roster, and the messages of a private room, open in place of the hand.
    auto toggle = [&](BattleTab tab, float x, const std::string& icon) {
        const bool isOpen = battleTab_ == tab;
        if (!drawBarButton(x, 2, 44, icon, "", isOpen)) return;
        audio_.play("click");
        battleTab_ = isOpen ? BattleTab::Hand : tab;
    };
    toggle(BattleTab::Roster, 60, "users");
    if (roomIsPrivate_) toggle(BattleTab::Chat, 110, "chat-all");
    if (isCupGame() && cup_.cup) toggle(BattleTab::Bracket, 160, "ranking");
    else if (battleTab_ == BattleTab::Bracket) battleTab_ = BattleTab::Hand;
    if (drawBarButton(236, 2, 80, "reference", i18n_.reference("reference"))) openBible();
}

App::HandLabel App::handLabel(const HandCard& card, bool isTrade) const {
    const ItemDefinition& item = *card.shown();
    const auto& command = battle_->command();
    const auto& hand = battle_->hand();
    const bool isChoosing = battle_->isOwnTurn() && command.phase != CommandPhase::Purchase;
    std::vector<const ItemDefinition*> chosen;
    for (int index : command.chosenIndices) {
        const HandCard* other = index == -1 ? (battle_->tradeCard() ? &*battle_->tradeCard() : nullptr) : index < static_cast<int>(hand.size()) ? &hand[index] : nullptr;
        if (other && other->shown()) chosen.push_back(other->shown());
    }
    const uint32_t ink = itemColor(item);
    auto fill = [&](const char* key, const char* field, int value) { return fillField(i18n_.game(key), field, std::to_string(value)); };

    if (isChoosing && !chosen.empty() && chosen[0]->ability == "sell") {
        return item.price > 0 ? HandLabel{fill("priceCP", "price", item.price), TEXT, YELLOW_PALE} : HandLabel{};
    }
    if (item.ability == "cutCost" && getCommandDiscardMode(isChoosing, chosen) && chosen[0] != &item) return {i18n_.game("cutCost"), LAVENDER, PERIWINKLE};

    const bool isPlain = item.category == "weapons" || item.category == "miracles";
    const int index = isTrade ? -1 : static_cast<int>(&card - hand.data());
    if (isChoosing && battle_->canChooseHandCard(index)) {
        if (command.phase == CommandPhase::Defense) {
            if (command.incoming && !command.incoming->items.empty()) {
                const DefensePanel answer = makeDefensePanel({&item}, *command.incoming);
                if (!answer.response.empty()) {
                    const PanelLook look = lookOfDefensePanel(answer, i18n_);
                    return {look.text, look.fgColor, look.bgColor};
                }
            }
            if (isPlain && item.defense > 0) return {fill("def", "def", item.defense), ink, MINT_PALE};
        } else if ((item.category == "armor" || item.category == "sundries") && item.attack > 0 && battle_->board().attackPanel && battle_->board().attackPanel->canHurt()) {
            return {i18n_.formatAttackSummary(item.attack, 0, item.isPlusAttack), ink, MINT_PALE};
        }
    }
    if (isPlain) return item.attack > 0 ? HandLabel{i18n_.formatAttackSummary(item.attack, item.hitRate, item.isPlusAttack), ink, MINT_PALE} : HandLabel{};
    return item.category == "armor" && item.defense > 0 ? HandLabel{fill("def", "def", item.defense), ink, MINT_PALE} : HandLabel{};
}

void App::drawHandCard(const HandCard& card, bool isTrade, float x, float y, float size, float labelHeight, bool isFocused, bool isDisabled) {
    // Gifts lie under two flaps, which open upwards and downwards.
    auto flaps = [&](float open) {
        const float half = size / 2, height = half * (1 - open);
        if (height < 3) return;
        for (float top : {y, y + size - height}) {
            paint_.rect(x, top, size, height, PAGE);
            paint_.framed(x + 1, top + 1, size - 2, height - 2, 0, PAGE, MINT_PALE, 1);
        }
    };
    if (isFocused) {
        // The dark edge parts the outline from cards and backgrounds of the same color.
        paint_.rect(x - 3, y - 3, size + 6, size + 6, INK);
        paint_.rect(x - 2, y - 2, size + 4, size + 4, selectionColor());
    }
    if (!card.model) return flaps(0);

    const bool isClosed = card.cover == CardCover::Closed, isOpening = card.cover == CardCover::Opening;
    if (!isClosed && !isOpening) {
        const HandLabel label = handLabel(card, isTrade);
        if (labelHeight > 0 && !label.text.empty()) {
            paint_.round(x, y + size, size, labelHeight, 5, label.ground, 12);
            paint_.text(label.text, x + 1, y + size, size - 2, labelHeight - 1, {labelHeight, label.color, true, Align::Center});
        }
    }
    drawItemArt(*(card.isWaking ? card.model : card.shown()), x, y, size);
    // A dream fades when it ends.
    if (card.fake && !card.isWaking) paint_.sprite("items/fake", x, y, size, size, 0.5f);
    if (isDisabled) paint_.rect(x, y, size, size, HALF_BLACK);
    if (card.used) {
        const float badge = size * 0.3f;
        paint_.round(x + size - badge - 1, y + 1, badge, badge, 4, PAGE);
        paint_.icon("icons/selection", x + size - badge, y + 2, badge - 2, MINT_PALE);
    }
    if (card.isChosen) {
        const float edge = std::round(size * 0.07f);
        paint_.rect(x, y, size, edge, MINT_PALE);
        paint_.rect(x, y + size - edge, size, edge, MINT_PALE);
        paint_.rect(x, y, edge, size, MINT_PALE);
        paint_.rect(x + size - edge, y, edge, size, MINT_PALE);
    }
    if (isClosed) flaps(0);
    else if (isOpening) {
        float& age = giftOpenings_[card.key];
        age += frameMs_;
        flaps(std::min(1.0f, age / 250.0f));
    } else {
        giftOpenings_.erase(card.key);
    }
}

int App::slotAt(float x, float y) const {
    const int count = static_cast<int>(battle_->hand().size());
    if (battle_->tradeCard() && page_ != Page::Replay && x >= DISCARD_LEFT && x <= DISCARD_LEFT + DISCARD_SIZE && y >= ACTIONS_TOP && y <= ACTIONS_TOP + DISCARD_SIZE) return count;
    const HandGrid grid = gridFor(count);
    for (int i = 0; i < count; ++i) {
        const float left = grid.left + (i % grid.columns) * grid.stepX, top = grid.top + (i / grid.columns) * grid.stepY;
        if (x >= left && x <= left + grid.size && y >= top && y <= top + grid.size + grid.label) return i;
    }
    return -1;
}

/** Every card slides to its place, for example when the hand is sorted after a gift. */
void App::moveHand() {
    const auto& hand = battle_->hand();
    const HandGrid grid = gridFor(static_cast<int>(hand.size()));
    for (auto& [key, motion] : handMotions_) motion.isSeen = false;
    for (size_t i = 0; i < hand.size(); ++i) {
        const int column = static_cast<int>(i) % grid.columns, row = static_cast<int>(i) / grid.columns;
        const float x = grid.left + column * grid.stepX, y = grid.top + row * grid.stepY;
        auto [found, isNew] = handMotions_.try_emplace(hand[i].key);
        HandMotion& motion = found->second;
        motion.isSeen = true;
        if (isNew) {
            motion = {x, y, grid.size, x, y, grid.size, SLIDE_MS, 0, true};
            continue;
        }
        motion.moveMs = std::min(SLIDE_MS, motion.moveMs + frameMs_);
        motion.ageMs += frameMs_;
        if (motion.toX == x && motion.toY == y && motion.toSize == grid.size) continue;
        // A card sent elsewhere on its way goes on from where it is.
        const float way = easeOut(motion.moveMs / SLIDE_MS);
        motion.fromX += (motion.toX - motion.fromX) * way;
        motion.fromY += (motion.toY - motion.fromY) * way;
        motion.fromSize += (motion.toSize - motion.fromSize) * way;
        motion.toX = x;
        motion.toY = y;
        motion.toSize = grid.size;
        motion.moveMs = 0;
    }
    std::erase_if(handMotions_, [](const auto& entry) { return !entry.second.isSeen; });
}

void App::drawHand() {
    if (!battle_->hasStarted() || !battle_->self()) return;
    const auto& hand = battle_->hand();
    const auto& trade = battle_->tradeCard();
    const int count = static_cast<int>(hand.size()) + (trade ? 1 : 0);
    const HandGrid grid = gridFor(static_cast<int>(hand.size()));
    moveHand();
    // Moving cards pass over those that stay. The one under the cursor comes last, so that its frame stays whole.
    const int focused = std::clamp(selectedHandCursor_, 0, std::max(0, count - 1));
    std::vector<int> order;
    auto isMoving = [&](int i) { return i < static_cast<int>(hand.size()) && handMotions_.at(hand[i].key).moveMs < SLIDE_MS; };
    for (bool moving : {false, true}) for (int i = 0; i < count; ++i) if (i != focused && isMoving(i) == moving) order.push_back(i);
    if (count > 0) order.push_back(focused);
    for (int i : order) {
        const bool isTrade = i == static_cast<int>(hand.size());
        const HandCard& card = isTrade ? *trade : hand[i];
        const auto phase = battle_->command().phase;
        const bool isChoosing = battle_->isOwnTurn() && (phase == CommandPhase::Attack || phase == CommandPhase::Defense);
        const bool isDisabled = isChoosing && !battle_->canChooseHandCard(isTrade ? -1 : i);
        const bool isFocused = i == selectedHandCursor_ && (page_ != Page::Replay || heldSlot_ >= 0);
        if (isTrade && (exchangeOpen_ || page_ == Page::Replay)) continue; // something else lies there
        if (isTrade) {
            drawHandCard(card, true, DISCARD_LEFT, ACTIONS_TOP, DISCARD_SIZE, 0, isFocused, isDisabled);
            continue;
        }
        HandMotion& motion = handMotions_.at(card.key);
        const float way = easeOut(motion.moveMs / SLIDE_MS);
        float x = motion.fromX + (motion.toX - motion.fromX) * way, y = motion.fromY + (motion.toY - motion.fromY) * way;
        float size = motion.fromSize + (motion.toSize - motion.fromSize) * way;
        // A new place drops in from above. A gift swells a little while it opens.
        const float drop = 1 - easeOut(motion.ageMs / SLIDE_MS);
        y -= drop * 26;
        const auto opening = card.cover == CardCover::Opening ? giftOpenings_.find(card.key) : giftOpenings_.end();
        const float swell = opening == giftOpenings_.end() ? 0 : std::sin(std::min(1.0f, opening->second / 250) * static_cast<float>(M_PI)) * 0.14f;
        // The one under the cursor stands out from the others.
        motion.lift = std::clamp(motion.lift + (isFocused ? frameMs_ : -frameMs_) / LIFT_MS, 0.0f, 1.0f);
        const float grown = size * (1 + swell - drop * 0.4f) + std::round(size * 0.06f) * 2 * easeOut(motion.lift);
        const float left = std::clamp(x + (size - grown) / 2, 3.0f, 317 - grown);
        drawHandCard(card, false, left, y + (size - grown) / 2, grown, grid.label, isFocused, isDisabled);
    }

    // Sliding over the cards reads them, and so does holding one. A short tap chooses.
    if (exchangeOpen_ || areTapsBlocked_) {
        heldSlot_ = -1;
    } else if (input_.touchDown) {
        heldSlot_ = slotAt(input_.touchX, input_.touchY);
        heldSlotMs_ = 0.0f;
        hasSlid_ = false;
        if (heldSlot_ >= 0) selectedHandCursor_ = heldSlot_;
    } else if (heldSlot_ >= 0 && input_.touchHeld) {
        heldSlotMs_ += frameMs_;
        const int slot = slotAt(input_.touchX, input_.touchY);
        if (slot >= 0 && slot != heldSlot_) hasSlid_ = true;
        if (slot >= 0 && hasSlid_) selectedHandCursor_ = slot;
    } else if (heldSlot_ >= 0) {
        const int slot = heldSlot_;
        heldSlot_ = -1;
        if (!hasSlid_ && heldSlotMs_ < 450 && slot < count && page_ != Page::Replay) toggleCard(slot);
    }
}

void App::drawActions() {
    const auto& hand = battle_->hand();
    const auto& trade = battle_->tradeCard();
    const auto& command = battle_->command();
    const auto& board = battle_->board();
    // The time of this turn
    if (battle_->isOwnTurn()) {
        const float total = battle_->turnTotalMs(), share = total > 0.0f ? std::clamp(battle_->turnRemainingMs() / total, 0.0f, 1.0f) : 1.0f;
        paint_.rect(0, ACTIONS_TOP - 6, 320 * share, 4, battle_->isTurnAlarming() ? RED : BRAND);
    }

    float left = 4, width = 312;
    if (battle_->isOver() && isCupGame()) return drawCupActions(left, ACTIONS_TOP, width, ACTIONS_HEIGHT);
    if (battle_->isOver() && hasReplays() && !roomState_.replayId.empty()) {
        // What just happened, once more
        const bool isAlone = !canPlayAgain();
        const float w = isAlone ? width : 104;
        const std::string label = loadingReplay_.empty() ? i18n_.text("mod:replays", "watchAgain") : std::string(1 + static_cast<int>(timeSec_ * 2) % 3, '.');
        if (drawPlateButton(left, ACTIONS_TOP, w, ACTIONS_HEIGHT, label, 20, BRAND, MINT)) {
            audio_.play("click");
            return loadReplay(roomState_.replayId, battle_->self() ? battle_->self()->id : 0, roomId_);
        }
        if (isAlone) return;
        left += w + 6;
        width -= w + 6;
    }
    if (canPlayAgain()) {
        if (drawMainAction(left, ACTIONS_TOP, width, ACTIONS_HEIGHT, i18n_.game("resetGame"), true)) playAgain();
        return;
    }
    if (!battle_->isOwnTurn()) {
        // Meanwhile, the card under the cursor explains what its picture does not say.
        const bool isCard = selectedHandCursor_ >= 0 && selectedHandCursor_ < static_cast<int>(hand.size());
        const HandCard* card = isCard ? &hand[selectedHandCursor_] : nullptr;
        if (card && card->cover == CardCover::None && card->shown()) drawCardNote(left, ACTIONS_TOP, width, ACTIONS_HEIGHT, *card->shown());
        return;
    }

    if (command.phase == CommandPhase::Purchase) {
        for (int i = 0; i < 2; ++i) {
            const bool isBuying = i == 0;
            if (drawPlateButton(left + i * 158, ACTIONS_TOP, 154, ACTIONS_HEIGHT, i18n_.game(isBuying ? "doBuy" : "doNotBuy"), 24, ROSE, CREAM)) return answerOffer(isBuying);
        }
        return;
    }

    // Left: the discard card and the possible targets. Right: the sum of the chosen cards, which sends them when it is pressed.
    const bool isAttack = command.phase == CommandPhase::Attack, isAiming = isAttack && (command.aimPlayerId != 0 || battle_->canReachTheDead());
    const float submit = !trade ? left : isAiming ? 196 : 52, submitWidth = 316 - submit;
    if (exchangeOpen_ && !command.chosenIndices.empty()) {
        paint_.framed(DISCARD_LEFT, ACTIONS_TOP, DISCARD_SIZE, DISCARD_SIZE, 10, MINT, BRAND, 2);
        paint_.icon("icons/back", DISCARD_LEFT + 9, ACTIONS_TOP + 9, 24, BRAND);
        // Taking the card back closes the exchange.
        if (press(DISCARD_LEFT, ACTIONS_TOP, DISCARD_SIZE, DISCARD_SIZE, 10)) return toggleCard(selectedHandCursor_);
    }
    if (isAiming) drawTargets(52, ACTIONS_TOP, 140, ACTIONS_HEIGHT);
    PanelLook look;
    if (isAttack && board.attackPanel) look = lookOfAttackPanel(*board.attackPanel, i18n_);
    if (!isAttack && board.defensePanel) look = lookOfDefensePanel(*board.defensePanel, i18n_);
    if (!look.valid) {
        // Cards without a sum: the name of the first one
        const int first = command.chosenIndices.empty() ? -2 : command.chosenIndices[0];
        const HandCard* card = first == -1 ? (trade ? &*trade : nullptr) : first >= 0 && first < static_cast<int>(hand.size()) ? &hand[first] : nullptr;
        if (!card || !card->shown()) return;
        look.valid = look.isFramed = true;
        look.text = card->shown()->name;
        look.fgColor = itemColor(*card->shown());
        look.bgColor = MINT_PALE;
    }
    drawPanel(submit, ACTIONS_TOP, submitWidth, ACTIONS_HEIGHT, look);
    if (press(submit, ACTIONS_TOP, submitWidth, ACTIONS_HEIGHT, 10)) submitCommand();
}

/** Everybody who can be aimed at, for a tap. */
void App::drawTargets(float x, float y, float w, float h) {
    const Fighter* self = battle_->self();
    std::vector<const Fighter*> fighters;
    // In fog, nobody can tell the enemies apart: one button stands for all of them.
    const bool isBlind = battle_->isAimBlind();
    const Fighter* unknown = nullptr;
    for (const auto& fighter : battle_->fighters()) {
        if (!battle_->canAimAt(fighter)) continue;
        if (isBlind && fighter.isHidden()) {
            if (unknown) continue;
            unknown = &fighter;
        }
        fighters.push_back(&fighter);
    }
    // Nine do not fit. The large roster still has oneself then.
    if (fighters.size() > 8 && self) std::erase_if(fighters, [&](const Fighter* fighter) { return fighter->id == self->id; });
    const int count = static_cast<int>(fighters.size()), rows = 2, columns = std::max(1, (count + rows - 1) / rows);
    const float gap = 3, chipWidth = (w - gap * (columns - 1)) / columns, chipHeight = (h - gap) / rows;
    for (int i = 0; i < count; ++i) {
        const Fighter& fighter = *fighters[i];
        const TeamLook& team = teamLook(fighter.team);
        const float left = x + (i % columns) * (chipWidth + gap), top = y + (i / columns) * (chipHeight + gap);
        const bool isAimed = battle_->isAimedAt(fighter);
        if (&fighter == unknown) {
            paint_.framed(left, top, chipWidth, chipHeight, 7, PERIWINKLE, isAimed ? selectionColor() : INDIGO, isAimed ? 2 : 1);
            paint_.text("?", left + 4, top, chipWidth - 8, chipHeight, {17, LAVENDER, true, Align::Center});
            if (!press(left, top, chipWidth, chipHeight, 7)) continue;
            if (!isAimed) battle_->aimAt(battle_->aimTargets()[0]->id);
            return;
        }
        paint_.framed(left, top, chipWidth, chipHeight, 7, team.ground, isAimed ? selectionColor() : team.line, isAimed ? 2 : 1);
        paint_.text(fighter.shownName(), left + 4, top, chipWidth - 8, chipHeight, {14, nameColor(fighter), true, Align::Center});
        if (fighter.isHidden()) paint_.round(left, top, chipWidth, chipHeight, 7, FOG);
        if (press(left, top, chipWidth, chipHeight, 7)) return battle_->aimAt(fighter.id);
    }
}

/**
 * A card in words, as plates in a frame like on the cards themselves: name and kind, what it does, and what it costs.
 * Its picture, and its attack or defense, are on the hand already.
 */
void App::drawCardNote(float x, float y, float w, float h, const ItemDefinition& item) {
    const uint32_t color = itemColor(item);
    const ItemSummary words = summarizeItem(item, i18n_);
    const std::string kind = i18n_.reference(item.shownCategory());
    const bool isOnHand = item.attack > 0 || (item.category == "armor" && item.defense > 0) || words.primary.empty();
    const std::string& about = !words.markup.empty() ? words.markup : words.secondary;
    const bool hasEnd = item.price > 0 || item.cost > 0, hasMiddle = !isOnHand || !about.empty();
    const float pad = 3, gap = 2, end = hasEnd ? 46 : 0, inner = w - 2 * pad - (hasEnd ? end + gap : 0);
    const float top = y + pad, height = h - 2 * pad, nameWidth = hasMiddle ? 122 : inner;
    auto plate = [&](float left, float width, uint32_t ground) { paint_.round(left, top, width, height, 5, ground); };

    paint_.round(x, y, w, h, 8, PAGE);
    float left = x + pad;
    plate(left, nameWidth, MINT_PALE);
    paint_.text(item.name, left + 5, top + 1, nameWidth - 10, 20, {17, color, true, Align::Center});
    const float tag = std::min(nameWidth - 12, paint_.width(kind, 11, true) + 16);
    paint_.round(left + (nameWidth - tag) / 2, top + 21, tag, 13, 6, color);
    paint_.text(kind, left + (nameWidth - tag) / 2 + 5, top + 21, tag - 10, 13, {11, MINT, true, Align::Center});
    left += nameWidth + gap;

    if (hasMiddle) {
        const float room = inner - nameWidth - gap;
        plate(left, room, CREAM);
        const float line = isOnHand ? 0 : about.empty() ? height : 16;
        if (!isOnHand) paint_.text(words.primary, left + 6, top + (about.empty() ? 0 : 1), room - 12, line, {15, color, true, Align::Center});
        if (!about.empty()) paint_.paragraph(about, left + 6, top + line, room - 12, height - line, {isOnHand ? 13.0f : 12.0f, TEXT, false, Align::Center}, 1.0f, true);
        left += room + gap;
    }

    if (item.price > 0) {
        plate(left, end, MINT_PALE);
        paint_.framed(left + (end - 34) / 2, top + 1, 34, 34, 17, YELLOW_PALE, KHAKI, 2);
        paint_.text(fillField(i18n_.game("priceCP"), "price", std::to_string(item.price)), left + (end - 28) / 2, top + 1, 28, 34, {16, TEXT, true, Align::Center});
    } else if (item.cost > 0) {
        plate(left, end, PERIWINKLE);
        paint_.text(i18n_.game("cost"), left + 3, top + 3, end - 6, 13, {11, LAVENDER, false, Align::Center});
        paint_.text(fillField(i18n_.game("costMP"), "mp", std::to_string(item.cost)), left + 3, top + 16, end - 6, 17, {15, LAVENDER, true, Align::Center});
    }
}

void App::drawExchange() {
    const StatValues values = *battle_->command().exchange;
    paint_.rect(0, 22, 320, ACTIONS_TOP - 28, DIM);
    const TeamLook& team = teamLook(battle_->self() ? battle_->self()->team : 0);
    // The values in the middle, and what changes them above and below
    paint_.framed(30, 94, 260, 30, 15, team.ground, team.line, 1, 5);
    const std::pair<const char*, int> stats[] = {{"hp", values.hp}, {"mp", values.mp}, {"cp", values.cp}};
    for (int i = 0; i < 3; ++i) {
        paint_.text(i18n_.game(stats[i].first), 42 + i * 82, 94, 26, 30, {17, SLATE, true});
        paint_.text(std::to_string(stats[i].second), 62 + i * 82, 94, 46, 30, {23, TEXT, true, Align::Right});
    }
    static const int amounts[] = {10, 1, -1, -10};
    static const float tops[] = {30, 62, 127, 159};
    const Rules rules = roomRules();
    for (int column = 0; column < 2; ++column) {
        const bool isMp = column == 0;
        for (int i = 0; i < 4; ++i) {
            const float x = 122 + column * 86, y = tops[i];
            const std::string label = (amounts[i] > 0 ? "+" : "") + std::to_string(amounts[i]);
            const bool isEnabled = isStatTransferEnabled(values.hp, isMp ? values.mp : values.cp, amounts[i], rules.maxHp, isMp ? rules.maxMp : rules.maxCp);
            const bool isPressed = drawPlateButton(x, y, 78, 28, label, 20, OLIVE_BRIGHT, AMBER_PALE);
            if (!isEnabled) paint_.round(x, y, 78, 28, 9, HALF_BLACK);
            else if (isPressed) return battle_->changeExchange(isMp, amounts[i]);
        }
    }
}

void App::drawWideRoster() {
    // One row per prophet, as beside the board of the original. A tap aims.
    const auto& fighters = battle_->fighters();
    if (fighters.empty()) return;
    const bool isReplay = page_ == Page::Replay; // whose buttons need some of the room
    const float step = std::min(40.0f, (isReplay ? 164.0f : 184.0f) / fighters.size()), h = step - 4;
    float y = 26;
    for (const auto& fighter : fighters) {
        const TeamLook& team = teamLook(fighter.team);
        const float x = 8, name = 122, w = 304, size = std::min(17.0f, h * 0.62f);
        const bool isAimed = battle_->isAimedAt(fighter);
        const float fog = fogAround(fighter.id);
        if (isAimed) drawFocus(x, y, w, h, std::min(12.0f, h / 2));
        paint_.framed(x, y, w, h, std::min(12.0f, h / 2), team.ground, team.line, 1, 5);
        paint_.icon(team.icon, x + 6, y + (h - 12) / 2, 12, team.line);
        paint_.setAlpha(fighter.dead ? 0.4f : 1.0f);
        paint_.text(fighter.shownName(), x + 22, y, name - 24, h, {size, fighter.dead ? TEXT : nameColor(fighter), true, Align::Center});
        if (areMiraclesShown_ && !isReplay) {
            const int count = static_cast<int>(fighter.usedMiracles.size());
            const float art = h - 2, room = w - name - art, gap = count > 1 ? std::min(art, room / (count - 1)) : art;
            for (int i = 0; i < count; ++i) drawItemArt(*fighter.usedMiracles[i], x + name + i * gap, y + 1, art);
        } else if (fog < 1) {
            // Behind fog, only the name is left.
            paint_.setAlpha((fighter.dead ? 0.4f : 1.0f) * (1 - fog));
            const std::pair<const char*, int> stats[] = {{"hp", fighter.stats.hp}, {"mp", fighter.stats.mp}, {"cp", fighter.stats.cp}};
            const bool hasCurses = !fighter.curses.empty();
            for (int i = 0; i < 3; ++i) {
                const float left = x + name + i * 46, height = hasCurses ? h * 0.62f : h;
                paint_.text(i18n_.game(stats[i].first), left, y, 18, height, {size * 0.7f, SLATE, true});
                paint_.text(std::to_string(stats[i].second), left + 13, y, 25, height, {size, TEXT, true, Align::Right});
            }
            for (size_t i = 0; i < fighter.curses.size(); ++i) drawArt("curses/small/" + fighter.curses[i], i18n_.curseName(fighter.curses[i]), curseColor(fighter.curses[i]), x + name + 4 + i * 20, y + h - 17, 18, 18);
            if (!fighter.guardian.empty()) drawArt("guardians/medium/" + fighter.guardian, i18n_.guardianName(fighter.guardian), guardianColor(fighter.guardian), x + w - 44, y + (h - 34) / 2, 42, 34);
        }
        paint_.setAlpha(fog);
        if (fog > 0) paint_.round(x, y, w, h, std::min(12.0f, h / 2), FOG, 5);
        paint_.setAlpha(1.0f);
        if (press(x, y, w, h, 8) && battle_->command().phase == CommandPhase::Attack && battle_->canAimAt(fighter)) {
            if (!isAimed) battle_->aimAt(fighter.id);
            battleTab_ = BattleTab::Hand;
        }
        y += step;
    }
    if (isReplay) return;
    paint_.framed(70, 213, 180, 23, 7, areMiraclesShown_ ? YELLOW_PALE : NEUTRAL, SLATE, 2);
    paint_.icon("icons/miracles", 76, 216, 17, SLATE);
    paint_.text(i18n_.game("usedMiracles"), 96, 213, 148, 23, {14, SLATE, false, Align::Center});
    if (press(70, 213, 180, 23, 7)) {
        audio_.play("click");
        areMiraclesShown_ = !areMiraclesShown_;
    }
}

void App::drawChat() {
    paint_.rect(0, 22, 320, 218, CHAT_GREEN);
    // The latest message is the lowest one.
    float y = 206 + chatScroll_;
    for (auto message = chatLog_.rbegin(); message != chatLog_.rend() && y > 0; ++message) {
        const TextStyle style{13, message->isTeamMessage ? PERIWINKLE : TEXT};
        const float lines = std::ceil(paint_.width(message->messageText, 13, false) / 296.0f), h = 16 + lines * 16;
        y -= h;
        if (y > 206) continue;
        paint_.text(message->sender, 12, y, 296, 15, {13, BRAND, true});
        paint_.paragraph(message->messageText, 12, y + 15, 296, 200, style);
    }
    paint_.rect(0, 0, 6, 240, BRAND);
    paint_.rect(314, 0, 6, 240, BRAND);
    paint_.rect(0, 208, 320, 32, BRAND);

    // Who reads it, the field, and whether messages rise over the board
    if (chatTeamKey_ > 0 && drawBarButton(4, 215, 34, chatToTeam_ ? "chat-team" : "chat-all", "", chatToTeam_)) {
        audio_.play("click");
        chatToTeam_ = !chatToTeam_;
    }
    paint_.round(44, 212, 226, 24, 6, INPUT);
    paint_.text(i18n_.privateRoom(chatToTeam_ && chatTeamKey_ > 0 ? "chatToTeam" : "chatToAll"), 52, 212, 190, 24, {13, chatToTeam_ ? PERIWINKLE : OLIVE});
    paint_.icon("icons/send", 248, 215, 18, BRAND);
    if (press(44, 212, 226, 24, 6)) {
        audio_.play("click");
        writeMessage();
    }
    if (drawBarButton(278, 215, 34, "chat-hidden", "", chatHidden_)) {
        audio_.play("click");
        chatHidden_ = !chatHidden_;
    }
}

} // namespace gf
