#include "app.hpp"
#include <algorithm>
#include <cmath>
#include <map>
#include "theme.hpp"

namespace gf {

using namespace theme;

/** The original has no word for this. */
static std::string returnLabel(const std::string& language) {
    static const std::map<std::string, std::string> labels = {
        {"ja", "復帰："}, {"es", "Volver: "}, {"fr", "Reprendre : "}, {"ko", "복귀: "}, {"pt", "Voltar: "},
        {"ru", "Вернуться: "}, {"tr", "Geri dön: "}, {"zh-hans", "返回："}, {"zh-hant", "返回："},
    };
    const auto label = labels.find(language);
    return label == labels.end() ? "Return: " : label->second;
}

// Home
void App::askName(std::function<void()> then) {
    askText(i18n_.home("userName"), config_.playerName, 16, [this, then](const std::string& name) {
        config_.playerName = name;
        config_.save();
        if (then && !name.empty()) then();
    });
}

void App::askServerUrl() {
    askText("Dogfield server URL", config_.dogfieldUrl, 128, [this](const std::string& url) {
        if (url.empty()) return;
#ifndef GODFIELD_MONKEY
        config_.dogfieldUrl = url;
#endif
        setServer("dogfield");
    });
}

void App::setServer(const std::string& profile) {
#ifdef GODFIELD_MONKEY
    return; // never play random moves on another server
#endif
    config_.serverProfile = profile;
    config_.save();
    net_.rebuildBackend();
    setMods(std::make_shared<const ServerMods>(), false); // those of the former server
    signedInOnce_ = false;
}

void App::goHome() {
    net_.stopAllWatches();
    page_ = Page::Home;
}

void App::submitName() {
    if (isBusy_) return;
    if (config_.playerName.empty()) {
        askName([this]() { submitName(); });
        return;
    }
    isBusy_ = true;
    net_.signInAsync();
}

void App::updateHome() {
    if (input_.pressed(KEY_Y)) return openBible();
    if (input_.pressed(KEY_START)) {
#ifndef GODFIELD_MONKEY
        quit_ = true;
#endif
        return;
    }
    updateFocus(160, 114);
    if (!isFocusOn_ && input_.pressed(KEY_A)) {
        audio_.play("click");
        submitName();
    }
}

void App::renderTopHome() {
    drawBackdrop("home", false);
    paint_.setDepth(0.6f);
    const float bob = std::sin(timeSec_ * 2.0f) * 3.0f;
    paint_.standing("logo", 50, 60 + bob, 300, 112, std::sin(timeSec_ * 1.3f) * 7.0f);
    paint_.setDepth(0.0f);
}

void App::renderBottomHome() {
    drawBackdrop("home", true);
    drawNavigation(false);
    drawFooter(true);

    paint_.text(i18n_.home("userName"), 60, 34, 200, 16, {14, BRAND, true});
    paint_.framed(60, 52, 200, 26, 5, INPUT, OLIVE, 1);
    paint_.text(config_.playerName, 68, 52, 184, 26, {15, BRAND});
    if (press(60, 52, 200, 26, 5)) {
        audio_.play("click");
        askName();
    }

    const std::string start = isBusy_ ? std::string(1 + static_cast<int>(timeSec_ * 2) % 3, '.') : i18n_.home("setUserName");
    if (drawPlateButton(40, 88, 240, 52, start, 32, BRAND, MINT)) {
        audio_.play("click");
        submitName();
    }

    // The 3DS client can play on several servers.
    drawServerChoice(40, 156, 240);
    if (config_.serverProfile != "official") {
        paint_.framed(40, 186, 240, 22, 5, INPUT, OLIVE, 1);
        paint_.text(config_.dogfieldUrl, 47, 186, 226, 22, {12, BRAND});
        if (press(40, 186, 240, 22, 5)) {
            audio_.play("click");
            askServerUrl();
        }
    }
}

// Menu
void App::createRoom(const std::string& mode, nlohmann::json extra) {
    isBusy_ = true;
    pendingCreateMode_ = mode;
    extra["mode"] = mode;
    extra["userName"] = config_.playerName;
    createRoomTag_ = net_.callFunctionAsync("create-room", extra);
}

void App::enterMode(int index) {
    if (isBusy_) return;
    const ModeInfo mode = modes_[index];
    if (mode.isQueue) return enterDuel();
    if (mode.key == "open-melee") return enterRooms(mode.key);
    if (mode.base != "private") return createRoom(mode.key);
    askText(i18n_.menu("roomPassword"), config_.roomPassword, 20, [this, key = mode.key](const std::string& password) {
        if (password.empty()) return;
        config_.roomPassword = password;
        config_.save();
        createRoom(key, {{"password", password}});
    });
}

static constexpr float MENU_CARD = 208, MENU_STEP = 222;

/** Where the cards are, which make room for the return button. */
struct MenuLayout {
    float top, height, dots;
};
static MenuLayout menuLayout(bool canReturn) {
    return canReturn ? MenuLayout{34, 112, 156} : MenuLayout{48, 124, 188};
}

static int modeAt(int position, size_t modes) {
    const int count = static_cast<int>(modes);
    return ((position % count) + count) % count;
}

/** How near a mode is to the middle: 1 there, and 0 from the next card on. */
static float closeness(int mode, float scroll, size_t modes) {
    const float distance = std::fabs(std::remainder(scroll - mode, static_cast<float>(modes)));
    return std::max(0.0f, 1.0f - distance);
}

void App::slideMenu(int step) {
    audio_.play("click");
    menuTarget_ += step;
}

/** The cards follow the stylus, and a tap opens the one in the middle. */
void App::dragMenu() {
    const auto layout = menuLayout(canReturn());
    if (input_.touchDown && input_.touchY >= layout.top && input_.touchY <= layout.top + layout.height) {
        isMenuHeld_ = true;
        isMenuDragged_ = false;
        menuHeldX_ = input_.touchX;
        menuHeldScroll_ = menuScroll_;
        menuHeldMs_ = 0.0f;
        return;
    }
    if (!isMenuHeld_) return;
    menuHeldMs_ += frameMs_;
    if (input_.touchHeld) {
        const float moved = input_.touchX - menuHeldX_;
        if (std::fabs(moved) > 6) isMenuDragged_ = true;
        if (!isMenuDragged_) return;
        menuScroll_ = menuHeldScroll_ - moved / MENU_STEP;
        menuTarget_ = static_cast<int>(std::lround(menuScroll_));
        return;
    }
    isMenuHeld_ = false;
    if (isMenuDragged_) {
        // A short flick is enough for the next card.
        const int start = static_cast<int>(std::lround(menuHeldScroll_));
        const float way = menuScroll_ - menuHeldScroll_;
        if (menuTarget_ == start && std::fabs(way) > (menuHeldMs_ < 300 ? 0.04f : 0.2f)) menuTarget_ += way > 0 ? 1 : -1;
        if (menuTarget_ != start) audio_.play("click");
        return;
    }
    const float left = (320 - MENU_CARD) / 2;
    if (menuHeldX_ < left) return slideMenu(-1);
    if (menuHeldX_ > left + MENU_CARD) return slideMenu(1);
    audio_.play("click");
    enterMode(modeAt(menuTarget_, modes_.size()));
}

void App::updateMenu() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return goHome();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    // Left and right turn the ring, unless the focus went to another button.
    const float cardY = menuLayout(canReturn()).top + 10;
    const bool isOnCard = !isFocusOn_ || hasFocusAt(160, cardY);
    if (input_.pressed(KEY_L) || (isOnCard && input_.pressed(KEY_LEFT))) slideMenu(-1);
    if (input_.pressed(KEY_R) || (isOnCard && input_.pressed(KEY_RIGHT))) slideMenu(1);
    updateFocus(160, 100, isOnCard ? KEY_UP | KEY_DOWN : KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
    dragMenu();
    if (!(isMenuHeld_ && isMenuDragged_)) {
        menuScroll_ += (menuTarget_ - menuScroll_) * (1.0f - std::exp(-frameMs_ / 80.0f));
        if (std::fabs(menuTarget_ - menuScroll_) < 0.002f && !isMenuHeld_) {
            menuTarget_ = modeAt(menuTarget_, modes_.size());
            menuScroll_ = static_cast<float>(menuTarget_);
        }
    }
    menuFocus_ = modeAt(menuTarget_, modes_.size());
    if (isOnCard && input_.pressed(KEY_A)) {
        isKeyPress_ = false;
        audio_.play("click");
        enterMode(menuFocus_);
    }
}

// The ring is so wide that only the mode in front and the ones next to it are to be seen.
static constexpr float RING_CARD_W = 152, RING_CARD_H = 140, RING_RADIUS = 330, RING_ANGLE = 29;
static constexpr int RING_FACES = StereoRenderer::PANELS - 1; // the last one is for a large card

static int panelAt(int position) {
    return ((position % RING_FACES) + RING_FACES) % RING_FACES;
}

/** Draws the cards that are to be seen. */
void App::prepareMenuRing() {
    const int middle = static_cast<int>(std::lround(menuScroll_));
    for (int i = middle - 1; i <= middle + 1; ++i) {
        const int mode = modeAt(i, modes_.size()), panel = panelAt(i);
        const std::string strip = userCount(mode), shown = config_.language + "|" + modes_[mode].key + "|" + strip;
        if (panelShows_[panel] == shown) continue;
        if (!gfx_.beginPanel(panel, BRAND)) return;
        // The empty margin keeps the edges smooth.
        drawModeCard(2, 2, RING_CARD_W - 4, RING_CARD_H - 4, mode, strip);
        gfx_.endPanel();
        panelShows_[panel] = shown;
    }
}

void App::renderTopMenu() {
    drawBackdrop("menu", false);
    const int middle = static_cast<int>(std::lround(menuScroll_));
    // The middle one covers the others. Seen from above, the front of the ring is lower than its center.
    for (int i : {middle - 1, middle + 1, middle}) {
        const float distance = std::fabs(i - menuScroll_);
        const float alpha = std::min(1.0f, (1.5f - distance) * 2); // cards come and go at the sides
        gfx_.drawOnRing(panelAt(i), RING_CARD_W, RING_CARD_H, 200, 102, RING_RADIUS, (i - menuScroll_) * RING_ANGLE, 1.0f - std::min(1.0f, distance) * 0.15f, alpha);
    }
    drawTitleBar(i18n_.app("title"));
}

void App::renderBottomMenu() {
    drawBackdrop("menu", true);
    const bool isReturnShown = canReturn();
    const auto layout = menuLayout(isReturnShown);
    const int middle = static_cast<int>(std::lround(menuScroll_));
    for (int i = middle - 1; i <= middle + 1; ++i) {
        const float x = (320 - MENU_CARD) / 2 + (i - menuScroll_) * MENU_STEP;
        if (x >= 320 || x + MENU_CARD <= 0) continue;
        const int mode = modeAt(i, modes_.size());
        paint_.setAlpha(1.0f - std::min(1.0f, std::fabs(i - menuScroll_)));
        drawFocus(x, layout.top, MENU_CARD, layout.height, 16);
        paint_.setAlpha(1);
        drawModeCard(x, layout.top, MENU_CARD, layout.height, mode, userCount(mode));
        const bool isPressed = isMenuHeld_ && !isMenuDragged_ && menuHeldX_ >= x && menuHeldX_ <= x + MENU_CARD;
        if (isPressed) paint_.round(x, layout.top, MENU_CARD, layout.height, 16, rgb(0x000000, 48));
    }
    areas_.push_back({(320 - MENU_CARD) / 2, layout.top, MENU_CARD, layout.height});
    // A dot for each mode. Many of them move closer together.
    const int count = static_cast<int>(modes_.size());
    const float step = std::min(16.0f, 280.0f / count), size = std::min(8.0f, step * 0.6f);
    float x = 160 - (count * step + 12 - (step - size)) / 2;
    for (int i = 0; i < count; ++i) {
        const float near = closeness(i, menuScroll_, modes_.size());
        paint_.round(x, layout.dots + (8 - size) / 2, size + near * 12, size, size / 2, near > 0.5f ? HOT_PINK : BRAND);
        x += step + near * 12;
    }
    drawNavigation(true);
    drawFooter(true);
    if (isReturnShown && drawMainAction(60, 178, 200, 34, returnLabel(config_.language) + i18n_.modeName(config_.lastMode))) {
        audio_.play("click");
        openRoom(config_.lastMode, config_.lastRoomId);
    }
}

// Royal Duel
void App::startDuel() {
    if (duelSearching_) return;
    audio_.play("click");
    duelSearching_ = true;
    createRoom("duel", {{"lang", config_.language}});
}

void App::updateDuel() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return enterMenu();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    if (input_.pressed(KEY_A)) startDuel();
    const float end = std::max(0.0f, duelRankings_.size() * 20.0f - 210.0f);
    if (input_.held & KEY_DOWN) rankingScroll_ += frameMs_ * 0.2f;
    if (input_.held & KEY_UP) rankingScroll_ -= frameMs_ * 0.2f;
    rankingScroll_ -= input_.dragDy;
    rankingScroll_ = std::clamp(rankingScroll_, 0.0f, end);
}

