#include "app.hpp"
#include <algorithm>
#include <cmath>
#include <fstream>
#include "game/decode.hpp"
#include "game/rules_engine.hpp"

namespace gf {

App::App(AudioManager& audio, Assets& assets, StereoRenderer& gfx)
    : audio_(audio), assets_(assets), gfx_(gfx), paint_(assets, gfx), net_(config_, accounts_)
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
    assets_.setLanguage(langKey);
    i18n_.setLanguageKey(langKey);
    i18n_.loadFromJson(enJson, activeJson);
}

void App::setStatus(const std::string& msg, float durationMs) {
    statusBanner_ = msg;
    statusTimerMs_ = durationMs;
}

void App::update(float dtMs) {
    timeSec_ += dtMs * 0.001f;
    frameMs_ = dtMs;
    if (deferred_) {
        auto action = std::move(deferred_);
        deferred_ = nullptr;
        action();
    }
    if (statusTimerMs_ > 0.0f) {
        statusTimerMs_ -= dtMs;
        if (statusTimerMs_ <= 0.0f) statusBanner_.clear();
    }

    input_.update();
    isFocusUsed_ = isKeyPress_ = false;
    if (input_.touchDown) wereKeysLast_ = false;
    else if (input_.down) wereKeysLast_ = true;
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

    for (auto& message : floatingMessages_) message.ageMs += dtMs;
    while (!floatingMessages_.empty() && floatingMessages_.front().ageMs > 12000.0f) floatingMessages_.erase(floatingMessages_.begin());

    if (sheet_ != Sheet::None) {
        if (input_.pressed(KEY_B)) {
            audio_.play("click");
            sheet_ = Sheet::None;
            return;
        }
        updateFocus(sheet_ == Sheet::Language ? 90 : 60, 60);
        return;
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
                if (ev.ok && ev.data.contains("records") && ev.data["records"].is_array()) {
                    int rank = 0, index = 0, previous = 0;
                    for (const auto& record : ev.data["records"]) {
                        if (!record.is_object()) continue;
                        const int rating = record.contains("rating") && record["rating"].is_number_integer() ? record["rating"].get<int>() : 0;
                        ++index;
                        // Equal ratings share a rank.
                        if (index == 1 || rating != previous) rank = index;
                        previous = rating;
                        duelRankings_.push_back({rank, record.value("userName", ""), BASE_RATING + rating});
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
    isMenuHeld_ = false;
    net_.startWatch(0, "status/user_count");
}

void App::enterDuel() {
    net_.stopAllWatches();
    page_ = Page::Duel;
    duelSearching_ = false;
    duelHasRecord_ = false;
    duelRankings_.clear();
    rankingScroll_ = 0.0f;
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
    floatingMessages_.clear();
    giftOpenings_.clear();
    handMotions_.clear();
    rosterForward_.clear();
    previewItem_ = nullptr;
    heldSlot_ = -1;
    areMiraclesShown_ = false;
    sheet_ = Sheet::None;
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
    sheet_ = Sheet::None;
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
            battle_ = std::make_unique<BattleSession>(catalog_, Rules::forMode(roomMode_), uid, roomMode_ == "duel", roomMode_ != "training");
            lastGameUpdateCount_ = 0;
        }
        if (gs.updateCount != lastGameUpdateCount_) {
            lastGameUpdateCount_ = gs.updateCount;
            battle_->receive(gs);
        }
        if (battle_->self() && !battle_->isOver()) {
            if (config_.lastRoomId != roomId_ || config_.lastMode != roomMode_ || !config_.canReturn()) {
                config_.lastMode = roomMode_;
                config_.lastRoomId = roomId_;
                config_.lastServer = config_.activeServerKey();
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
    floatingMessages_.push_back({msg.sender, msg.messageText, msg.isTeamMessage, 0.0f});
    if (floatingMessages_.size() > 4) floatingMessages_.erase(floatingMessages_.begin());
    chatLog_.push_back(std::move(msg));
    if (chatLog_.size() > 40) chatLog_.erase(chatLog_.begin());
}

void App::render() {
    gfx_.beginFrame();

    if (bibleOpen_) prepareBible();
    else if (page_ == Page::Menu) prepareMenuRing();
    else if (page_ == Page::Room && battle_) prepareBattle();

    // Top screen, once per eye
    for (int eye = 0; eye < 2; ++eye) {
        if (!gfx_.beginTopEye(eye)) continue;
        if (bibleOpen_) {
            renderTopBible();
        } else {
            switch (page_) {
                case Page::Home:     renderTopHome(); break;
                case Page::Menu:     renderTopMenu(); break;
                case Page::Duel:     renderTopDuel(); break;
                case Page::Room:     battle_ ? renderTopBattle() : renderTopRoomLobby(); break;
                case Page::Settings: renderTopSettings(); break;
            }
        }
        if (page_ == Page::Room && !chatHidden_) drawFloatingMessages();
        drawAlert();
        paint_.setDepth(0.0f);
    }

    // Bottom screen. A sheet that opens now reacts from the next frame on, not to the same tap.
    gfx_.beginBottom();
    areas_.clear();
    const Sheet sheet = sheet_;
    areTapsBlocked_ = sheet != Sheet::None;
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
    areTapsBlocked_ = false;
    if (sheet != Sheet::None) drawSheet(sheet);
    drawFocusRing();

    gfx_.endFrame();
}

void App::askText(const std::string& hint, const std::string& initial, int maxLength, std::function<void(const std::string&)> done) {
    deferred_ = [=]() {
        std::string text;
        if (showKeyboard(hint, initial, maxLength, text)) done(text);
    };
}

void App::openBible() {
    audio_.play("click");
    bibleOpen_ = true;
}

} // namespace gf
