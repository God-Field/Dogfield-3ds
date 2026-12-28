#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "net/http_client.hpp"
#include "theme.hpp"

// Finished battles of the mod Replays: the list of them, and the page that plays one.
namespace gf {

using namespace theme;

static constexpr float LIST_TOP = 54, LIST_BOTTOM = 216, ROW_HEIGHT = 36, ROW_STEP = 40, LIST_LEFT = 10, LIST_WIDTH = 300;
static constexpr float CONTROLS_TOP = 190, BUTTONS_TOP = 211, SLIDER_LEFT = 12, SLIDER_WIDTH = 236;

static std::string dots(float seconds) { return std::string(1 + static_cast<int>(seconds * 2) % 3, '.'); }

bool App::hasReplays() const {
    return std::find(mods_->ids.begin(), mods_->ids.end(), "replays") != mods_->ids.end();
}

/** Not a picture, because smaller builds take theirs from an older one that does not have it. */
void App::drawClock(float x, float y, float size, uint32_t ink, uint32_t ground) {
    paint_.round(x, y, size, size, size / 2, ink);
    paint_.round(x + 2, y + 2, size - 4, size - 4, size / 2 - 2, ground);
    paint_.rect(x + size / 2 - 1, y + 3, 2, size / 2 - 2, ink);
    paint_.rect(x + size / 2 - 1, y + size / 2 - 1, size / 2 - 2, 2, ink);
}

bool App::drawReplaysButton(float x, float y, float w) {
    paint_.round(x, y, w, 18, 4, MINT);
    drawClock(x + 4, y + 2, 14, BRAND, MINT);
    paint_.text(i18n_.text("mod:replays", "replays"), x + 21, y, w - 25, 18, {11, BRAND, false, Align::Center});
    return press(x, y, w, 18, 4);
}

// The list
void App::enterReplays() {
    audio_.play("click");
    net_.stopAllWatches();
    page_ = Page::Replays;
    chosenReplay_ = 0;
    replayScroll_ = 0;
    isReplayListHeld_ = false;
    loadReplayList(false);
}

void App::loadReplayList(bool isMore) {
    nlohmann::json data = {{"mine", areReplaysMine_}};
    if (isMore && !replays_.empty()) data["before"] = replays_.back().id;
    else replays_.clear();
    hasMoreReplays_ = false;
    replaysStatus_ = ListStatus::Loading;
    replaysTag_ = net_.callFunctionAsync("replays:list", {{"data", data}});
}

void App::readReplayList(const NetEvent& ev) {
    // Also when the answer cannot be read, which throws
    replaysStatus_ = ListStatus::Failed;
    if (!ev.ok) return;
    for (auto& row : ReplaySummary::readAll(ev.data)) replays_.push_back(std::move(row));
    replaysStatus_ = ListStatus::Ready;
    hasMoreReplays_ = ev.data.is_object() && ev.data.contains("hasMore") && ev.data["hasMore"] == true && !replays_.empty();
}

void App::chooseReplay(int index) {
    chosenReplay_ = std::clamp(index, 0, std::max(0, static_cast<int>(replays_.size()) - 1));
    const float top = chosenReplay_ * ROW_STEP;
    replayScroll_ = std::clamp(replayScroll_, top + ROW_STEP - (LIST_BOTTOM - LIST_TOP), top);
}

void App::loadReplay(const std::string& id, int seat, const std::string& roomId) {
    if (!loadingReplay_.empty()) return;
    loadingReplay_ = id;
    replaySeat_ = seat;
    replayRoomId_ = roomId;
    net_.loadReplay(id);
}

void App::updateReplays() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return enterMenu();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    const int count = static_cast<int>(replays_.size());
    auto watch = [&](int index) {
        if (index < 0 || index >= count || !loadingReplay_.empty()) return;
        audio_.play("click");
        loadReplay(replays_[index].id, replays_[index].seat, "");
    };
    if (input_.pressed(KEY_L | KEY_R | KEY_LEFT | KEY_RIGHT) || (input_.pressed(KEY_X) && replaysStatus_ == ListStatus::Failed)) {
        if (!input_.pressed(KEY_X)) areReplaysMine_ = !areReplaysMine_;
        audio_.play("click");
        chosenReplay_ = 0;
        replayScroll_ = 0;
        return loadReplayList(false);
    }
    if (input_.repeated(KEY_DOWN)) chooseReplay(chosenReplay_ + 1);
    if (input_.repeated(KEY_UP)) chooseReplay(chosenReplay_ - 1);
    if (input_.pressed(KEY_A)) return watch(chosenReplay_);