void App::renderTopDuel() {
    drawBackdrop("menu", false);
    paint_.setDepth(0.3f);
    if (!duelRankings_.empty()) paint_.rect(50, 20, 300, 220, PINK);
    for (size_t i = 0; i < duelRankings_.size(); ++i) {
        const float y = 24 + i * 20.0f - rankingScroll_;
        if (y < 0 || y > 240) continue;
        const auto& row = duelRankings_[i];
        paint_.round(56, y, 288, 18, 4, ROSE_WHISPER);
        paint_.text(std::to_string(row.rank), 60, y, 36, 18, {13, PINK, true, Align::Center});
        paint_.text(row.name, 102, y, 170, 18, {13, BRAND, true});
        paint_.text(std::to_string(row.score), 280, y, 60, 18, {13, BLUE, true, Align::Center});
    }
    drawTitleBar(i18n_.modeName("duel"), i18n_.duel("ranking"));
}

void App::renderBottomDuel() {
    drawBackdrop("menu", true);
    drawNavigation(true);
    drawFooter(false);
    const std::string label = duelSearching_ ? std::string(1 + static_cast<int>(timeSec_ * 2) % 3, '.') : i18n_.duel("start");
    if (drawMainAction(50, 44, 220, 54, label, true)) startDuel();
    paint_.round(85, 116, 150, 84, 10, PINK);
    paint_.text(i18n_.duel("rating"), 93, 118, 134, 20, {14, ROSE_WHISPER, true, Align::Center});
    paint_.rect(88, 138, 144, 40, ROSE_WHISPER);
    if (duelHasRecord_) {
        paint_.text(std::to_string(duelRating_), 93, 138, 134, 40, {28, BLUE, true, Align::Center});
        paint_.text(fillField(i18n_.duel("gameCount"), "count", std::to_string(duelGames_)), 93, 178, 134, 20, {14, ROSE_WHISPER, false, Align::Right});
    }
}

} // namespace gf
