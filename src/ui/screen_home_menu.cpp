#include "app.hpp"
#include <cmath>

namespace gf {

// Home screen
void App::updateHome() {
    if (input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = true;
        return;
    }
    if (input_.pressed(KEY_START)) {
        quit_ = true;
        return;
    }
    if (input_.pressed(KEY_UP)) homeFocus_ = (homeFocus_ + 3) % 4;
    if (input_.pressed(KEY_DOWN)) homeFocus_ = (homeFocus_ + 1) % 4;
    if (input_.pressed(KEY_A)) {
        audio_.play("click");
        if (homeFocus_ == 0) {
            std::string name;
            if (showKeyboard(i18n_.home("userName"), config_.playerName, 16, name)) {
                config_.playerName = name;
                config_.save();
            }
        } else if (homeFocus_ == 1) {
            config_.serverProfile = (config_.serverProfile == "official") ? "dogfield" : "official";
            config_.save();
            net_.rebuildBackend();
            signedInOnce_ = false;
        } else if (homeFocus_ == 2) {
            if (!isBusy_) {
                if (config_.playerName.empty()) {
                    std::string name;
                    if (showKeyboard(i18n_.home("userName"), "", 16, name) && !name.empty()) {
                        config_.playerName = name;
                        config_.save();
                    }
                }
                if (!config_.playerName.empty()) {
                    isBusy_ = true;
                    net_.signInAsync();
                } else {
                    setStatus("Please enter a player name", 2500.0f);
                }
            }
        } else if (homeFocus_ == 3) {
            page_ = Page::Settings;
        }
    }
}

void App::renderTopHome(int) {
    if (assets_.hasSprite("screens/home")) {
        gfx_.drawSprite(assets_.getSprite("screens/home"), 0, 0, 400, 240, -1.5f);
    }
    gfx_.drawRect(0, 0, 400, 240, C2D_Color32(10, 14, 24, 110), -1.0f);

    if (assets_.hasSprite("logo")) {
        float bob = std::sin(timeSec_ * 2.0f) * 4.0f;
        float tilt = std::sin(timeSec_ * 1.3f) * 8.0f;
        gfx_.draw3DImage(assets_.getSprite("logo"), 200.0f, 88.0f + bob, 0.7f, 256.0f, 96.0f, tilt, 0.0f, 0.0f);
    }

    std::string srvText = config_.serverProfile == "official"
        ? "Server: godfield.net (Official)"
        : ("Server: " + config_.dogfieldUrl);
    assets_.drawTextFitted(srvText, 200.0f + gfx_.parallaxX(0.3f), 165.0f, 0.7f, 360.0f, 0.45f, C2D_Color32(220, 235, 255, 255), true);
    assets_.drawTextFitted("God Field 3DS  |  Vanilla + Dogfield Port", 200.0f + gfx_.parallaxX(0.2f), 186.0f, 0.7f, 360.0f, 0.38f, C2D_Color32(180, 195, 220, 255), true);
}

void App::renderBottomHome() {
    assets_.drawTextShadow("God Field (New 3DS)", 14.0f, 10.0f, 0.7f, 0.56f, C2D_Color32(255, 230, 140, 255));

    // Name field
    std::string nameDisp = config_.playerName.empty() ? ("<Tap to enter " + i18n_.home("userName") + ">") : config_.playerName;
    if (drawButton(14, 38, 292, 32, nameDisp, C2D_Color32(36, 44, 62, 255), C2D_Color32(255, 255, 255, 255), homeFocus_ == 0)) {
        audio_.play("click");
        homeFocus_ = 0;
        std::string name;
        if (showKeyboard(i18n_.home("userName"), config_.playerName, 16, name)) {
            config_.playerName = name;
            config_.save();
        }
    }

    // Server toggle + Edit URL
    std::string srvBtn = config_.serverProfile == "official" ? "Server: godfield.net" : "Server: Custom Dogfield";
    if (drawButton(14, 78, 210, 30, srvBtn, C2D_Color32(42, 58, 86, 255), C2D_Color32(255, 255, 255, 255), homeFocus_ == 1, 0.42f)) {
        audio_.play("click");
        homeFocus_ = 1;
        config_.serverProfile = (config_.serverProfile == "official") ? "dogfield" : "official";
        config_.save();
        net_.rebuildBackend();
        signedInOnce_ = false;
    }
    if (drawButton(230, 78, 76, 30, "URL", C2D_Color32(55, 55, 78, 255), C2D_Color32(255, 255, 255, 255), false, 0.42f)) {
        std::string url;
        if (showKeyboard("Dogfield Server URL", config_.dogfieldUrl, 128, url) && !url.empty()) {
            config_.dogfieldUrl = url;
            config_.serverProfile = "dogfield";
            config_.save();
            net_.rebuildBackend();
            signedInOnce_ = false;
        }
    }

    // Enter button
    std::string enterLabel = isBusy_ ? "Connecting..." : i18n_.home("enter");
    if (drawButton(14, 118, 292, 42, enterLabel, C2D_Color32(45, 115, 75, 255), C2D_Color32(255, 255, 255, 255), homeFocus_ == 2, 0.56f)) {
        audio_.play("click");
        homeFocus_ = 2;
        if (!isBusy_) {
            if (config_.playerName.empty()) {
                std::string name;
                if (showKeyboard(i18n_.home("userName"), "", 16, name) && !name.empty()) {
                    config_.playerName = name;
                    config_.save();
                }
            }
            if (!config_.playerName.empty()) {
                isBusy_ = true;
                net_.signInAsync();
            } else {
                setStatus("Please enter a player name", 2500.0f);
            }
        }
    }

    // Settings & Bible
    if (drawButton(14, 170, 140, 32, i18n_.app("settings"), C2D_Color32(55, 62, 82, 255), C2D_Color32(255, 255, 255, 255), homeFocus_ == 3)) {
        audio_.play("click");
        page_ = Page::Settings;
    }
    if (drawButton(166, 170, 140, 32, i18n_.app("reference") + " (Y)", C2D_Color32(85, 65, 45, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        bibleOpen_ = true;
    }

    assets_.drawText("START: Exit   SELECT: Toggle 3D", 14.0f, 214.0f, 0.7f, 0.36f, C2D_Color32(160, 170, 190, 255));
}

// Menu screen
void App::updateMenu() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        net_.stopAllWatches();
        page_ = Page::Home;
        return;
    }
    if (input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = true;
        return;
    }
    if (input_.pressed(KEY_UP)) menuFocus_ = (menuFocus_ + 2) % 3;
    if (input_.pressed(KEY_DOWN)) menuFocus_ = (menuFocus_ + 1) % 3;
    if (input_.pressed(KEY_A) && !isBusy_) {
        audio_.play("click");
        const auto& modes = menuModes();
        const auto& m = modes[menuFocus_];
        if (m.isQueue) {
            enterDuel();
        } else if (m.key == "private") {
            std::string pw;
            if (showKeyboard(i18n_.menu("roomPassword"), config_.roomPassword, 20, pw) && !pw.empty()) {
                config_.roomPassword = pw;
                config_.save();
                isBusy_ = true;
                pendingCreateMode_ = "private";
                createRoomTag_ = net_.callFunctionAsync("create-room", {
                    {"mode", "private"},
                    {"userName", config_.playerName},
                    {"password", pw}
                });
            }
        } else {
            isBusy_ = true;
            pendingCreateMode_ = m.key;
            createRoomTag_ = net_.callFunctionAsync("create-room", {
                {"mode", m.key},
                {"userName", config_.playerName}
            });
        }
    }
}

void App::renderTopMenu(int) {
    if (assets_.hasSprite("screens/menu")) {
        gfx_.drawSprite(assets_.getSprite("screens/menu"), 0, 0, 400, 240, -1.5f);
    }
    gfx_.drawRect(0, 0, 400, 240, C2D_Color32(12, 16, 28, 125), -1.0f);

    const auto& modes = menuModes();
    const auto& m = modes[menuFocus_];
    float px = gfx_.parallaxX(0.4f);
    gfx_.drawRectOutline(36 + px, 38, 328, 150, C2D_Color32(20, 26, 40, 220), C2D_Color32(120, 150, 200, 255), 2.0f);
    assets_.drawTextFitted(i18n_.modeName(m.key), 200.0f + px, 52.0f, 0.7f, 300.0f, 0.72f, C2D_Color32(255, 225, 130, 255), true);
    int cnt = userCounts_.count(m.key) ? userCounts_.at(m.key) : 0;
    std::string cntStr = I18n::replaceFirst(i18n_.menu("userCount"), "{{count}}", std::to_string(cnt));
    assets_.drawTextFitted(cntStr, 200.0f + px, 94.0f, 0.7f, 280.0f, 0.48f, C2D_Color32(160, 230, 190, 255), true);
    assets_.drawTextFitted(i18n_.modeDesc(m.key), 200.0f + px, 128.0f, 0.7f, 300.0f, 0.44f, C2D_Color32(220, 225, 240, 255), true);
}

void App::renderBottomMenu() {
    assets_.drawTextShadow("Player: " + config_.playerName, 14.0f, 8.0f, 0.7f, 0.46f, C2D_Color32(220, 235, 255, 255));

    const auto& modes = menuModes();
    for (int i = 0; i < (int)modes.size(); ++i) {
        const auto& m = modes[i];
        int cnt = userCounts_.count(m.key) ? userCounts_.at(m.key) : 0;
        std::string label = i18n_.modeName(m.key) + "  (" + std::to_string(cnt) + ")";
        uint32_t bg = (i == 0) ? C2D_Color32(45, 95, 70, 255) : (i == 1 ? C2D_Color32(95, 55, 55, 255) : C2D_Color32(55, 70, 110, 255));
        if (drawButton(14, 34 + i * 44, 292, 38, label, bg, C2D_Color32(255, 255, 255, 255), menuFocus_ == i, 0.50f)) {
            audio_.play("click");
            menuFocus_ = i;
            if (m.isQueue) {
                enterDuel();
            } else if (m.key == "private") {
                std::string pw;
                if (showKeyboard(i18n_.menu("roomPassword"), config_.roomPassword, 20, pw) && !pw.empty()) {
                    config_.roomPassword = pw;
                    config_.save();
                    isBusy_ = true;
                    pendingCreateMode_ = "private";
                    createRoomTag_ = net_.callFunctionAsync("create-room", {
                        {"mode", "private"},
                        {"userName", config_.playerName},
                        {"password", pw}
                    });
                }
            } else {
                isBusy_ = true;
                pendingCreateMode_ = m.key;
                createRoomTag_ = net_.callFunctionAsync("create-room", {
                    {"mode", m.key},
                    {"userName", config_.playerName}
                });
            }
        }
    }

    if (!config_.lastMode.empty() && !config_.lastRoomId.empty()) {
        if (drawButton(14, 168, 292, 28, "Reconnect Last Battle (" + config_.lastMode + ")", C2D_Color32(120, 85, 35, 255), C2D_Color32(255, 255, 255, 255), false, 0.40f)) {
            audio_.play("click");
            openRoom(config_.lastMode, config_.lastRoomId);
        }
    }

    if (drawButton(14, 204, 90, 28, "Back (B)", C2D_Color32(60, 70, 90, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        net_.stopAllWatches();
        page_ = Page::Home;
    }
    if (drawButton(115, 204, 90, 28, i18n_.app("settings"), C2D_Color32(55, 62, 82, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        page_ = Page::Settings;
    }
    if (drawButton(216, 204, 90, 28, i18n_.app("reference"), C2D_Color32(85, 65, 45, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        bibleOpen_ = true;
    }
}

// Royal Duel screen
void App::updateDuel() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        enterMenu();
        return;
    }
    if (input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = true;
        return;
    }
    if (input_.pressed(KEY_A) && !duelSearching_) {
        audio_.play("click");
        duelSearching_ = true;
        pendingCreateMode_ = "duel";
        createRoomTag_ = net_.callFunctionAsync("create-room", {
            {"mode", "duel"},
            {"userName", config_.playerName},
            {"lang", config_.language}
        });
    }
}

void App::renderTopDuel(int) {
    if (assets_.hasSprite("screens/menu")) {
        gfx_.drawSprite(assets_.getSprite("screens/menu"), 0, 0, 400, 240, -1.5f);
    }
    gfx_.drawRect(0, 0, 400, 240, C2D_Color32(12, 16, 28, 135), -1.0f);

    float px = gfx_.parallaxX(0.3f);
    assets_.drawTextShadow(i18n_.modeName("duel"), 20.0f + px, 12.0f, 0.7f, 0.62f, C2D_Color32(255, 220, 120, 255));

    if (duelHasRecord_) {
        std::string rec = i18n_.duel("rating") + ": " + std::to_string(duelRating_) +
            "   (" + I18n::replaceFirst(i18n_.duel("gameCount"), "{{count}}", std::to_string(duelGames_)) + ")";
        assets_.drawText(rec, 20.0f + px, 42.0f, 0.7f, 0.44f, C2D_Color32(170, 240, 200, 255));
    }

    gfx_.drawRectOutline(20 + px, 68, 360, 152, C2D_Color32(18, 22, 34, 215), C2D_Color32(95, 115, 150, 255));
    assets_.drawText("Top Rankings", 30.0f + px, 74.0f, 0.7f, 0.44f, C2D_Color32(255, 220, 130, 255));
    int maxRows = std::min<int>(6, duelRankings_.size());
    for (int i = 0; i < maxRows; ++i) {
        const auto& r = duelRankings_[i];
        float y = 98.0f + i * 20.0f;
        assets_.drawText("#" + std::to_string(r.rank), 32.0f + px, y, 0.7f, 0.40f, C2D_Color32(200, 200, 215, 255));
        assets_.drawTextFitted(r.name, 76.0f + px, y, 0.7f, 200.0f, 0.40f, C2D_Color32(240, 240, 255, 255));
        assets_.drawText(std::to_string(r.score), 320.0f + px, y, 0.7f, 0.40f, C2D_Color32(160, 235, 180, 255));
    }
}

void App::renderBottomDuel() {
    assets_.drawTextShadow(i18n_.modeName("duel"), 14.0f, 12.0f, 0.7f, 0.56f, C2D_Color32(255, 225, 130, 255));
    std::string btnLabel = duelSearching_ ? "Searching..." : i18n_.duel("start");
    if (drawButton(20, 60, 280, 52, btnLabel, C2D_Color32(140, 55, 55, 255), C2D_Color32(255, 255, 255, 255), true, 0.58f)) {
        if (!duelSearching_) {
            audio_.play("click");
            duelSearching_ = true;
            pendingCreateMode_ = "duel";
            createRoomTag_ = net_.callFunctionAsync("create-room", {
                {"mode", "duel"},
                {"userName", config_.playerName},
                {"lang", config_.language}
            });
        }
    }

    if (drawButton(20, 126, 135, 32, "Refresh Ranks", C2D_Color32(50, 65, 95, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        duelRankTag_ = net_.readDocAsync("rankings/duel");
    }
    if (drawButton(165, 126, 135, 32, i18n_.app("reference"), C2D_Color32(85, 65, 45, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        bibleOpen_ = true;
    }

    if (drawButton(20, 198, 100, 30, "Back (B)", C2D_Color32(60, 70, 90, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        enterMenu();
    }
}

} // namespace gf
