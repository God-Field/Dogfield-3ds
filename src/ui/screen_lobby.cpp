#include "app.hpp"
#include <algorithm>
#include <cmath>
#include <set>
#include "theme.hpp"

// Rooms before their battle: Training, Hidden Melee, and waiting for a Royal Duel.
namespace gf {

using namespace theme;

void App::updateRoom(float dtMs) {
    if (battle_) return updateBattle(dtMs);

    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return leaveLobby();
    }
    if (input_.pressed(KEY_Y)) return openBible();

    if (cup_.cup) return updateCupHub();
    if (roomMode_ == "training") {
        const Rules rules = roomRules();
        // Left and right change the number of players, unless the focus is on a bar.
        const bool isInMiddle = !isFocusOn_ || !hasFocus_ || (focus_.y > 22 && focus_.y < 218);
        if (isInMiddle && input_.repeated(KEY_LEFT)) trainingPlayers_ = std::max(rules.minPlayers, trainingPlayers_ - 1);
        if (isInMiddle && input_.repeated(KEY_RIGHT)) trainingPlayers_ = std::min(rules.maxPlayers, trainingPlayers_ + 1);
        updateFocus(160, 171, isInMiddle ? KEY_UP | KEY_DOWN : KEY_UP | KEY_DOWN | KEY_LEFT | KEY_RIGHT);
        if (input_.pressed(KEY_X) || (!isFocusOn_ && input_.pressed(KEY_A))) startTraining();
        return;
    }
    if (roomIsPrivate_) {
        const bool isOwner = !roomState_.users.empty() && roomState_.users[0].userId == net_.userId();
        updateFocus(46, 74);
        if (!isFocusOn_ && input_.pressed(KEY_A)) {
            audio_.play("click");
            sendRoomAction("make-entry", {{"team", 0}});
        }
        if (input_.pressed(KEY_X) && isOwner) {
            audio_.play("click");
            sendRoomAction("start-game", {{"lang", config_.language}});
        }
    }
}

void App::startTraining() {
    if (!roomWasMember_) return;
    audio_.play("click");
    const nlohmann::json gf = trainingTiebreak_ ? nlohmann::json(*trainingTiebreak_) : nlohmann::json(nullptr);
    sendRoomAction("start-game", {{"lang", config_.language}, {"playerCount", trainingPlayers_}, {"gf", gf}});
}

void App::selectTiebreak(std::optional<int> gf) {
    if (roomMode_ == "training") trainingTiebreak_ = gf;
    else sendRoomAction("set-tiebreak", {{"gf", gf ? nlohmann::json(*gf) : nlohmann::json(nullptr)}});
}

void App::writeMessage() {
    const bool isForTeam = chatToTeam_ && chatTeamKey_ > 0;
    askText(i18n_.privateRoom(isForTeam ? "chatToTeam" : "chatToAll"), "", roomRules().maxChatLength, [this, isForTeam](const std::string& text) {
        if (text.empty()) return;
        sendRoomAction("post-message", {{"text", text}, {"team", isForTeam ? nlohmann::json(chatTeamKey_) : nlohmann::json(nullptr)}});
    });
}

