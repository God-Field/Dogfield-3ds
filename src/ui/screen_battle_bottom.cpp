#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "game/rules_engine.hpp"
#include "theme.hpp"

// The bottom screen of a battle: the hand, and what the player does with it.
namespace gf {

using namespace theme;

static constexpr float ACTIONS_TOP = 194;
// The discard card is a button of its own, beside the one that sends the cards.
static constexpr float DISCARD_LEFT = 124, DISCARD_SIZE = 42;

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

void App::aimAtNextEnemy(int step) {
    const auto enemies = battle_->enemiesOfSelf();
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
    if (battle_->canKickTimeout() && battle_->isOwnTurn()) return leaveRoom();
    if (input_.pressed(KEY_START)) return leaveBattle();

    if (exchangeOpen_) {
        if (input_.pressed(KEY_X)) submitCommand();
        if (input_.pressed(KEY_B) && !battle_->command().chosenIndices.empty()) toggleCard(selectedHandCursor_);
        return;
    }
    if (input_.pressed(KEY_ZL)) battleTab_ = BattleTab::Hand;
    else if (input_.pressed(KEY_ZR)) battleTab_ = battleTab_ == BattleTab::Roster && roomIsPrivate_ ? BattleTab::Chat : BattleTab::Roster;
    if (input_.pressed(KEY_L)) aimAtNextEnemy(-1);
    if (input_.pressed(KEY_R)) aimAtNextEnemy(1);

    if (battleTab_ == BattleTab::Chat) {
        chatScroll_ = std::max(0.0f, chatScroll_ + input_.dragDy);
        return;
    }
    if (battleTab_ != BattleTab::Hand) return;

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
        if (battle_->command().phase == CommandPhase::Purchase) answerOffer(true);
        else submitCommand();
    }
}