    // The stylus moves the list, and a tap opens a replay.
    if (input_.touchDown && input_.touchY >= LIST_TOP && input_.touchY <= LIST_BOTTOM) {
        isReplayListHeld_ = true;
        replayListMoved_ = 0;
    }
    if (isReplayListHeld_) {
        const int under = static_cast<int>((input_.touchY - LIST_TOP + replayScroll_) / ROW_STEP);
        if (input_.touchHeld) {
            if (input_.touchDown && under < count) chosenReplay_ = under;
            replayListMoved_ += std::fabs(input_.dragDy);
            if (replayListMoved_ > 5) replayScroll_ -= input_.dragDy;
        } else {
            isReplayListHeld_ = false;
            if (replayListMoved_ <= 5 && under == chosenReplay_) return watch(under);
        }
    }
    const float end = std::max(0.0f, count * ROW_STEP - (LIST_BOTTOM - LIST_TOP));
    replayScroll_ = std::clamp(replayScroll_, 0.0f, end);
    // Older ones come before the end is reached.
    if (hasMoreReplays_ && replaysStatus_ == ListStatus::Ready && replayScroll_ > end - 2 * ROW_STEP) loadReplayList(true);
}

void App::renderTopReplays() {
    drawBackdrop("menu", false);
    drawTitleBar(i18n_.text("mod:replays", "replays"));
    if (chosenReplay_ >= static_cast<int>(replays_.size())) return;
    const ReplaySummary& replay = replays_[chosenReplay_];
    paint_.setDepth(0.3f);
    paint_.framed(30, 34, 340, 192, 14, MINT, BRAND, 3);
    paint_.text(i18n_.modeName(replay.mode), 44, 39, 200, 32, {24, BRAND, true});
    paint_.round(262, 44, 94, 22, 11, BRAND);
    paint_.text("G.F. " + std::to_string(replay.gf), 268, 44, 82, 22, {15, MINT, true, Align::Center});
    paint_.text(dateText(replay.endedAt, HttpClient::zoneSeconds()), 44, 70, 312, 18, {13, SLATE});
    // Everybody who played, with the winners marked
    const int count = std::min<int>(18, replay.players.size()), columns = count > 5 ? 2 : 1, rows = std::max(1, (count + columns - 1) / columns);
    const float step = std::min(26.0f, 126.0f / rows), width = columns == 2 ? 154 : 240, left = 200 - (columns * width + (columns - 1) * 6) / 2;
    for (int i = 0; i < count; ++i) {
        const auto& player = replay.players[i];
        const TeamLook& team = teamLook(player.team);
        const float x = left + (i / rows) * (width + 6), y = 93 + (i % rows) * step, h = step - 3;
        if (player.hasWon) paint_.round(x - 2, y - 2, width + 4, h + 4, h / 2 + 2, HOT_PINK);
        paint_.framed(x, y, width, h, h / 2, team.ground, team.line, 1);
        paint_.icon(team.icon, x + 6, y + (h - 11) / 2, 11, team.line);
        paint_.text(player.name, x + 22, y, width - 34, h, {std::min(15.0f, h * 0.8f), player.isBot ? SLATE : i + 1 == replay.seat ? HOT_PINK : TEXT, true, Align::Center});
    }
    paint_.setDepth(0.0f);
}