void App::renderTopRoomLobby() {
    drawBackdrop("room", false);
    if (roomMode_ == "training") {
        drawTitleBar(i18n_.modeName(roomMode_));
        paint_.setDepth(0.4f);
        drawModeCard(70, 58, 260, 128, 0, fillField(i18n_.training("playerCount"), "count", std::to_string(trainingPlayers_)));
        return;
    }
    if (!roomIsPrivate_) {
        // Waiting for an opponent
        drawTitleBar(i18n_.modeName(roomMode_));
        paint_.setDepth(0.4f);
        paint_.round(60, 70, 280, 110, 14, PINK);
        for (int i = 0; i < 12; ++i) {
            const float angle = (i / 12.0f) * 6.2832f - 1.57f, age = std::fmod(timeSec_ * 1.2f - i / 12.0f + 10.0f, 1.0f);
            paint_.icon("icons/team/circle", 200 + std::cos(angle) * 30 - 6, 125 + std::sin(angle) * 30 - 6, 12, rgb(0xffeeee, static_cast<uint8_t>(255 * (1 - age * 0.85f))));
        }
        return;
    }

    drawTitleBar(i18n_.modeName(roomMode_), fillField(i18n_.privateRoom("userCount"), "count", std::to_string(roomState_.users.size())));

    // Places for the prophets who take part: nine, or two columns for a tournament. The others wait beside them.
    paint_.setDepth(0.2f);
    auto userOf = [&](const std::string& id) -> const RoomUser* {
        for (const auto& user : roomState_.users) if (user.userId == id) return &user;
        return nullptr;
    };
    const int places = std::max<int>(roomRules().maxPlayers, roomState_.entries.size());
    const int columns = places > 10 ? 2 : 1, rows = (places + columns - 1) / columns;
    const float step = 214.0f / rows, h = std::min(20.0f, step - 3), w = columns == 2 ? 98 : 200;
    for (int i = 0; i < places; ++i) {
        const float x = 16 + (i / rows) * 102, y = 26 + (i % rows) * step;
        if (i >= static_cast<int>(roomState_.entries.size())) {
            paint_.round(x, y, w, h, h / 2, rgb(0xffffff, 70));
            continue;
        }
        const auto& entry = roomState_.entries[i];
        const RoomUser* user = userOf(entry.userId);
        const TeamLook& team = teamLook(entry.team);
        if (!user || user->isAway) paint_.setAlpha(0.4f);
        paint_.framed(x, y, w, h, h / 2, team.ground, team.line, 1);
        paint_.icon(team.icon, x + 6, y + (h - 12) / 2, 12, team.line);
        paint_.text(user ? user->displayName : "", x + 22, y, w - 22 - (columns == 2 ? 6 : 26), h, {14, BRAND, true, Align::Center});
        paint_.setAlpha(1.0f);
    }

    paint_.setDepth(0.0f);
    float y = 26;
    const bool isOpen = roomMode_ == "open-melee"; // then the password is the name
    paint_.text(isOpen ? i18n_.text("mod:open-melee", "roomName") : i18n_.menu("roomPassword"), 232, y, 152, 14, {11, BRAND, true});
    paint_.framed(232, y + 15, 152, 20, 5, INPUT, OLIVE, 1);
    paint_.text(isOpen ? roomState_.password : config_.roomPassword, 238, y + 15, 118, 20, {13, BRAND});
    if (roomState_.isLocked) paint_.icon("icons/lock", 364, y + 17, 15, BRAND);
    paint_.text(i18n_.privateRoom("tiebreak"), 232, y + 42, 90, 20, {13, BRAND, true});
    paint_.round(322, y + 42, 62, 20, 10, BRAND);
    drawGf(324, y + 44, 58, 16, 11, roomState_.tiebreakGF);
    y += 72;
    for (const auto& user : roomState_.users) {
        const bool isIn = std::any_of(roomState_.entries.begin(), roomState_.entries.end(), [&](const RoomPlayer& entry) { return entry.userId == user.userId; });
        if (isIn || y > 218) continue;
        paint_.setAlpha(user.isAway ? 0.4f : 1.0f);
        paint_.framed(232, y, 152, 18, 9, rgb(0xeeffee, 255), BRAND, 1);
        paint_.text(user.displayName, 242, y, 132, 18, {12, BRAND, true, Align::Center});
        paint_.setAlpha(1.0f);
        y += 21;
    }
}