void App::renderBottomBattle() {
    drawBackdrop(battle_->fogCover() == CoverState::On ? "fog" : battle_->isDark() ? "tiebreak" : "room", true);
    if (battleTab_ == BattleTab::Hand) {
        drawHand();
        if (exchangeOpen_ && battle_->command().exchange) drawExchange();
        drawActions();
    } else if (battleTab_ == BattleTab::Roster) {
        drawWideRoster();
    } else {
        drawChat();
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
    if (isFocused) paint_.rect(x - 2, y - 2, size + 4, size + 4, HOT_PINK);
    if (!card.model) return flaps(0);

    const bool isClosed = card.cover == CardCover::Closed, isOpening = card.cover == CardCover::Opening;
    if (!isClosed && !isOpening) {
        const HandLabel label = handLabel(card, isTrade);
        if (labelHeight > 0 && !label.text.empty()) {
            paint_.round(x, y + size, size, labelHeight, 5, label.ground, 12);
            paint_.text(label.text, x + 1, y + size, size - 2, labelHeight - 1, {labelHeight, label.color, true, Align::Center});
        }
    }
    paint_.sprite((card.isWaking ? card.model : card.shown())->imageKey(), x, y, size, size);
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
    if (battle_->tradeCard() && x >= DISCARD_LEFT && x <= DISCARD_LEFT + DISCARD_SIZE && y >= ACTIONS_TOP && y <= ACTIONS_TOP + DISCARD_SIZE) return count;
    const HandGrid grid = gridFor(count);
    for (int i = 0; i < count; ++i) {
        const float left = grid.left + (i % grid.columns) * grid.stepX, top = grid.top + (i / grid.columns) * grid.stepY;
        if (x >= left && x <= left + grid.size && y >= top && y <= top + grid.size + grid.label) return i;
    }
    return -1;
}

void App::drawHand() {
    if (!battle_->hasStarted() || !battle_->self()) return;
    const auto& hand = battle_->hand();
    const auto& trade = battle_->tradeCard();
    const int count = static_cast<int>(hand.size()) + (trade ? 1 : 0);
    const HandGrid grid = gridFor(static_cast<int>(hand.size()));
    // The card under the cursor comes last, so that its frame stays whole.
    for (int turn = 0; turn < count; ++turn) {
        const int focused = std::clamp(selectedHandCursor_, 0, count - 1), i = turn == count - 1 ? focused : turn < focused ? turn : turn + 1;
        const bool isTrade = i == static_cast<int>(hand.size());
        const HandCard& card = isTrade ? *trade : hand[i];
        const float x = isTrade ? DISCARD_LEFT : grid.left + (i % grid.columns) * grid.stepX;
        const float y = isTrade ? ACTIONS_TOP : grid.top + (i / grid.columns) * grid.stepY;
        const auto phase = battle_->command().phase;
        const bool isChoosing = battle_->isOwnTurn() && (phase == CommandPhase::Attack || phase == CommandPhase::Defense);
        drawHandCard(card, isTrade, x, y, isTrade ? DISCARD_SIZE : grid.size, isTrade ? 0 : grid.label, i == selectedHandCursor_, isChoosing && !battle_->canChooseHandCard(isTrade ? -1 : i));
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
        if (!hasSlid_ && heldSlotMs_ < 450 && slot < count) toggleCard(slot);
    }
}

void App::drawActions() {
    const auto& hand = battle_->hand();
    const auto& trade = battle_->tradeCard();
    const auto& command = battle_->command();
    const auto& board = battle_->board();
    const bool isReading = !battle_->isOwnTurn() || command.phase == CommandPhase::Purchase;
    // The board explains the card under the cursor while there is something to choose.
    const float right = isReading ? 156 : trade ? 172 : 136, width = 316 - right;

    // The time of this turn, as on the board
    if (battle_->isOwnTurn()) {
        const float total = battle_->turnTotalMs(), share = total > 0.0f ? std::clamp(battle_->turnRemainingMs() / total, 0.0f, 1.0f) : 1.0f;
        paint_.rect(0, ACTIONS_TOP - 6, 320 * share, 4, battle_->isTurnAlarming() ? RED : BRAND);
    }

    // The card under the cursor explains itself.
    const ItemDefinition* shown = nullptr;
    if (command.phase == CommandPhase::Purchase) {
        for (const auto& card : board.cards[static_cast<int>(board.targetSide())]) if (card.model) shown = card.model;
    } else if (selectedHandCursor_ >= 0 && selectedHandCursor_ < static_cast<int>(hand.size())) {
        const HandCard& card = hand[selectedHandCursor_];
        if (card.cover == CardCover::None) shown = card.shown();
    } else if (trade) {
        shown = trade->shown();
    }
    if (shown && isReading) drawItemBubble(4, ACTIONS_TOP, 148, *shown);

    if (battle_->isOver()) {
        const bool isOwner = !roomState_.users.empty() && roomState_.users[0].userId == net_.userId();
        if (roomMode_ == "duel" || (roomIsPrivate_ && !isOwner)) return;
        if (drawMainAction(right, ACTIONS_TOP, width, 42, i18n_.game("resetGame"), true)) {
            audio_.play("click");
            sendRoomAction("reset-game");
        }
        return;
    }
    if (!battle_->isOwnTurn()) return;

    if (command.phase == CommandPhase::Purchase) {
        for (int i = 0; i < 2; ++i) {
            const bool isBuying = i == 0;
            if (drawPlateButton(right + i * 82, ACTIONS_TOP, 78, 42, i18n_.game(isBuying ? "doBuy" : "doNotBuy"), 22, ROSE, CREAM)) return answerOffer(isBuying);
        }
        return;
    }

    // Left: whom it is about. Right: the sum of the chosen cards, which sends them when it is pressed.
    const bool isAttack = command.phase == CommandPhase::Attack;
    const float aimWidth = trade ? 92 : 103;
    if (isAttack) {
        if (const Fighter* aim = battle_->findFighter(command.aimPlayerId)) {
            paint_.icon("icons/target", 3, ACTIONS_TOP + 10, 22, HOT_PINK);
            drawNameBadge(27, ACTIONS_TOP + 6, aimWidth, 30, *aim);
            if (press(2, ACTIONS_TOP, 27 + aimWidth, 42, 8)) aimAtNextEnemy(1);
        }
    } else if (board.attackPanel) {
        const PanelLook look = lookOfAttackPanel(*board.attackPanel, i18n_);
        if (look.valid) {
            paint_.icon("icons/target", 3, ACTIONS_TOP + 10, 22, HOT_PINK);
            drawPanel(27, ACTIONS_TOP + 6, aimWidth, 30, look);
        }
    }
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
    drawPanel(right, ACTIONS_TOP, width, 42, look);
    if (press(right, ACTIONS_TOP, width, 42, 10)) submitCommand();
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
    const Rules rules = Rules::forMode(roomMode_);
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
    const float step = std::min(40.0f, 184.0f / fighters.size()), h = step - 4;
    float y = 26;
    for (const auto& fighter : fighters) {
        const TeamLook& team = teamLook(fighter.team);
        const float x = 8, name = 122, w = 304, size = std::min(17.0f, h * 0.62f);
        const bool isAimed = battle_->command().phase == CommandPhase::Attack && battle_->command().aimPlayerId == fighter.id;
        if (isAimed) drawFocus(x, y, w, h, std::min(12.0f, h / 2));
        paint_.framed(x, y, w, h, std::min(12.0f, h / 2), team.ground, team.line, 1, 5);
        paint_.icon(team.icon, x + 6, y + (h - 12) / 2, 12, team.line);
        paint_.setAlpha(fighter.dead ? 0.4f : 1.0f);
        paint_.text(fighter.shownName(), x + 22, y, name - 24, h, {size, fighter.dead ? TEXT : nameColor(fighter), true, Align::Center});
        if (areMiraclesShown_) {
            const int count = static_cast<int>(fighter.usedMiracles.size());
            const float art = h - 2, room = w - name - art, gap = count > 1 ? std::min(art, room / (count - 1)) : art;
            for (int i = 0; i < count; ++i) paint_.sprite(fighter.usedMiracles[i]->imageKey(), x + name + i * gap, y + 1, art, art);
        } else {
            const std::pair<const char*, int> stats[] = {{"hp", fighter.stats.hp}, {"mp", fighter.stats.mp}, {"cp", fighter.stats.cp}};
            const bool hasCurses = !fighter.curses.empty();
            for (int i = 0; i < 3; ++i) {
                const float left = x + name + i * 46, height = hasCurses ? h * 0.62f : h;
                paint_.text(i18n_.game(stats[i].first), left, y, 18, height, {size * 0.7f, SLATE, true});
                paint_.text(std::to_string(stats[i].second), left + 13, y, 25, height, {size, TEXT, true, Align::Right});
            }
            for (size_t i = 0; i < fighter.curses.size(); ++i) paint_.sprite("curses/small/" + fighter.curses[i], x + name + 4 + i * 20, y + h - 17, 18, 18);
            if (!fighter.guardian.empty()) paint_.sprite("guardians/medium/" + fighter.guardian, x + w - 44, y + (h - 34) / 2, 42, 34);
        }
        paint_.setAlpha(1.0f);
        if (fighter.isHidden()) paint_.round(x, y, w, h, std::min(12.0f, h / 2), FOG, 5);
        if (press(x, y, w, h, 8) && battle_->command().phase == CommandPhase::Attack && !fighter.dead) {
            battle_->aimAt(fighter.id);
            battleTab_ = BattleTab::Hand;
        }
        y += step;
    }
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
