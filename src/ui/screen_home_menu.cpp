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

void App::updateMenu() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return goHome();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    if (input_.pressed(KEY_LEFT) || input_.pressed(KEY_UP)) menuFocus_ = (menuFocus_ + 2) % 3;
    if (input_.pressed(KEY_RIGHT) || input_.pressed(KEY_DOWN)) menuFocus_ = (menuFocus_ + 1) % 3;
    if (input_.pressed(KEY_A)) {
        audio_.play("click");
        enterMode(menuFocus_);
    }
}

void App::renderTopMenu() {
    drawBackdrop("menu", false);
    drawTitleBar(i18n_.app("title"));
    paint_.setDepth(0.4f);
    drawModeCard(70, 58, 260, 128, menuFocus_, userCount(menuFocus_));
}

void App::renderBottomMenu() {
    drawBackdrop("menu", true);
    drawNavigation(true);
    drawFooter(true);
    const bool canReturn = config_.canReturn();
    const float top = canReturn ? 40 : 56;
    for (int i = 0; i < 3; ++i) {
        const float x = 8 + i * 103;
        if (menuFocus_ == i) drawFocus(x, top, 98, 122, 16);
        drawModeCard(x, top, 98, 122, i, userCount(i));
        if (press(x, top, 98, 122, 16)) {
            audio_.play("click");
            menuFocus_ = i;
            enterMode(i);
        }
    }
    if (canReturn && drawMainAction(60, 174, 200, 34, returnLabel(config_.language) + i18n_.modeName(config_.lastMode))) {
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