void App::renderBottomReplays() {
    drawBackdrop("menu", true);
    const int count = static_cast<int>(replays_.size());
    for (int i = 0; i < count; ++i) {
        const ReplaySummary& replay = replays_[i];
        const float y = LIST_TOP + 2 + i * ROW_STEP - replayScroll_;
        if (y > 222 || y + ROW_HEIGHT < 40) continue;
        if (i == chosenReplay_) drawFocus(LIST_LEFT, y, LIST_WIDTH, ROW_HEIGHT, 8);
        paint_.framed(LIST_LEFT, y, LIST_WIDTH, ROW_HEIGHT, 8, MINT, BRAND, 2);
        paint_.text(i18n_.modeName(replay.mode), LIST_LEFT + 9, y + 2, 118, 18, {14, BRAND, true});
        paint_.text(dateText(replay.endedAt, HttpClient::zoneSeconds()), LIST_LEFT + 9, y + 19, 118, 14, {11, SLATE});
        // The winners first
        std::string names;
        for (bool hasWon : {true, false}) for (const auto& player : replay.players) {
            if (player.hasWon != hasWon) continue;
            if (names.size() < 80) names += (names.empty() ? "" : ", ") + player.name;
        }
        const bool isComing = loadingReplay_ == replay.id;
        if (isComing) paint_.text(dots(timeSec_), LIST_LEFT + 134, y, 158, ROW_HEIGHT, {22, HOT_PINK, true, Align::Center});
        else paint_.paragraph(names, LIST_LEFT + 134, y + 3, 158, ROW_HEIGHT - 6, {12, TEXT}, 1.2f, true);
    }
    const float rest = LIST_TOP + 2 + count * ROW_STEP - replayScroll_;
    if (replaysStatus_ != ListStatus::Ready || count == 0) {
        const std::string words = replaysStatus_ == ListStatus::Loading ? dots(timeSec_) : i18n_.text("mod:replays", replaysStatus_ == ListStatus::Failed ? "listFailed" : "none");
        if (rest < 210) {
            paint_.round(30, rest, 260, count ? 24 : 60, 10, MINT);
            paint_.paragraph(words, 40, rest + 2, 240, count ? 20 : 56, {15, BRAND, true, Align::Center}, 1.2f, true);
        }
    }

    // Everybody's, or only the own ones
    paint_.rect(0, 22, 320, 30, BRAND);
    for (bool isMine : {false, true}) {
        const float x = isMine ? 163 : 10;
        const bool isOn = areReplaysMine_ == isMine;
        paint_.round(x, 25, 147, 23, 7, isOn ? YELLOW_PALE : MINT);
        paint_.text(i18n_.text("mod:replays", isMine ? "myGames" : "allGames"), x + 6, 25, 135, 23, {15, isOn ? ORANGE_DARK : BRAND, true, Align::Center});
        if (press(x, 25, 147, 23, 7)) {
            audio_.play("click");
            areReplaysMine_ = isMine;
            chosenReplay_ = 0;
            replayScroll_ = 0;
            loadReplayList(false);
        }
    }
    drawFooter(false);
    drawNavigation(true);
}

// The player
void App::openReplay(std::shared_ptr<const Recording> recording) {
    loadingReplay_.clear();
    // From the list, or from the end of a battle that is still on screen
    if (page_ != Page::Replays && !(page_ == Page::Room && battle_ && battle_->isOver() && roomId_ == replayRoomId_)) return;
    std::vector<std::string> cards;
    for (const auto& [key, fields] : mods_->cards) cards.push_back(key);
    RoomSetup setup;
    if (recording->setup) {
        setup = *recording->setup;
        std::string names;
        for (const auto& id : setup.mods) names += (names.empty() ? "" : ", ") + id;
        // Cards have numbers in a recording, so the server needs the same ones.
        if (recording->cards != cards || !mods_->knows(setup)) return setStatus(i18n_.replaceFirst(i18n_.text("mod:replays", "needsTheseMods"), "{{mods}}", names), 4500.0f);
    } else {
        setup.hiddenCards.insert(cards.begin(), cards.end());
    }
    bibleOpen_ = false;
    sheet_ = Sheet::None;
    page_ = Page::Replay;
    roomMode_ = recording->mode;
    enterSetup(setup);
    battleTab_ = BattleTab::Hand;
    exchangeOpen_ = areMiraclesShown_ = isSliderHeld_ = false;
    heldSlot_ = -1;
    previewItem_ = nullptr;
    handMotions_.clear();
    giftOpenings_.clear();
    rosterForward_.clear();
    replay_ = std::make_unique<Replay>(catalog_, roomRules(), roomMode_ == "duel", std::move(recording), replaySeat_);
    battle_ = replay_->battle();
}

