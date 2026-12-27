#include "app.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include "game/decode.hpp"
#include "game/rules_engine.hpp"

namespace gf {

App::App(AudioManager& audio, Assets& assets, StereoRenderer& gfx)
    : audio_(audio), assets_(assets), gfx_(gfx), net_(config_, accounts_)
{}

App::~App() {
    net_.shutdown();
}

bool App::init() {
    config_.load();
    accounts_.load();

    audio_.setVolume(config_.volume);
    audio_.setMuted(config_.muted);
    gfx_.setDepthScale(config_.depth3d);

    loadLanguage(config_.language);
    net_.init();
    return true;
}

void App::loadLanguage(const std::string& langKey) {
    auto readJson = [](const std::string& path, nlohmann::json& out) -> bool {
        std::ifstream f(path);
        if (!f.is_open()) return false;
        try { f >> out; return true; } catch (...) { return false; }
    };

    nlohmann::json enJson, activeJson;
    if (!readJson("romfs:/i18n/en.json", enJson)) return;
    std::string activePath = "romfs:/i18n/" + langKey + ".json";
    if (!readJson(activePath, activeJson)) activeJson = enJson;

    if (activeJson.contains("items") && activeJson["items"].is_array()) {
        catalog_.loadFromJson(activeJson["items"]);
    } else if (enJson.contains("items") && enJson["items"].is_array()) {
        catalog_.loadFromJson(enJson["items"]);
    }
    i18n_.setLanguageKey(langKey);
    i18n_.loadFromJson(enJson, activeJson);
}

void App::setStatus(const std::string& msg, float durationMs) {
    statusBanner_ = msg;
    statusTimerMs_ = durationMs;
}

void App::update(float dtMs) {
    timeSec_ += dtMs * 0.001f;
    if (statusTimerMs_ > 0.0f) {
        statusTimerMs_ -= dtMs;
        if (statusTimerMs_ <= 0.0f) statusBanner_.clear();
    }

    input_.update();
    if (input_.pressed(KEY_SELECT) && page_ != Page::Room) {
        // Quick toggle 3D depth multiplier
        config_.depth3d = (config_.depth3d > 0.5f) ? 0.0f : 1.0f;
        gfx_.setDepthScale(config_.depth3d);
        setStatus(config_.depth3d > 0.5f ? "3D Depth: ON" : "3D Depth: OFF", 1200.0f);
    }

    processNetEvents();

    if (battle_) {
        battle_->update(dtMs);
        while (auto snd = battle_->popSound()) {
            audio_.play(*snd);
        }
    }

    if (bibleOpen_) {
        updateBible();
        return;
    }

    switch (page_) {
        case Page::Home:     updateHome(); break;
        case Page::Menu:     updateMenu(); break;
        case Page::Duel:     updateDuel(); break;
        case Page::Room:     updateRoom(dtMs); break;
        case Page::Settings: updateSettings(); break;
    }
}

void App::processNetEvents() {
    NetEvent ev;
    while (net_.pollEvent(ev)) {
        if (ev.type == NetEventType::SignInResult) {
            isBusy_ = false;
            if (ev.ok) {
                if (!signedInOnce_) {
                    signedInOnce_ = true;
                    net_.callFunctionAsync("update-account", nlohmann::json::object());
                }
                if (page_ == Page::Home) enterMenu();
            } else {
                setStatus("Sign-in failed: " + ev.error, 4000.0f);
            }
        } else if (ev.type == NetEventType::DeleteAccountResult) {
            isBusy_ = false;
            if (ev.ok) {
                signedInOnce_ = false;
                config_.lastMode.clear();
                config_.lastRoomId.clear();
                config_.save();
                setStatus("Account deleted", 2500.0f);
                page_ = Page::Home;
            } else {
                setStatus("Delete failed: " + ev.error, 3500.0f);
            }
        } else if (ev.type == NetEventType::FunctionResult) {
            if (ev.tag == createRoomTag_ && createRoomTag_ != 0) {
                createRoomTag_ = 0;
                isBusy_ = false;
                duelSearching_ = false;
                if (ev.ok && ev.data.contains("roomId") && ev.data["roomId"].is_string()) {
                    openRoom(pendingCreateMode_, ev.data["roomId"].get<std::string>());
                } else {
                    setStatus("Create room failed: " + (ev.error.empty() ? std::to_string(ev.status) : ev.error), 3500.0f);
                }
            } else if (ev.tag == duelRecordTag_ && duelRecordTag_ != 0) {
                duelRecordTag_ = 0;
                if (ev.ok) {
                    duelHasRecord_ = true;
                    duelRating_ = BASE_RATING + ev.data.value("rating", 0);
                    duelGames_ = ev.data.value("gameCount", 0);
                }
            } else if (!ev.ok && page_ == Page::Room && ev.actionOrPath != "keep-alive") {
                setStatus("Server error: " + ev.error, 3000.0f);
            }
        } else if (ev.type == NetEventType::DocResult) {
            if (ev.tag == duelRankTag_ && duelRankTag_ != 0) {
                duelRankTag_ = 0;
                duelRankings_.clear();
                if (ev.ok && ev.data.contains("rankings") && ev.data["rankings"].is_array()) {
                    int idx = 1;
                    for (const auto& r : ev.data["rankings"]) {
                        RankingRow row;
                        row.rank = r.value("rank", idx);
                        row.name = r.value("name", "");
                        row.score = BASE_RATING + r.value("rating", 0);
                        duelRankings_.push_back(std::move(row));
                        ++idx;
                    }
                }
            }
        } else if (ev.type == NetEventType::WatchSnapshot) {
            if (ev.watchSlot == 0) {
                if (page_ == Page::Menu) {
                    for (const auto& m : menuModes()) {
                        if (ev.data.contains(m.key) && ev.data[m.key].is_number_integer()) {
                            userCounts_[m.key] = ev.data[m.key].get<int>();
                        }
                    }
                } else if (page_ == Page::Room) {
                    handleRoomSnapshot(ev.data);
                }
            } else if ((ev.watchSlot == 1 || ev.watchSlot == 2) && page_ == Page::Room) {
                handleChatSnapshot(ev.watchSlot, ev.data);
            }
        }
    }
}

void App::enterMenu() {
    net_.stopAllWatches();
    page_ = Page::Menu;
    menuFocus_ = 0;
    net_.startWatch(0, "status/user_count");
}

void App::enterDuel() {
    net_.stopAllWatches();
    page_ = Page::Duel;
    duelSearching_ = false;
    duelHasRecord_ = false;
    duelRankings_.clear();
    duelRecordTag_ = net_.callFunctionAsync("get-record", {{"mode", "duel"}});
    duelRankTag_ = net_.readDocAsync("rankings/duel");
}

void App::openRoom(const std::string& mode, const std::string& roomId) {
    net_.stopAllWatches();
    page_ = Page::Room;
    roomMode_ = mode;
    roomId_ = roomId;
    roomIsPrivate_ = (mode == "private");
    roomJoining_ = false;
    roomLeaving_ = false;
    roomWasMember_ = false;
    keepAliveTimerMs_ = 0.0f;
    roomState_ = RoomState{};
    battle_.reset();
    lastGameUpdateCount_ = 0;
    chatLog_.clear();
    chatToTeam_ = false;
    chatHidden_ = false;
    chatTeamKey_ = 0;
    battleTab_ = BattleTab::Hand;
    exchangeOpen_ = false;

    net_.startWatch(0, "modes/" + mode + "/rooms/" + roomId);
    if (roomIsPrivate_) {
        net_.startWatch(1, "modes/" + mode + "/rooms/" + roomId + "/messages/all");
    }
}

void App::leaveRoom() {
    config_.lastMode.clear();
    config_.lastRoomId.clear();
    config_.save();
    if (!roomLeaving_) {
        roomLeaving_ = true;
        sendRoomAction("leave-room");
    }
    battle_.reset();
    net_.stopAllWatches();
    if (roomMode_ == "duel") enterDuel();
    else enterMenu();
}

void App::sendRoomAction(const std::string& action, const nlohmann::json& extra) {
    keepAliveTimerMs_ = 0.0f;
    nlohmann::json payload = extra.is_object() ? extra : nlohmann::json::object();
    payload["mode"] = roomMode_;
    payload["roomId"] = roomId_;
    net_.callFunctionAsync(action, payload);
}

void App::handleRoomSnapshot(const nlohmann::json& doc) {
    if (doc.empty()) {
        if (roomWasMember_ || roomLeaving_) {
            battle_.reset();
            net_.stopAllWatches();
            if (roomMode_ == "duel") enterDuel();
            else enterMenu();
        }
        return;
    }

    roomState_ = decodeLobbyState(doc);
    std::string uid = net_.userId();
    bool isMember = false;
    for (const auto& u : roomState_.users) {
        if (u.userId == uid) { isMember = true; break; }
    }

    bool isDropped = std::find(roomState_.droppedUserIds.begin(), roomState_.droppedUserIds.end(), uid) != roomState_.droppedUserIds.end();
    if (!isMember) {
        if ((roomWasMember_ && !isDropped) || roomLeaving_) {
            battle_.reset();
            net_.stopAllWatches();
            if (roomMode_ == "duel") enterDuel();
            else enterMenu();
            return;
        }
        if (!roomJoining_) {
            roomJoining_ = true;
            sendRoomAction("join-room", {{"userName", config_.playerName}});
        }
        return;
    }

    roomJoining_ = false;
    roomWasMember_ = true;

    if (roomState_.game.has_value()) {
        const GameState& gs = *roomState_.game;
        if (!battle_) {
            battle_ = std::make_unique<BattleSession>(catalog_, Rules::forMode(roomMode_), uid, roomMode_ == "duel");
            lastGameUpdateCount_ = 0;
        }
        if (gs.updateCount != lastGameUpdateCount_) {
            lastGameUpdateCount_ = gs.updateCount;
            battle_->receive(gs);
        }
        if (battle_->self() && !battle_->isOver()) {
            if (config_.lastMode != roomMode_ || config_.lastRoomId != roomId_) {
                config_.lastMode = roomMode_;
                config_.lastRoomId = roomId_;
                config_.save();
            }
        } else if (!config_.lastRoomId.empty()) {
            config_.lastMode.clear();
            config_.lastRoomId.clear();
            config_.save();
        }

        if (roomIsPrivate_ && battle_->self()) {
            int t = battle_->self()->team;
            if (t > 0 && t != chatTeamKey_) {
                chatTeamKey_ = t;
                net_.startWatch(2, "modes/" + roomMode_ + "/rooms/" + roomId_ + "/messages/team" + std::to_string(t));
            } else if (t == 0 && chatTeamKey_ != 0) {
                chatTeamKey_ = 0;
                net_.stopWatch(2);
                chatToTeam_ = false;
            }
        }
    } else {
        battle_.reset();
        lastGameUpdateCount_ = 0;
        if (chatTeamKey_ != 0) {
            chatTeamKey_ = 0;
            net_.stopWatch(2);
            chatToTeam_ = false;
        }
    }
}

void App::handleChatSnapshot(int slot, const nlohmann::json& doc) {
    if (!doc.is_object() || !doc.contains("userId") || !doc.contains("text")) return;
    std::string uid = doc.value("userId", "");
    std::string txt = doc.value("text", "");
    if (uid.empty() || txt.empty()) return;

    std::string sender = doc.value("name", "");
    if (sender.empty()) {
        for (const auto& u : roomState_.users) {
            if (u.userId == uid) { sender = u.displayName; break; }
        }
    }
    if (sender.empty()) sender = "Player";

    ChatMessage msg;
    msg.userId = uid;
    msg.messageText = txt;
    msg.sender = sender;
    msg.isTeamMessage = (slot == 2);
    chatLog_.push_back(std::move(msg));
    if (chatLog_.size() > 40) chatLog_.erase(chatLog_.begin());
}

bool App::drawButton(float x, float y, float w, float h, const std::string& label, uint32_t bg, uint32_t fg, bool focused, float scale) {
    uint32_t border = focused ? C2D_Color32(255, 220, 80, 255) : C2D_Color32(95, 110, 140, 255);
    gfx_.drawRectOutline(x, y, w, h, bg, border, focused ? 2.0f : 1.5f);
    assets_.drawTextFitted(label, x + w * 0.5f, y + (h - 14.0f) * 0.5f, 0.6f, w - 10.0f, scale, fg, true);
    return input_.tapped(x, y, w, h);
}

void App::drawCardThumb(const ItemDefinition* model, float x, float y, float w, float h, bool selected, int order, bool disabled, bool disguised, bool used) {
    uint32_t bg = selected ? C2D_Color32(65, 95, 140, 255) : C2D_Color32(36, 42, 56, 255);
    uint32_t border = selected ? C2D_Color32(255, 220, 80, 255)
        : (model && !model->element.empty() ? elementColorRGBA(model->element) : C2D_Color32(85, 95, 120, 255));
    gfx_.drawRectOutline(x, y, w, h, bg, border, selected ? 2.0f : 1.2f);

    if (model) {
        std::string key = model->imageKey();
        if (assets_.hasSprite(key)) {
            uint32_t tint = disabled ? C2D_Color32(120, 120, 120, 180) : C2D_Color32(255, 255, 255, 255);
            gfx_.drawSprite(assets_.getSprite(key), x + 4.0f, y + 3.0f, w - 8.0f, w - 8.0f, 0.0f, tint);
        }
        // Compact stat badge at bottom
        std::string stat;
        if (model->attack > 0) stat = "A" + std::to_string(model->attack);
        else if (model->defense > 0) stat = "D" + std::to_string(model->defense);
        else if (model->cost > 0) stat = "M" + std::to_string(model->cost);
        else if (model->price > 0) stat = "$" + std::to_string(model->price);
        if (!stat.empty()) {
            assets_.drawTextFitted(stat, x + w * 0.5f, y + h - 13.0f, 0.6f, w - 4.0f, 0.34f, C2D_Color32(235, 240, 255, 255), true);
        }
    }
    if (selected && order > 0) {
        gfx_.drawRect(x + 2.0f, y + 2.0f, 13.0f, 13.0f, C2D_Color32(255, 200, 40, 255));
        assets_.drawText(std::to_string(order), x + 5.0f, y + 2.0f, 0.7f, 0.36f, C2D_Color32(10, 10, 20, 255));
    }
    if (disguised) {
        assets_.drawText("?", x + w - 10.0f, y + 2.0f, 0.7f, 0.38f, C2D_Color32(255, 160, 40, 255));
    }
    if (used) {
        gfx_.drawRect(x + 2.0f, y + h - 13.0f, 10.0f, 10.0f, C2D_Color32(160, 80, 200, 200));
    }
}

void App::render() {
    gfx_.beginFrame();

    // Top screen (Left + Right eye)
    for (int eye = 0; eye < 2; ++eye) {
        if (!gfx_.beginTopEye(eye)) continue;
        if (bibleOpen_) {
            renderTopBible(eye);
        } else {
            switch (page_) {
                case Page::Home:     renderTopHome(eye); break;
                case Page::Menu:     renderTopMenu(eye); break;
                case Page::Duel:     renderTopDuel(eye); break;
                case Page::Room:     battle_ ? renderTopBattle(eye) : renderTopRoomLobby(eye); break;
                case Page::Settings: renderTopHome(eye); break;
            }
        }
        if (!statusBanner_.empty()) {
            gfx_.drawRect(20.0f, 212.0f, 360.0f, 22.0f, C2D_Color32(15, 18, 26, 220), 0.9f);
            assets_.drawTextFitted(statusBanner_, 200.0f + gfx_.parallaxX(0.9f), 215.0f, 0.8f, 340.0f, 0.42f, C2D_Color32(255, 220, 100, 255), true);
        }
    }

    // Bottom screen
    gfx_.beginBottom();
    if (bibleOpen_) {
        renderBottomBible();
    } else {
        switch (page_) {
            case Page::Home:     renderBottomHome(); break;
            case Page::Menu:     renderBottomMenu(); break;
            case Page::Duel:     renderBottomDuel(); break;
            case Page::Room:     battle_ ? renderBottomBattle() : renderBottomRoomLobby(); break;
            case Page::Settings: renderBottomSettings(); break;
        }
    }

    gfx_.endFrame();
}

// Bible overlay
void App::updateBible() {
    if (input_.pressed(KEY_B) || input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = false;
        return;
    }
    if (input_.pressed(KEY_L)) {
        audio_.play("click");
        bibleCatIdx_ = (bibleCatIdx_ + 7) % 8;
        bibleSelectedIdx_ = 0;
        bibleScroll_ = 0.0f;
    }
    if (input_.pressed(KEY_R)) {
        audio_.play("click");
        bibleCatIdx_ = (bibleCatIdx_ + 1) % 8;
        bibleSelectedIdx_ = 0;
        bibleScroll_ = 0.0f;
    }
    if (input_.touchHeld && std::abs(input_.dragDy) > 0.5f) {
        bibleScroll_ = std::max(0.0f, bibleScroll_ - input_.dragDy);
    }
}

void App::renderTopBible(int) {
    const auto& cats = allCategories();
    const std::string& cat = cats[bibleCatIdx_];
    std::vector<const ItemDefinition*> items;
    for (const auto& m : catalog_.models()) {
        if (m.shownCategory() == cat) items.push_back(&m);
    }
    gfx_.drawRect(0, 0, 400, 240, C2D_Color32(18, 22, 32, 255), -1.0f);
    assets_.drawTextShadow(i18n_.reference(cat), 20.0f + gfx_.parallaxX(0.3f), 12.0f, 0.7f, 0.6f, C2D_Color32(255, 220, 120, 255));

    if (bibleSelectedIdx_ >= 0 && bibleSelectedIdx_ < (int)items.size()) {
        const auto* m = items[bibleSelectedIdx_];
        std::string key = m->imageKey();
        if (assets_.hasSprite(key)) {
            gfx_.draw3DImage(assets_.getSprite(key), 80.0f, 118.0f, 0.5f, 96.0f, 96.0f, std::sin(timeSec_ * 1.5f) * 12.0f, 0.0f, 0.0f);
        }
        float rx = 155.0f + gfx_.parallaxX(0.2f);
        assets_.drawTextShadow(m->name, rx, 50.0f, 0.7f, 0.58f, C2D_Color32(255, 255, 255, 255));
        std::string stats;
        if (m->attack > 0) stats += "ATK " + std::to_string(m->attack) + "  ";
        if (m->hitRate > 0) stats += "HIT " + std::to_string(m->hitRate) + "%  ";
        if (m->defense > 0) stats += "DEF " + std::to_string(m->defense) + "  ";
        if (m->cost > 0) stats += "MP " + std::to_string(m->cost) + "  ";
        if (m->price > 0) stats += "Price " + std::to_string(m->price);
        assets_.drawText(stats, rx, 80.0f, 0.7f, 0.45f, C2D_Color32(180, 220, 255, 255));

        if (!m->element.empty()) {
            assets_.drawText(i18n_.elementName(m->element), rx, 102.0f, 0.7f, 0.45f, elementColorRGBA(m->element));
        }
        if (!m->ability.empty()) {
            assets_.drawTextFitted(i18n_.abilityText(m->ability), rx, 130.0f, 0.7f, 225.0f, 0.43f, C2D_Color32(230, 230, 230, 255));
        }
        if (!m->guardian.empty()) {
            assets_.drawTextFitted(i18n_.guardianDesc(m->guardian), rx, 154.0f, 0.7f, 225.0f, 0.40f, C2D_Color32(200, 235, 200, 255));
        }
        if (!m->curse.empty()) {
            assets_.drawTextFitted(i18n_.curseDesc(m->curse), rx, 178.0f, 0.7f, 225.0f, 0.40f, C2D_Color32(235, 190, 235, 255));
        }
    }
}

void App::renderBottomBible() {
    const auto& cats = allCategories();
    const std::string& cat = cats[bibleCatIdx_];
    std::vector<const ItemDefinition*> items;
    for (const auto& m : catalog_.models()) {
        if (m.shownCategory() == cat) items.push_back(&m);
    }

    // Category tabs
    for (int i = 0; i < 8; ++i) {
        float x = 4.0f + (i % 4) * 78.0f;
        float y = 4.0f + (i / 4) * 22.0f;
        if (drawButton(x, y, 75.0f, 20.0f, cats[i], i == bibleCatIdx_ ? C2D_Color32(60, 90, 140, 255) : C2D_Color32(34, 40, 52, 255), C2D_Color32(255, 255, 255, 255), i == bibleCatIdx_, 0.36f)) {
            audio_.play("click");
            bibleCatIdx_ = i;
            bibleSelectedIdx_ = 0;
            bibleScroll_ = 0.0f;
        }
    }

    // Grid of cards
    int cols = 6;
    float cardW = 48.0f, cardH = 54.0f;
    for (size_t i = 0; i < items.size(); ++i) {
        int r = static_cast<int>(i) / cols;
        int c = static_cast<int>(i) % cols;
        float x = 8.0f + c * 51.0f;
        float y = 52.0f + r * 58.0f - bibleScroll_;
        if (y + cardH < 50.0f || y > 205.0f) continue;
        bool sel = (static_cast<int>(i) == bibleSelectedIdx_);
        drawCardThumb(items[i], x, y, cardW, cardH, sel);
        if (input_.tapped(x, y, cardW, cardH)) {
            audio_.play("click");
            bibleSelectedIdx_ = static_cast<int>(i);
        }
    }

    // Footer
    gfx_.drawRect(0, 208, 320, 32, C2D_Color32(20, 24, 34, 255));
    if (drawButton(8, 211, 90, 26, "Close (B)", C2D_Color32(120, 50, 50, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        bibleOpen_ = false;
    }
    assets_.drawText("L/R: Category  Drag: Scroll", 110.0f, 217.0f, 0.7f, 0.38f, C2D_Color32(180, 190, 210, 255));
}

// Settings screen
void App::updateSettings() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        confirmDeleteOpen_ = false;
        page_ = signedInOnce_ ? Page::Menu : Page::Home;
        return;
    }
}

void App::renderBottomSettings() {
    assets_.drawTextShadow(i18n_.app("settings"), 14.0f, 8.0f, 0.7f, 0.56f, C2D_Color32(255, 255, 255, 255));

    // Server profile
    std::string srvLabel = "Server: " + (config_.serverProfile == "official" ? std::string("godfield.net") : std::string("Custom Dogfield"));
    if (drawButton(14, 36, 190, 28, srvLabel, C2D_Color32(45, 65, 95, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        config_.serverProfile = (config_.serverProfile == "official") ? "dogfield" : "official";
        config_.save();
        net_.rebuildBackend();
        signedInOnce_ = false;
    }
    if (drawButton(210, 36, 96, 28, "Edit URL", C2D_Color32(55, 55, 75, 255), C2D_Color32(255, 255, 255, 255))) {
        std::string url;
        if (showKeyboard("Dogfield Server URL", config_.dogfieldUrl, 128, url) && !url.empty()) {
            config_.dogfieldUrl = url;
            config_.serverProfile = "dogfield";
            config_.save();
            net_.rebuildBackend();
            signedInOnce_ = false;
        }
    }

    // Language cycle
    std::string langName = i18n_.langName(config_.language);
    if (drawButton(14, 72, 292, 28, "Language: " + langName, C2D_Color32(45, 65, 95, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        const auto& langs = allLanguages();
        size_t idx = 0;
        for (size_t i = 0; i < langs.size(); ++i) if (langs[i].key == config_.language) idx = i;
        config_.language = langs[(idx + 1) % langs.size()].key;
        config_.save();
        loadLanguage(config_.language);
    }

    // Volume
    assets_.drawText("Volume: " + std::to_string(config_.volume) + "%", 14.0f, 112.0f, 0.7f, 0.45f, C2D_Color32(230, 230, 230, 255));
    if (drawButton(140, 106, 40, 26, "-", C2D_Color32(55, 60, 75, 255), C2D_Color32(255, 255, 255, 255))) {
        config_.volume = std::max(0, config_.volume - 10);
        audio_.setVolume(config_.volume);
        audio_.play("click");
        config_.save();
    }
    if (drawButton(186, 106, 40, 26, "+", C2D_Color32(55, 60, 75, 255), C2D_Color32(255, 255, 255, 255))) {
        config_.volume = std::min(100, config_.volume + 10);
        audio_.setVolume(config_.volume);
        audio_.play("click");
        config_.save();
    }
    if (drawButton(232, 106, 74, 26, config_.muted ? "Muted" : "Sound On", config_.muted ? C2D_Color32(120, 50, 50, 255) : C2D_Color32(45, 95, 65, 255), C2D_Color32(255, 255, 255, 255))) {
        config_.muted = !config_.muted;
        audio_.setMuted(config_.muted);
        audio_.play("click");
        config_.save();
    }

    // 3D Depth
    assets_.drawText("3D Depth:", 14.0f, 146.0f, 0.7f, 0.45f, C2D_Color32(230, 230, 230, 255));
    if (drawButton(140, 140, 166, 26, config_.depth3d > 1.1f ? "Strong (1.3x)" : (config_.depth3d > 0.1f ? "Normal (1.0x)" : "Off"), C2D_Color32(45, 65, 95, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        config_.depth3d = (config_.depth3d < 0.2f) ? 1.0f : (config_.depth3d < 1.1f ? 1.3f : 0.0f);
        gfx_.setDepthScale(config_.depth3d);
        config_.save();
    }

    // Delete account
    if (!confirmDeleteOpen_) {
        if (drawButton(14, 174, 160, 26, i18n_.settings("deleteAccount"), C2D_Color32(110, 45, 45, 255), C2D_Color32(255, 255, 255, 255))) {
            audio_.play("click");
            confirmDeleteOpen_ = true;
        }
    } else {
        if (drawButton(14, 174, 120, 26, "Confirm Delete", C2D_Color32(170, 35, 35, 255), C2D_Color32(255, 255, 255, 255))) {
            confirmDeleteOpen_ = false;
            isBusy_ = true;
            net_.deleteAccountAsync();
        }
        if (drawButton(140, 174, 80, 26, "Cancel", C2D_Color32(60, 65, 80, 255), C2D_Color32(255, 255, 255, 255))) {
            confirmDeleteOpen_ = false;
        }
    }

    if (drawButton(14, 208, 90, 26, "Back (B)", C2D_Color32(60, 70, 90, 255), C2D_Color32(255, 255, 255, 255))) {
        audio_.play("click");
        confirmDeleteOpen_ = false;
        page_ = signedInOnce_ ? Page::Menu : Page::Home;
    }
}

} // namespace gf