void App::renderBottomRoomLobby() {
    drawBackdrop("room", true);
    drawNavigation(true);
    drawFooter(false);

    if (roomMode_ == "training") {
        const std::string count = fillField(i18n_.training("playerCount"), "count", std::to_string(trainingPlayers_));
        paint_.framed(60, 34, 200, 38, 10, LAVENDER, BRAND_BLUE, 2);
        paint_.text(count, 68, 34, 184, 38, {23, BRAND_BLUE, true, Align::Center});
        if (press(60, 34, 200, 38, 10)) {
            audio_.play("click");
            sheet_ = Sheet::Trainees;
        }
        if (drawTiebreakButton(108, 90, trainingTiebreak_, true)) {
            audio_.play("click");
            sheet_ = Sheet::Tiebreak;
        }
        if (drawMainAction(70, 148, 180, 46, i18n_.privateRoom("startGame"), true)) startTraining();
        return;
    }
    if (!roomIsPrivate_) return;

    const std::string uid = net_.userId();
    const bool isOwner = !roomState_.users.empty() && roomState_.users[0].userId == uid;
    const Rules rules = roomRules();
    const auto& entries = roomState_.entries;
    int own = -1, present = 0;
    std::set<int> presentTeams;
    for (const auto& entry : entries) {
        if (entry.userId == uid) own = entry.team;
        for (const auto& user : roomState_.users) {
            if (user.userId != entry.userId || user.isAway) continue;
            ++present;
            presentTeams.insert(entry.team);
        }
    }
    // Only what the server accepts can be pressed: a room plays either alone or in teams.
    const bool isSolo = !entries.empty() && entries[0].team == 0;
    auto canSelect = [&](int team) {
        return entries.empty() || ((team == 0) == isSolo && (own >= 0 || static_cast<int>(entries.size()) < rules.maxPlayers));
    };
    const int teams = static_cast<int>(presentTeams.size());
    const bool canStart = present >= rules.minPlayers && (isSolo || (teams >= 2 && teams < present));

    auto teamButton = [&](int team, float x, float y, float w, float h) {
        const TeamLook& look = teamLook(team);
        if (own == team) drawFocus(x, y, w, h, 10);
        paint_.framed(x, y, w, h, 10, look.ground, look.line, 1);
        const float icon = std::min(w, h) * 0.72f;
        paint_.icon(look.icon, x + (w - icon) / 2, y + (h - icon) / 2, icon, look.line);
        if (!canSelect(team)) {
            paint_.round(x, y, w, h, 10, HALF_BLACK);
            return;
        }
        if (!press(x, y, w, h, 10)) return;
        audio_.play("click");
        if (own == team) sendRoomAction("cancel-entry");
        else sendRoomAction("make-entry", {{"team", team}});
    };
    auto heading = [&](const std::string& key, float x) {
        paint_.round(x, 28, 76, 20, 6, BRAND);
        paint_.text(i18n_.privateRoom(key), x + 4, 28, 68, 20, {15, MINT, true, Align::Center});
    };
    heading("solo", 8);
    teamButton(0, 8, 52, 76, 44);
    if (rules.maxTeams > 0) heading("teams", 236);
    for (int team = 1; team <= std::min(4, rules.maxTeams); ++team) teamButton(team, 236, 52 + (team - 1) * 41.0f, 76, 38);

    if (drawTiebreakButton(108, 28, roomState_.tiebreakGF, isOwner)) {
        audio_.play("click");
        sheet_ = Sheet::Tiebreak;
    }
    if (rules.maxTeams > 0 && drawMainAction(96, 76, 128, 32, i18n_.privateRoom("shuffleTeams"), false, isOwner && entries.size() >= 3)) {
        audio_.play("click");
        sendRoomAction("shuffle-teams");
    }
    if (drawMainAction(96, 118, 128, 46, i18n_.privateRoom("startGame"), true, isOwner && canStart)) {
        audio_.play("click");
        sendRoomAction("start-game", {{"lang", config_.language}});
    }
    if (drawPlateButton(96, 178, 128, 32, i18n_.privateRoom("chat"), 17, BRAND, MINT)) {
        audio_.play("click");
        writeMessage();
    }
    // The lock keeps new people out.
    paint_.framed(8, 178, 76, 32, 8, roomState_.isLocked ? BRAND : MINT, BRAND, 1);
    paint_.icon("icons/lock", 36, 184, 20, roomState_.isLocked ? MINT : BRAND);
    if (!isOwner) paint_.round(8, 178, 76, 32, 8, HALF_BLACK);
    else if (press(8, 178, 76, 32, 8)) {
        audio_.play("click");
        sendRoomAction("set-room-locked", {{"isLocked", !roomState_.isLocked}});
    }
}

} // namespace gf
