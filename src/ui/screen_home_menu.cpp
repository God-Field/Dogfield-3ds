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
        config_.dogfieldUrl = url;
        setServer("dogfield");
    });
}

void App::setServer(const std::string& profile) {
    config_.serverProfile = profile;
    config_.save();
    net_.rebuildBackend();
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
        quit_ = true;
        return;
    }
    if (input_.pressed(KEY_UP)) homeFocus_ = (homeFocus_ + 2) % 3;
    if (input_.pressed(KEY_DOWN)) homeFocus_ = (homeFocus_ + 1) % 3;
    if (input_.pressed(KEY_A)) {
        audio_.play("click");
        if (homeFocus_ == 0) askName();
        else if (homeFocus_ == 1) submitName();
        else page_ = Page::Settings;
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
    if (homeFocus_ == 0) drawFocus(60, 52, 200, 26, 5);
    paint_.framed(60, 52, 200, 26, 5, INPUT, OLIVE, 1);
    paint_.text(config_.playerName, 68, 52, 184, 26, {15, BRAND});
    if (press(60, 52, 200, 26, 5)) {
        audio_.play("click");
        homeFocus_ = 0;
        askName();
    }

    const std::string start = isBusy_ ? std::string(1 + static_cast<int>(timeSec_ * 2) % 3, '.') : i18n_.home("setUserName");
    if (drawPlateButton(40, 88, 240, 52, start, 32, BRAND, MINT, homeFocus_ == 1)) {
        audio_.play("click");
        homeFocus_ = 1;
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
    const auto& mode = menuModes()[index];
    if (mode.isQueue) return enterDuel();
    if (mode.key != "private") return createRoom(mode.key);
    askText(i18n_.menu("roomPassword"), config_.roomPassword, 20, [this](const std::string& password) {
        if (password.empty()) return;
        config_.roomPassword = password;
        config_.save();
        createRoom("private", {{"password", password}});
    });
}

static constexpr float MENU_CARD = 256, MENU_STEP = 272;

/** Where the cards are, which make room for the return button. */
struct MenuLayout {
    float top, height, dots;
};
static MenuLayout menuLayout(bool canReturn) {
    return canReturn ? MenuLayout{30, 126, 163} : MenuLayout{32, 160, 202};
}

static int modeAt(int position) {
    return ((position % 3) + 3) % 3;
}

/** How near a mode is to the middle: 1 there, and 0 from the next card on. */
static float closeness(int mode, float scroll) {
    const float distance = std::fabs(std::remainder(scroll - mode, 3.0f));
    return std::max(0.0f, 1.0f - distance);
}

void App::slideMenu(int step) {
    audio_.play("click");
    menuTarget_ += step;
}

/** The cards follow the stylus, and a tap opens the one in the middle. */
void App::dragMenu() {
    const auto layout = menuLayout(config_.canReturn());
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
    enterMode(modeAt(menuTarget_));
}

void App::updateMenu() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return goHome();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    if (input_.pressed(KEY_LEFT | KEY_L)) slideMenu(-1);
    if (input_.pressed(KEY_RIGHT | KEY_R)) slideMenu(1);
    dragMenu();
    if (!(isMenuHeld_ && isMenuDragged_)) {
        menuScroll_ += (menuTarget_ - menuScroll_) * (1.0f - std::exp(-frameMs_ / 80.0f));
        if (std::fabs(menuTarget_ - menuScroll_) < 0.002f && !isMenuHeld_) {
            menuTarget_ = modeAt(menuTarget_);
            menuScroll_ = static_cast<float>(menuTarget_);
        }
    }
    menuFocus_ = modeAt(menuTarget_);
    if (input_.pressed(KEY_A)) {
        audio_.play("click");
        enterMode(menuFocus_);
    }
}

void App::renderTopMenu() {
    drawBackdrop("menu", false);
    drawTitleBar(i18n_.app("title"));
    // All the modes. The one below comes closer.
    for (int i = 0; i < 3; ++i) {
        const float near = closeness(i, menuScroll_), w = 108 + near * 20, h = 118 + near * 26;
        const float x = 72 + i * 128 - w / 2, y = 130 - h / 2;
        paint_.setDepth(-0.2f + near * 0.9f);
        paint_.setAlpha(near);
        drawFocus(x, y, w, h, 16);
        paint_.setAlpha(1);
        drawModeCard(x, y, w, h, i, userCount(i));
    }
}

void App::renderBottomMenu() {
    drawBackdrop("menu", true);
    const bool canReturn = config_.canReturn();
    const auto layout = menuLayout(canReturn);
    const int middle = static_cast<int>(std::lround(menuScroll_));
    for (int i = middle - 1; i <= middle + 1; ++i) {
        const float x = (320 - MENU_CARD) / 2 + (i - menuScroll_) * MENU_STEP;
        if (x >= 320 || x + MENU_CARD <= 0) continue;
        const int mode = modeAt(i);
        paint_.setAlpha(1.0f - std::min(1.0f, std::fabs(i - menuScroll_)));
        drawFocus(x, layout.top, MENU_CARD, layout.height, 16);
        paint_.setAlpha(1);
        drawModeCard(x, layout.top, MENU_CARD, layout.height, mode, userCount(mode));
        const bool isPressed = isMenuHeld_ && !isMenuDragged_ && menuHeldX_ >= x && menuHeldX_ <= x + MENU_CARD;
        if (isPressed) paint_.round(x, layout.top, MENU_CARD, layout.height, 16, rgb(0x000000, 48));
    }
    for (int i = 0; i < 3; ++i) {
        const float near = closeness(i, menuScroll_), width = 8 + near * 12;
        // The dots before a wide one keep their distance.
        float x = 160 - (3 * 8 + 12 + 2 * 8) / 2.0f;
        for (int before = 0; before < i; ++before) x += 16 + closeness(before, menuScroll_) * 12;
        paint_.round(x, layout.dots, width, 8, 4, near > 0.5f ? HOT_PINK : BRAND);
    }
    drawNavigation(true);
    drawFooter(true);
    if (canReturn && drawMainAction(60, 178, 200, 34, returnLabel(config_.language) + i18n_.modeName(config_.lastMode))) {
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
