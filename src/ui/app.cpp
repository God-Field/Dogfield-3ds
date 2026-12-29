#include "app.hpp"
#include <algorithm>
#include <cmath>
#ifdef GODFIELD_LOG
#include <malloc.h>
#endif
#include "game/content.hpp"
#include "game/decode.hpp"
#include "game/rules_engine.hpp"
#include "net/dogfield_backend.hpp"
#include "net/problems.hpp"
#include "net/read_file.hpp"
#include "net/save_file.hpp"

namespace gf {

App::App(AudioManager& audio, Assets& assets, StereoRenderer& gfx)
    : audio_(audio), assets_(assets), gfx_(gfx), paint_(assets, gfx), net_(config_, accounts_)
{}

App::~App() {
    net_.shutdown();
}

bool App::init(const char* testServer, u64 startMs) {
    (void)startMs;
    config_.load();
    accounts_.load();
#ifdef GODFIELD_MONKEY
    if (testServer) config_.dogfieldUrl = testServer;
    config_.serverProfile = "dogfield";
    config_.playerName = "Monkey";
#else
    (void)testServer;
#endif

    audio_.setVolume(config_.volume);
    audio_.setMuted(config_.muted);
    gfx_.setDepthScale(config_.depth3d);

    loadLanguage(config_.language);
    net_.init();
#ifdef GODFIELD_LOG
    log("started after " + std::to_string(osGetTime() - startMs) + " ms");
#endif
    return true;
}

void App::loadLanguage(const std::string& langKey) {
    auto readJson = [](const std::string& path, nlohmann::json& out) -> bool {
        out = nlohmann::json::parse(readFile(path), nullptr, false);
        return !out.is_discarded();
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
    catalog_.addCards(mods_->cards);
    applySetup();
}

void App::setStatus(const std::string& msg, float durationMs) {
    statusBanner_ = msg;
    statusTimerMs_ = durationMs;
#ifdef GODFIELD_LOG
    log("status: " + msg);
#endif
}

void App::setProblem(const std::string& what, const std::string& why) {
    setStatus(why.empty() ? what : what + "\n" + why, 5000.0f);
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
#ifdef GODFIELD_MONKEY
    if (input_.isStopped) quit_ = true;
#endif
#ifdef GODFIELD_LOG
    report(dtMs);
#endif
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
    assets_.pictures().update();

    if (page_ == Page::Replay) {
        advanceReplay(dtMs);
    } else if (battle_) {
        try {
            battle_->update(dtMs);
        } catch (const std::exception& error) {
            // The server still knows how the battle stands.
            complain(error);
            setProblem("Something went wrong in this battle", "It is loaded again");
            battle_.reset();
            reloadRoom();
        }
    }
    if (battle_) {
        while (auto snd = battle_->popSound()) {
            audio_.play(*snd);
        }
    }

    for (auto& message : floatingMessages_) message.ageMs += dtMs;
    while (!floatingMessages_.empty() && floatingMessages_.front().ageMs > 12000.0f) floatingMessages_.erase(floatingMessages_.begin());

    // Goes on under the Bible and under the sheets.
    if (page_ == Page::Room) {
        keepAlive(dtMs);
        if (battle_) watchTurn();
        updateCup(dtMs);
    }

    if (sheet_ != Sheet::None && page_ == Page::Room && sheet_ == Sheet::Abandon && !(battle_ ? battle_->canAbandon() : isCupContestant())) sheet_ = Sheet::None;
    if (sheet_ != Sheet::None) {
        if (input_.pressed(KEY_B)) {
            audio_.play("click");
            sheet_ = Sheet::None;
            return;
        }
        if (sheet_ == Sheet::Controls) updateControls();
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
        case Page::Rooms:    updateRooms(); break;
        case Page::Room:     updateRoom(dtMs); break;
        case Page::Settings: updateSettings(); break;
        case Page::Replays:  updateReplays(); break;
        case Page::Replay:   updateReplay(); break;
    }
}

/** Only for the log. Players cannot do anything with it. */
void App::complain([[maybe_unused]] const std::exception& error) {
#ifdef GODFIELD_LOG
    log(std::string("error: ") + error.what());
#endif
}

void App::processNetEvents() {
    NetEvent ev;
    while (net_.pollEvent(ev)) {
        try {
            handleNetEvent(ev);
        } catch (const std::exception& error) {
            // An answer that is not as expected.
            isBusy_ = false;
            complain(error);
            setStatus(UNEXPECTED_ANSWER);
        }
    }
}

void App::handleNetEvent(const NetEvent& ev) {
#ifdef GODFIELD_LOG
    if (!ev.timing.empty()) log("request " + ev.actionOrPath + " status=" + std::to_string(ev.status) + " " + ev.timing + " " + ev.error);
#endif
    {
        if (ev.type == NetEventType::SignInResult) {
            isBusy_ = false;
            if (ev.ok) {
                net_.loadMods();
                if (!signedInOnce_) {
                    signedInOnce_ = true;
                    net_.callFunctionAsync("update-account", nlohmann::json::object());
                }
                if (page_ == Page::Home) enterMenu();
            } else {
                setProblem("Could not sign in", ev.error);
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
                setProblem("Could not delete the account", ev.error);
            }
        } else if (ev.type == NetEventType::FunctionResult) {
            if (ev.tag == createRoomTag_ && createRoomTag_ != 0) {
                createRoomTag_ = 0;
                isBusy_ = false;
                duelSearching_ = false;
                if (ev.ok && ev.data.contains("roomId") && ev.data["roomId"].is_string()) {
                    openRoom(pendingCreateMode_, ev.data["roomId"].get<std::string>());
                } else {
                    setProblem(describeFailedAction("create-room"), ev.error.empty() ? UNEXPECTED_ANSWER : ev.error);
                }
            } else if (ev.tag == roomListTag_ && roomListTag_ != 0) {
                roomListTag_ = 0;
                roomListTimerMs_ = 0;
                if (page_ != Page::Rooms) return;
                if (ev.ok) {
                    areRoomsKnown_ = true;
                    openRooms_ = OpenRoom::readAll(ev.data);
                } else if (ev.status >= 400 && ev.status < 500) {
                    // The server does not have the mode any more.
                    setProblem("This server has no rooms to list any more", ev.error);
                    net_.loadMods();
                    enterMenu();
                } else if (!areRoomsKnown_) setProblem("Could not load the rooms", ev.error);
            } else if (ev.tag == replaysTag_ && replaysTag_ != 0) {
                replaysTag_ = 0;
                readReplayList(ev);
            } else if (ev.tag == duelRecordTag_ && duelRecordTag_ != 0) {
                duelRecordTag_ = 0;
                if (ev.ok) {
                    duelHasRecord_ = true;
                    duelRating_ = BASE_RATING + ev.data.value("rating", 0);
                    duelGames_ = ev.data.value("gameCount", 0);
                }
            } else if (roomTags_.erase(ev.tag) && !ev.ok && page_ == Page::Room && !roomLeaving_) {
                const auto& action = ev.actionOrPath;
                if (action == "start-game" || action == "reset-game") isStarting_ = false;
                const bool isRefused = ev.status >= 400 && ev.status < 500;
                if (action == "join-room" && isRefused) leaveLostRoom(ev.status == 403 ? whyRefused() : ev.status == 404 ? "" : ev.error);
                else if (action == "kick-user") {} // is repeated anyway
                else if (action == "keep-alive") reloadRoom();
                else {
                    setProblem(describeFailedAction(action), ev.error);
                    // Whatever went wrong, the server's view of the room is the right one.
                    if (action != "post-message") reloadRoom();
                }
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
        } else if (ev.type == NetEventType::ModList) {
            setMods(ev.mods, true);
        } else if (ev.type == NetEventType::ReplayLoaded) {
            if (ev.actionOrPath != loadingReplay_) return;
            if (ev.recording) return openReplay(ev.recording);
            loadingReplay_.clear();
            setStatus(i18n_.text("mod:replays", ev.error), 3500.0f);
        } else if (ev.type == NetEventType::WatchSnapshot) {
            if (ev.watchSlot == 0) {
                if (page_ == Page::Menu) {
                    // Also of modes that this app does not know yet
                    if (ev.data.is_object()) for (const auto& [mode, count] : ev.data.items()) if (count.is_number_integer()) userCounts_[mode] = count.get<int>();
                } else if (page_ == Page::Room) {
                    handleRoomSnapshot(ev.data);
                } else if (page_ == Page::Replay && !replayRoomId_.empty()) {
                    // The next battle begins there.
                    const RoomState room = decodeLobbyState(ev.data.is_object() ? ev.data : nlohmann::json::object());
                    if (!room.game || !room.game->isOver) closeReplay();
                }
            } else if (ev.watchSlot == 3 && page_ == Page::Room) {
                setCup(decodeLobbyState(ev.data.is_object() ? ev.data : nlohmann::json::object()).cup);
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
    cup_ = CupState{};
    loadingReplay_.clear();
    net_.stopReplay();
    net_.startWatch(0, "status/user_count");
}

void App::exitRoom() {
    enterSetup(mods_->setupOf("training"));
    if (roomMode_ == "duel") enterDuel();
    else if (roomMode_ == "open-melee") enterRooms(roomMode_);
    else enterMenu();
}

void App::enterSetup(const RoomSetup& setup) {
    if (setup == setup_) return;
    setup_ = setup;
    applySetup();
}

void App::applySetup() {
    // They point at cards.
    battle_.reset();
    replay_.reset();
    previewItem_ = nullptr;
    i18n_.setModsOn(setup_.mods);
    catalog_.apply(setup_, i18n_.cardNames());
    bibleCatIdx_ = std::min(bibleCatIdx_, biblePages() - 1);
    bibleSelectedIdx_ = 0;
    bibleScroll_ = 0.0f;
    for (auto& shown : panelShows_) shown.clear();
    // The pictures of a few cards are here before the first one is dealt.
    std::vector<std::string> pictures;
    for (const auto& card : catalog_.models()) if (card.isAdded && !card.isHidden) pictures.push_back(card.imageKey());
    if (pictures.size() <= 40) for (const auto& key : pictures) assets_.hasSprite(key);
}

void App::setMods(std::shared_ptr<const ServerMods> mods, bool isAnswer) {
    mods_ = std::move(mods);
    areModsKnown_ = isAnswer;
    battle_.reset();
    replay_.reset();
    setAddedContent(mods_->content);
    i18n_.setMods(mods_->locales, mods_->ids);
    catalog_.addCards(mods_->cards);
    assets_.pictures().setServer(mods_->ids.empty() || config_.serverProfile == "official" ? "" : DogfieldBackend::normalizeUrl(config_.dogfieldUrl));
    const bool isInRoom = page_ == Page::Room;
    setup_ = isInRoom && roomState_.setup ? *roomState_.setup : mods_->setupOf(isInRoom ? roomMode_ : "training");
    applySetup();
    if (isInRoom && isAnswer) reloadRoom();
    // The ring is as long as the list. The same mode stays in front.
    const int count = static_cast<int>(modes_.size()), front = ((menuTarget_ % count) + count) % count;
    modes_ = originalModes();
    modes_.insert(modes_.end(), mods_->modes.begin(), mods_->modes.end());
    menuTarget_ = front < static_cast<int>(modes_.size()) ? front : 0;
    menuScroll_ = static_cast<float>(menuTarget_);
    isMenuHeld_ = false;
    for (auto& shown : panelShows_) shown.clear();
}

std::string App::baseOf(const std::string& mode) const {
    for (const auto& known : modes_) if (known.key == mode) return known.base;
    return mode;
}

Rules App::roomRules() const {
    return Rules::forMode(roomMode_).with(setup_.rules);
}

/** Not before it is known that the server still has the mode. */
bool App::canReturn() const {
    return config_.canReturn() && std::any_of(modes_.begin(), modes_.end(), [this](const ModeInfo& mode) { return mode.key == config_.lastMode; });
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

void App::openRoom(const std::string& mode, const std::string& roomId, bool isSameCup) {
    net_.stopAllWatches();
    net_.stopReplay();
    loadingReplay_.clear();
    if (!isSameCup) cup_ = CupState{};
    cup_.overMs = 0;
    page_ = Page::Room;
    roomMode_ = mode;
    roomId_ = roomId;
    roomIsPrivate_ = baseOf(mode) == "private";
    roomJoining_ = false;
    roomLeaving_ = false;
    roomWasMember_ = false;
    roomTags_.clear();
    isStarting_ = false;
    needsReload_ = false;
    if (!isSameCup) for (auto& chat : lastChats_) chat = nullptr;
    keepAliveTimerMs_ = 0.0f;
    roomState_ = RoomState{};
    battle_.reset();
    hasAskedForMods_ = false;
    enterSetup(mods_->setupOf(mode));
    lastGameUpdateCount_ = 0;
    if (!isSameCup) {
        chatLog_.clear();
        floatingMessages_.clear();
        chatHidden_ = false;
    }
    giftOpenings_.clear();
    handMotions_.clear();
    rosterForward_.clear();
    fogClosed_.clear();
    previewItem_ = nullptr;
    heldSlot_ = -1;
    areMiraclesShown_ = false;
    sheet_ = Sheet::None;
    chatToTeam_ = false;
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
    exitRoom();
}

void App::leaveLobby() {
    if (isCupContestant()) sheet_ = Sheet::Abandon;
    else leaveRoom();
}

/** The menu has a button back to it. */
void App::rememberRoom(bool isIn, const std::string& roomId) {
    if (isIn) {
        if (config_.lastRoomId == roomId && config_.lastMode == roomMode_ && config_.canReturn()) return;
        config_.lastMode = roomMode_;
        config_.lastRoomId = roomId;
        config_.lastServer = config_.activeServerKey();
    } else {
        if (config_.lastRoomId.empty()) return;
        config_.lastMode.clear();
        config_.lastRoomId.clear();
    }
    config_.save();
}

void App::sendRoomAction(const std::string& action, const nlohmann::json& extra) {
    // The buttons are already there while the server lets the player in.
    if (!roomWasMember_ && action != "join-room" && action != "leave-room") return;
    if (action == "start-game" || action == "reset-game") {
        if (isStarting_ && timeSec_ - startedAt_ < 8.0f) return;
        isStarting_ = true;
        startedAt_ = timeSec_;
        wasInBattle_ = battle_ != nullptr;
    }
    keepAliveTimerMs_ = 0.0f;
    nlohmann::json payload = extra.is_object() ? extra : nlohmann::json::object();
    payload["mode"] = roomMode_;
    payload["roomId"] = roomId_;
    roomTags_.insert(net_.callFunctionAsync(action, payload));
}

void App::keepAlive(float dtMs) {
    if (!roomIsPrivate_) return;
    keepAliveTimerMs_ += dtMs;
    if (keepAliveTimerMs_ >= 200000.0f) sendRoomAction("keep-alive");
}

/** Asks for the room again, and starts the battle over from there. Until then the old one stays on the screens. */
void App::reloadRoom() {
    needsReload_ = true;
    roomJoining_ = false;
    net_.startWatch(0, "modes/" + roomMode_ + "/rooms/" + roomId_);
}

/** Servers do not say why they let nobody in with a 403, but the room shows it. */
std::string App::whyRefused() const {
    const std::string uid = net_.userId();
    for (const auto& user : roomState_.users) if (user.userId != uid && user.displayName == config_.playerName)
        return "Somebody there is called " + user.displayName + " too. Change your name";
    return roomState_.isLocked ? "It is locked" : "The server does not let you in";
}

void App::leaveLostRoom(const std::string& reason) {
    // The room of a game goes when everybody has left it.
    if (isCupGame()) {
        if (!reason.empty()) setProblem(describeFailedAction("join-room"), reason);
        return openCupRoom(cup_.hub);
    }
    if (reason.empty()) setStatus("This room is gone");
    else setProblem(describeFailedAction("join-room"), reason);
    roomLeaving_ = true; // there is nothing to leave any more
    leaveRoom();
}

/** Nobody waits forever: whoever runs out of time loses the place to a bot. */
void App::watchTurn() {
    if (battle_->isOutOfTime()) {
        bibleOpen_ = false;
        leaveRoom();
    } else if (battle_->takeTimeoutReport()) sendRoomAction("kick-user");
}

void App::handleRoomSnapshot(const nlohmann::json& doc) {
    if (doc.empty()) {
        if (isCupGame() && !roomLeaving_) return openCupRoom(cup_.hub);
        if (roomWasMember_ || roomLeaving_) {
            battle_.reset();
            sheet_ = Sheet::None;
            net_.stopAllWatches();
            exitRoom();
        } else leaveLostRoom("");
        return;
    }

    roomState_ = decodeLobbyState(doc);
    const RoomSetup& setup = roomState_.setup ? *roomState_.setup : mods_->setupOf(roomMode_);
    if (areModsKnown_ && !hasAskedForMods_ && !mods_->knows(setup)) {
        // The server started again with others.
        hasAskedForMods_ = true;
        areModsKnown_ = false;
        net_.loadMods();
    }
    enterSetup(setup);
    std::string uid = net_.userId();
    bool isMember = false;
    for (const auto& u : roomState_.users) {
        if (u.userId == uid) { isMember = true; break; }
    }

    bool isDropped = std::find(roomState_.droppedUserIds.begin(), roomState_.droppedUserIds.end(), uid) != roomState_.droppedUserIds.end();
    if (!isMember) {
        if (roomWasMember_ && !isDropped && isCupGame() && !roomLeaving_) return openCupRoom(cup_.hub);
        if ((roomWasMember_ && !isDropped) || roomLeaving_) {
            battle_.reset();
            net_.stopAllWatches();
            exitRoom();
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
    const bool isReloading = needsReload_;
    needsReload_ = false;
    // Other news of the room can come before the battle does.
    if (roomState_.game.has_value() != wasInBattle_) isStarting_ = false;
    if (!roomState_.cupHub.empty()) {
        // A game of a tournament
        if (cup_.hub != roomState_.cupHub) {
            cup_.hub = roomState_.cupHub;
            net_.startWatch(3, "modes/" + roomMode_ + "/rooms/" + cup_.hub);
        }
    } else if (roomState_.cup || cup_.hub == roomId_) {
        cup_.hub = roomId_;
        isStarting_ = false;
        setCup(roomState_.cup);
    }

    // Without the mods some cards would be missing. The room comes again after them.
    if (roomState_.game && !areModsKnown_) return;

    if (roomState_.game.has_value()) {
        const GameState& gs = *roomState_.game;
        // A smaller count is another battle, whose lobby this console did not see.
        if (isReloading || gs.updateCount < lastGameUpdateCount_) {
            battle_.reset();
            exchangeOpen_ = false;
        }
        if (!battle_) {
            battle_ = std::make_shared<BattleSession>(catalog_, roomRules(), uid, roomMode_ == "duel", roomMode_ != "training");
            lastGameUpdateCount_ = 0;
        }
        if (gs.updateCount != lastGameUpdateCount_) {
            lastGameUpdateCount_ = gs.updateCount;
            battle_->receive(gs);
        }
        // Between the games of a tournament, its own room is the one to return to.
        if (!isCupGame()) rememberRoom(battle_->self() && !battle_->isOver(), roomId_);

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
    // A new connection starts with the message that is already here.
    // The rooms of a tournament share theirs, where the others also know the name.
    nlohmann::json message = doc;
    message.erase("name");
    if (message == lastChats_[slot]) return;
    lastChats_[slot] = std::move(message);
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
    else if ((page_ == Page::Room || page_ == Page::Replay) && battle_) prepareBattle();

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
                case Page::Rooms:    renderTopRooms(); break;
                case Page::Room:     battle_ ? renderTopBattle() : cup_.cup ? renderTopCup() : renderTopRoomLobby(); break;
                case Page::Settings: sheet_ == Sheet::Controls ? renderTopControls() : renderTopSettings(); break;
                case Page::Replays:  renderTopReplays(); break;
                case Page::Replay:   if (battle_) renderTopBattle(); break;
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
            case Page::Rooms:    renderBottomRooms(); break;
            case Page::Room:     battle_ ? renderBottomBattle() : cup_.cup ? renderBottomCup() : renderBottomRoomLobby(); break;
            case Page::Settings: renderBottomSettings(); break;
            case Page::Replays:  renderBottomReplays(); break;
            case Page::Replay:   if (battle_) renderBottomReplay(); break;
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

#ifdef GODFIELD_LOG
/** For whoever connects to port 17492. */
void App::log(const std::string& text) {
    logServer_.add(text);
}

/** How the app is doing, every 5 seconds and when the page changes. */
void App::report(float dtMs) {
    static float sinceReport = 0, sinceProgress = 0, worstMs = 0, cpuMs = 0, gpuMs = 0;
    static int battles = 0, finished = 0, lastCount = 0, frames = 0, lastPage = -1;
    static bool wasOver = false, hadBattle = false;
    if (battle_ && !hadBattle) ++battles;
    if (battle_ && battle_->isOver() && !wasOver) ++finished;
    hadBattle = battle_ != nullptr;
    wasOver = battle_ && battle_->isOver();
    sinceProgress += dtMs;
    if (!battle_ || wasOver || lastGameUpdateCount_ != lastCount) sinceProgress = 0;
    lastCount = lastGameUpdateCount_;
    if (const int saveMs = longestSaveMs.exchange(0)) log("save: " + std::to_string(saveMs) + " ms");
    ++frames;
    // The time that dtMs leaves out when a frame takes very long
    static u64 lastTime = osGetTime();
    const float realMs = static_cast<float>(osGetTime() - lastTime);
    lastTime = osGetTime();
    worstMs = std::max(worstMs, realMs);
    if (realMs > 150) log("slow frame: " + std::to_string(static_cast<int>(realMs)) + " ms");
    cpuMs = std::max(cpuMs, C3D_GetProcessingTime());
    gpuMs = std::max(gpuMs, C3D_GetDrawingTime());
    sinceReport += dtMs;
    if (sinceReport < 5000 && lastPage == static_cast<int>(page_)) return;
    lastPage = static_cast<int>(page_);
    char text[400];
    snprintf(text, sizeof(text), "GF t=%.0f page=%d mode=%s battle=%d finished=%d count=%d gf=%d own=%d phase=%d stuckMs=%.0f fps=%.1f worstMs=%.0f cpuMs=%.1f gpuMs=%.1f slider=%.2f heap=%u linear=%u status=%s", timeSec_, (int)page_, roomMode_.c_str(),
        battles, finished, lastGameUpdateCount_, battle_ ? battle_->doomCount() : -1, battle_ ? battle_->isOwnTurn() : -1, battle_ ? (int)battle_->command().phase : -1, sinceProgress,
        frames * 1000.0f / std::max(sinceReport, 1.0f), worstMs, cpuMs, gpuMs, osGet3DSliderState(), (unsigned)mallinfo().uordblks, (unsigned)linearSpaceFree(), statusBanner_.c_str());
    log(text);
    sinceReport = worstMs = cpuMs = gpuMs = 0;
    frames = 0;
}
#endif

} // namespace gf