void App::closeReplay() {
    sheet_ = Sheet::None;
    heldSlot_ = -1;
    battle_.reset();
    replay_.reset();
    if (!replayRoomId_.empty()) return openRoom(roomMode_, replayRoomId_);
    enterSetup(mods_->setupOf("training"));
    page_ = Page::Replays;
}

/** Goes on, unless something lies over it. */
void App::advanceReplay(float dtMs) {
    // The server got other mods.
    if (!replay_) return closeReplay();
    // The player still has a place in the room.
    if (!replayRoomId_.empty()) keepAlive(dtMs);
    if (bibleOpen_ || sheet_ != Sheet::None || isSliderHeld_) return;
    try {
        replay_->update(dtMs);
        battle_ = replay_->battle();
    } catch (const std::exception&) {
        setStatus(i18n_.text("mod:replays", "damaged"), 3500.0f);
        closeReplay();
    }
}

void App::updateReplay() {
    if (!replay_) return;
    if (input_.pressed(KEY_B | KEY_START)) {
        audio_.play("click");
        return closeReplay();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    if (input_.pressed(KEY_A | KEY_X)) replay_->toggle();
    if (input_.repeated(KEY_RIGHT) && (replay_->position() < replay_->end() || replay_->battle()->isPlaying())) replay_->step(1);
    if (input_.repeated(KEY_LEFT)) replay_->step(-1);
    if (input_.pressed(KEY_UP | KEY_DOWN)) replay_->nextSpeed();
    if (input_.pressed(KEY_L | KEY_R)) {
        const auto& players = replay_->recording().players;
        const int count = static_cast<int>(players.size()) + 1;
        int at = 0;
        for (int i = 1; i < count; ++i) if (players[i - 1].id == replay_->viewer()) at = i;
        at = (at + (input_.pressed(KEY_R) ? 1 : count - 1)) % count;
        replay_->watchAs(at == 0 ? 0 : players[at - 1].id);
    }
    if (input_.pressed(KEY_ZL)) battleTab_ = BattleTab::Hand;
    if (input_.pressed(KEY_ZR)) battleTab_ = BattleTab::Roster;

    // The slider follows the stylus.
    if (input_.touchDown && heldSlot_ < 0 && input_.touchY >= CONTROLS_TOP && input_.touchY < BUTTONS_TOP && input_.touchX <= SLIDER_LEFT + SLIDER_WIDTH + 10) isSliderHeld_ = true;
    if (isSliderHeld_ && input_.touchHeld) {
        const float share = std::clamp((input_.touchX - SLIDER_LEFT) / SLIDER_WIDTH, 0.0f, 1.0f);
        const int position = static_cast<int>(std::lround(share * (replay_->end() + 1))) - 1;
        if (position != replay_->position()) replay_->seek(position);
    }
    if (!input_.touchHeld) isSliderHeld_ = false;
    battle_ = replay_->battle();
}

void App::renderBottomReplay() {
    if (!replay_) return;
    drawBackdrop(battle_->fogCover() == CoverState::On ? "fog" : battle_->isDark() ? "tiebreak" : "room", true);
    const bool isRoster = battleTab_ == BattleTab::Roster || !battle_->self();
    if (isRoster) heldSlot_ = -1;
    if (isRoster) drawWideRoster();
    else drawHand();

    // A card that is held explains itself in place of the buttons.
    const auto& hand = battle_->hand();
    const HandCard* held = heldSlot_ >= 0 && selectedHandCursor_ >= 0 && selectedHandCursor_ < static_cast<int>(hand.size()) ? &hand[selectedHandCursor_] : nullptr;
    if (held && held->cover == CardCover::None && held->shown()) drawCardNote(4, 194, 312, 42, *held->shown());
    else drawReplayControls();

    paint_.rect(0, 0, 320, 22, BRAND);
    if (drawBarButton(4, 2, 44, "back")) {
        audio_.play("click");
        return closeReplay();
    }
    if (battle_->self() && drawBarButton(60, 2, 44, "users", "", battleTab_ == BattleTab::Roster)) {
        audio_.play("click");
        battleTab_ = battleTab_ == BattleTab::Roster ? BattleTab::Hand : BattleTab::Roster;
    }
    if (drawBarButton(236, 2, 80, "reference", i18n_.reference("reference"))) openBible();
}

void App::drawReplayControls() {
    const int total = replay_->end() + 1, position = replay_->position() + 1;
    paint_.rect(0, CONTROLS_TOP, 320, 240 - CONTROLS_TOP, BRAND);
    const float share = static_cast<float>(position) / total, y = CONTROLS_TOP + 10;
    paint_.round(SLIDER_LEFT, y - 2, SLIDER_WIDTH, 5, 2, rgb(0xeeffee, 90));
    paint_.round(SLIDER_LEFT, y - 2, SLIDER_WIDTH * share, 5, 2, YELLOW_PALE);
    paint_.round(SLIDER_LEFT + SLIDER_WIDTH * share - 7, y - 7, 14, 14, 7, isSliderHeld_ ? HOT_PINK : YELLOW_PALE);
    paint_.text(std::to_string(position) + "/" + std::to_string(total), 258, CONTROLS_TOP, 56, 20, {13, MINT, true, Align::Right});

    const float top = BUTTONS_TOP, h = 26;
    auto button = [&](float x, float w, bool isEnabled) {
        paint_.round(x, top, w, h, 7, MINT);
        if (!isEnabled) paint_.round(x, top, w, h, 7, HALF_BLACK);
        return isEnabled && press(x, top, w, h, 7);
    };
    const bool canGoOn = position < total || battle_->isPlaying();
    const float middle = top + h / 2;
    // The pictures lie over the buttons.
    const bool isBack = button(6, 44, position > 0);
    paint_.rect(20, middle - 7, 3, 14, BRAND);
    paint_.triangle(36, middle - 7, 24, middle, 36, middle + 7, BRAND);
    const bool isToggled = button(54, 58, true);
    if (replay_->isPlaying()) {
        paint_.rect(76, middle - 8, 5, 16, BRAND);
        paint_.rect(85, middle - 8, 5, 16, BRAND);
    } else {
        paint_.triangle(76, middle - 9, 76, middle + 9, 92, middle, BRAND);
    }
    const bool isOn = button(116, 44, canGoOn);
    paint_.triangle(130, middle - 7, 130, middle + 7, 142, middle, BRAND);
    paint_.rect(143, middle - 7, 3, 14, BRAND);
    const bool isFaster = button(164, 38, true);
    paint_.text(std::to_string(replay_->speed()) + "x", 166, top, 34, h, {16, BRAND, true, Align::Center});
    const bool isChoosing = button(206, 108, true);
    std::string name = i18n_.text("mod:replays", "noHand");
    for (const auto& player : replay_->recording().players) if (player.id == replay_->viewer()) name = player.name;
    paint_.text(name, 212, top, 84, h, {14, BRAND, true, Align::Center});
    paint_.triangle(298, middle - 3, 308, middle - 3, 303, middle + 4, BRAND);

    if (isBack || isToggled || isOn || isFaster || isChoosing) audio_.play("click");
    if (isBack) replay_->step(-1);
    if (isToggled) replay_->toggle();
    if (isOn) replay_->step(1);
    if (isFaster) replay_->nextSpeed();
    if (isChoosing) sheet_ = Sheet::Viewer;
    battle_ = replay_->battle();
}

} // namespace gf
