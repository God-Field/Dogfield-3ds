#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "game/rules_engine.hpp"

namespace gf {

static uint32_t teamColor(int team) {
    switch (team) {
        case 1: return C2D_Color32(220, 75, 75, 255);
        case 2: return C2D_Color32(75, 130, 230, 255);
        case 3: return C2D_Color32(70, 185, 95, 255);
        case 4: return C2D_Color32(225, 175, 55, 255);
        default: return C2D_Color32(145, 155, 175, 255);
    }
}

void App::updateRoom(float dtMs) {
    if (roomIsPrivate_) {
        keepAliveTimerMs_ += dtMs;
        if (keepAliveTimerMs_ >= 200000.0f) {
            keepAliveTimerMs_ = 0.0f;
            sendRoomAction("keep-alive");
        }
    }

    if (battle_) {
        updateBattle(dtMs);
        return;
    }

    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        leaveRoom();
        return;
    }
    if (input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = true;
        return;
    }

    if (roomMode_ == "training") {
        const Rules& rules = Rules::defaults();
        if (input_.pressed(KEY_LEFT)) trainingPlayers_ = std::max(rules.minPlayers, trainingPlayers_ - 1);
        if (input_.pressed(KEY_RIGHT)) trainingPlayers_ = std::min(rules.maxPlayers, trainingPlayers_ + 1);
        if (input_.pressed(KEY_A) || input_.pressed(KEY_X)) startTraining();
        return;
    }

    if (roomIsPrivate_) {
        bool isOwner = !roomState_.users.empty() && roomState_.users[0].userId == net_.userId();
        if (input_.pressed(KEY_A)) {
            audio_.play("click");
            sendRoomAction("make-entry", {{"team", 0}});
        }
        if (input_.pressed(KEY_X) && isOwner) {
            audio_.play("click");
            sendRoomAction("start-game");
        }
    }
}

void App::startTraining() {
    if (!roomWasMember_) return;
    audio_.play("click");
    sendRoomAction("start-game", {{"lang", config_.language}, {"playerCount", trainingPlayers_}, {"gf", nullptr}});
}

void App::renderTopRoomLobby(int) {
    if (assets_.hasSprite("screens/room")) {
        gfx_.drawSprite(assets_.getSprite("screens/room"), 0, 0, 400, 240, -1.5f);
    }
    gfx_.drawRect(0, 0, 400, 240, C2D_Color32(12, 16, 26, 150), -1.0f);

    float px = gfx_.parallaxX(0.3f);
    std::string title = i18n_.modeName(roomMode_) + (roomIsPrivate_ && !config_.roomPassword.empty() ? ("  [" + config_.roomPassword + "]") : "");
    assets_.drawTextShadow(title, 16.0f + px, 10.0f, 0.7f, 0.54f, C2D_Color32(255, 225, 130, 255));

    if (roomMode_ == "training") {
        std::string count = I18n::replaceFirst(i18n_.text("training", "playerCount"), "{{count}}", std::to_string(trainingPlayers_));
        assets_.drawTextFitted(count, 200.0f + px, 110.0f, 0.7f, 340.0f, 0.56f, C2D_Color32(220, 235, 255, 255), true);
        return;
    }
    if (!roomIsPrivate_) {
        assets_.drawTextFitted(i18n_.duel("matching") + "...", 200.0f + px, 110.0f, 0.7f, 340.0f, 0.56f, C2D_Color32(220, 235, 255, 255), true);
        return;
    }

    std::string tb = "Apocalypse: " + (roomState_.tiebreakGF.has_value() ? std::to_string(*roomState_.tiebreakGF) + " GF" : "Off");
    std::string lk = roomState_.isLocked ? "LOCKED" : "OPEN";
    assets_.drawText(tb + "   |   " + lk, 16.0f + px, 34.0f, 0.7f, 0.40f, C2D_Color32(180, 220, 255, 255));

    gfx_.drawRectOutline(16 + px, 56, 368, 170, C2D_Color32(18, 22, 34, 215), C2D_Color32(95, 115, 150, 255));
    int row = 0;
    for (const auto& u : roomState_.users) {
        if (row >= 8) break;
        float y = 62.0f + row * 20.0f;
        int entryTeam = -1;
        for (const auto& e : roomState_.entries) {
            if (e.userId == u.userId) { entryTeam = e.team; break; }
        }
        if (entryTeam >= 0) {
            gfx_.drawRect(24 + px, y + 3, 10, 10, teamColor(entryTeam), 0.2f);
        }
        std::string label = (row == 0 ? "* " : "  ") + u.displayName + (u.isAway ? " (away)" : "");
        assets_.drawTextFitted(label, 40.0f + px, y, 0.7f, 260.0f, 0.42f, entryTeam >= 0 ? C2D_Color32(255, 255, 255, 255) : C2D_Color32(160, 170, 190, 255));
        ++row;
    }
}

void App::renderBottomRoomLobby() {
    if (roomMode_ == "training") {
        const Rules& rules = Rules::defaults();
        const uint32_t white = C2D_Color32(255, 255, 255, 255);
        std::string count = I18n::replaceFirst(i18n_.text("training", "playerCount"), "{{count}}", std::to_string(trainingPlayers_));
        if (drawButton(20, 30, 50, 40, "-", C2D_Color32(55, 60, 75, 255), white)) {
            audio_.play("click");
            trainingPlayers_ = std::max(rules.minPlayers, trainingPlayers_ - 1);
        }
        assets_.drawTextFitted(count, 160.0f, 42.0f, 0.7f, 160.0f, 0.50f, white, true);
        if (drawButton(250, 30, 50, 40, "+", C2D_Color32(55, 60, 75, 255), white)) {
            audio_.play("click");
            trainingPlayers_ = std::min(rules.maxPlayers, trainingPlayers_ + 1);
        }
        if (drawButton(20, 90, 280, 52, i18n_.privateRoom("startGame"), C2D_Color32(45, 120, 75, 255), white, true, 0.58f)) startTraining();
        if (drawButton(20, 190, 120, 32, "Leave (B)", C2D_Color32(130, 50, 50, 255), white)) {
            audio_.play("click");
            leaveRoom();
        }
        return;
    }
    if (!roomIsPrivate_) {
        assets_.drawTextShadow("Waiting for match...", 20.0f, 40.0f, 0.7f, 0.54f, C2D_Color32(255, 255, 255, 255));
        if (drawButton(20, 190, 120, 32, "Leave (B)", C2D_Color32(130, 50, 50, 255), C2D_Color32(255, 255, 255, 255))) {
            audio_.play("click");
            leaveRoom();
        }
        return;
    }

    std::string uid = net_.userId();
    bool isOwner = !roomState_.users.empty() && roomState_.users[0].userId == uid;
    bool isEntered = false;
    for (const auto& e : roomState_.entries) {
        if (e.userId == uid) { isEntered = true; break; }
    }

    assets_.drawTextShadow("Private Lobby", 10.0f, 6.0f, 0.7f, 0.48f, C2D_Color32(255, 225, 130, 255));
    if (drawButton(220, 4, 92, 22, "Bible (Y)", C2D_Color32(85, 65, 45, 255), C2D_Color32(255, 255, 255, 255), false, 0.36f)) {
        audio_.play("click");
        bibleOpen_ = true;
    }

    // Entry / Team buttons
    if (drawButton(10, 32, 92, 28, "Solo (A)", C2D_Color32(70, 80, 105, 255), C2D_Color32(255, 255, 255, 255), false, 0.40f)) {
        audio_.play("click");
        sendRoomAction("make-entry", {{"team", 0}});
    }
    for (int t = 1; t <= 4; ++t) {
        float x = 108.0f + (t - 1) * 51.0f;
        if (drawButton(x, 32, 46, 28, "T" + std::to_string(t), teamColor(t), C2D_Color32(255, 255, 255, 255), false, 0.40f)) {
            audio_.play("click");
            sendRoomAction("make-entry", {{"team", t}});
        }
    }
    if (isEntered) {
        if (drawButton(10, 66, 145, 26, i18n_.privateRoom("cancelEntry"), C2D_Color32(110, 60, 60, 255), C2D_Color32(255, 255, 255, 255), false, 0.40f)) {
            audio_.play("click");
            sendRoomAction("cancel-entry");
        }
    }

    // Owner controls
    if (isOwner) {
        if (drawButton(10, 100, 145, 34, i18n_.privateRoom("startGame") + " (X)", C2D_Color32(45, 120, 75, 255), C2D_Color32(255, 255, 255, 255), true, 0.42f)) {
            audio_.play("click");
            sendRoomAction("start-game");
        }
        if (drawButton(165, 100, 145, 34, i18n_.privateRoom("shuffleTeams"), C2D_Color32(55, 75, 115, 255), C2D_Color32(255, 255, 255, 255), false, 0.42f)) {
            audio_.play("click");
            sendRoomAction("shuffle-teams");
        }
        if (drawButton(10, 140, 145, 28, roomState_.isLocked ? "Unlock Room" : "Lock Room", C2D_Color32(65, 65, 90, 255), C2D_Color32(255, 255, 255, 255), false, 0.40f)) {
            audio_.play("click");
            sendRoomAction("set-room-locked", {{"isLocked", !roomState_.isLocked}});
        }
        if (drawButton(165, 140, 145, 28, "Cycle Tiebreak GF", C2D_Color32(65, 65, 90, 255), C2D_Color32(255, 255, 255, 255), false, 0.40f)) {
            audio_.play("click");
            const auto& vals = Rules::defaults().tiebreakValues;
            nlohmann::json nextGf = nullptr;
            if (!roomState_.tiebreakGF.has_value()) nextGf = vals[0];
            else {
                for (size_t i = 0; i < vals.size(); ++i) {
                    if (vals[i] == *roomState_.tiebreakGF) {
                        if (i + 1 < vals.size()) nextGf = vals[i + 1];
                        break;
                    }
                }
            }
            sendRoomAction("set-tiebreak", {{"gf", nextGf}});
        }
    }

    if (drawButton(10, 204, 96, 28, "Leave (B)", C2D_Color32(120, 48, 48, 255), C2D_Color32(255, 255, 255, 255), false, 0.42f)) {
        audio_.play("click");
        leaveRoom();
    }
    if (drawButton(116, 204, 96, 28, "Chat", C2D_Color32(50, 75, 105, 255), C2D_Color32(255, 255, 255, 255), false, 0.42f)) {
        std::string txt;
        if (showKeyboard("Chat message", "", 50, txt) && !txt.empty()) {
            sendRoomAction("post-message", {{"text", txt}, {"team", nullptr}});
        }
    }
}

// Battle Screen
void App::updateBattle(float) {
    if (!battle_) return;

    if (input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = true;
        return;
    }

    if (battle_->canKickTimeout()) {
        // Auto-forfeit if own turn timed out, or allow kicking opponent
        if (battle_->isOwnTurn()) {
            leaveRoom();
            return;
        }
    }

    if (exchangeOpen_) {
        if (input_.pressed(KEY_B)) exchangeOpen_ = false;
        return;
    }

    if (input_.pressed(KEY_ZL)) {
        battleTab_ = BattleTab::Hand;
    } else if (input_.pressed(KEY_ZR)) {
        battleTab_ = (battleTab_ == BattleTab::Roster && roomIsPrivate_) ? BattleTab::Chat : BattleTab::Roster;
    }

    if (battleTab_ == BattleTab::Hand) {
        const auto& hand = battle_->hand();
        int totalSlots = static_cast<int>(hand.size()) + (battle_->tradeCard().has_value() ? 1 : 0);
        if (totalSlots > 0) {
            if (input_.pressed(KEY_RIGHT)) selectedHandCursor_ = (selectedHandCursor_ + 1) % totalSlots;
            if (input_.pressed(KEY_LEFT))  selectedHandCursor_ = (selectedHandCursor_ + totalSlots - 1) % totalSlots;
            if (input_.pressed(KEY_DOWN))  selectedHandCursor_ = (selectedHandCursor_ + 6) % totalSlots;
            if (input_.pressed(KEY_UP))    selectedHandCursor_ = (selectedHandCursor_ + totalSlots - (6 % totalSlots)) % totalSlots;
            if (input_.pressed(KEY_A)) {
                int idx = (selectedHandCursor_ == (int)hand.size() && battle_->tradeCard().has_value()) ? -1 : selectedHandCursor_;
                battle_->toggleHandCard(idx);
                if (battle_->command().exchange.has_value()) exchangeOpen_ = true;
            }
        }
        if (input_.pressed(KEY_R) || input_.pressed(KEY_L)) {
            auto enemies = battle_->enemiesOfSelf();
            if (!enemies.empty() && battle_->command().phase == CommandPhase::Attack) {
                selectedTargetCursor_ = (selectedTargetCursor_ + (input_.pressed(KEY_R) ? 1 : (int)enemies.size() - 1)) % (int)enemies.size();
                battle_->aimAt(enemies[selectedTargetCursor_]->id);
            }
        }
        if (input_.pressed(KEY_X) && battle_->isOwnTurn()) {
            if (battle_->command().phase == CommandPhase::Purchase) {
                auto cmd = battle_->buildPurchaseCommand(true);
                sendRoomAction("submit-command", {{"command", cmd}});
            } else {
                std::string alert;
                auto cmd = battle_->buildSubmitCommand(alert);
                if (cmd.has_value()) {
                    sendRoomAction("submit-command", {{"command", *cmd}});
                } else if (!alert.empty()) {
                    setStatus(i18n_.alert(alert), 2200.0f);
                }
            }
        }
    } else if (battleTab_ == BattleTab::Roster) {
        if (input_.touchHeld && std::abs(input_.dragDy) > 0.5f) {
            rosterScroll_ = std::max(0.0f, rosterScroll_ - input_.dragDy);
        }
    } else if (battleTab_ == BattleTab::Chat) {
        if (input_.touchHeld && std::abs(input_.dragDy) > 0.5f) {
            chatScroll_ = std::max(0.0f, chatScroll_ - input_.dragDy);
        }
    }

    if (input_.pressed(KEY_START)) {
        leaveRoom();
    }
}

void App::renderTopBattle(int) {
    if (!battle_) return;
    const auto& board = battle_->board();

    // 1. Backdrop (z = -1.5)
    std::string bgKey = battle_->fogCover() == CoverState::On ? "screens/fog"
        : (battle_->isDark() ? "screens/tiebreak" : "screens/room");
    if (assets_.hasSprite(bgKey)) {
        gfx_.drawSprite(assets_.getSprite(bgKey), 0, 0, 400, 240, -1.5f);
    }
    gfx_.drawRect(0, 0, 400, 240, battle_->isDark() ? C2D_Color32(10, 6, 20, 145) : C2D_Color32(12, 16, 24, 95), -1.2f);

    // 2. Compact Roster Strip along top (z = -0.6)
    const auto& fighters = battle_->fighters();
    int count = static_cast<int>(fighters.size());
    float cellW = count > 0 ? std::min(96.0f, 392.0f / static_cast<float>(count)) : 96.0f;
    for (int i = 0; i < count; ++i) {
        const auto& f = fighters[i];
        float x = 4.0f + i * cellW;
        bool isAtk = board.badges[0] && board.badges[0]->fighterId == f.id;
        bool isTgt = board.badges[1] && board.badges[1]->fighterId == f.id;
        uint32_t bg = f.dead ? C2D_Color32(25, 25, 30, 180)
            : (isAtk ? C2D_Color32(45, 70, 110, 220) : (isTgt ? C2D_Color32(105, 45, 55, 220) : C2D_Color32(22, 26, 38, 210)));
        gfx_.drawRectOutline(x, 4.0f, cellW - 2.0f, 38.0f, bg, teamColor(f.team), 1.2f, -0.6f);
        assets_.drawTextFitted(f.shownName(), x + 3.0f + gfx_.parallaxX(-0.6f), 6.0f, 0.7f, cellW - 8.0f, 0.34f,
            f.dead ? C2D_Color32(130, 130, 140, 255) : C2D_Color32(255, 255, 255, 255));
        std::string hpStr = f.isHidden() ? "?" : std::to_string(f.stats.hp);
        std::string mpStr = f.isHidden() ? "?" : std::to_string(f.stats.mp);
        std::string cpStr = f.isHidden() ? "?" : std::to_string(f.stats.cp);
        assets_.drawTextFitted("H" + hpStr + " M" + mpStr + " $" + cpStr, x + 3.0f + gfx_.parallaxX(-0.6f), 20.0f, 0.7f, cellW - 8.0f, 0.30f,
            C2D_Color32(190, 235, 200, 255));
        // Mini curse icons
        float cx = x + 3.0f;
        for (const auto& c : f.curses) {
            std::string ckey = "curses/small/" + c;
            if (assets_.hasSprite(ckey) && cx + 10.0f < x + cellW - 2.0f) {
                gfx_.drawSprite(assets_.getSprite(ckey), cx, 31.0f, 10.0f, 10.0f, -0.55f);
                cx += 11.0f;
            }
        }
    }

    // 3. Summoned Guardian (z = -0.35)
    if (!board.guardian.empty()) {
        std::string gkey = "guardians/large/" + board.guardian;
        if (assets_.hasSprite(gkey)) {
            float gbob = std::sin(timeSec_ * 2.4f) * 3.0f;
            gfx_.draw3DImage(assets_.getSprite(gkey), 95.0f, 118.0f + gbob, -0.35f, 110.0f, 110.0f, 6.0f, 0.0f, 0.0f, C2D_Color32(255, 255, 255, 220));
        }
    }

    // 4. Left & Right Arena Pedestals + 3D Cards + Panels (z = 0.0 .. +0.35)
    for (int s = 0; s < 2; ++s) {
        float sideX = (s == 0) ? 18.0f : 212.0f;
        if (board.badges[s].has_value()) {
            const auto* f = battle_->findFighter(board.badges[s]->fighterId);
            if (f) {
                bool isTgtSide = (board.target.has_value() && (int)*board.target == s);
                uint32_t bBorder = isTgtSide ? C2D_Color32(255, 90, 90, 255) : teamColor(f->team);
                gfx_.drawRectOutline(sideX, 50.0f, 170.0f, 22.0f, C2D_Color32(24, 30, 44, 220), bBorder, 1.5f, 0.1f);
                assets_.drawTextFitted(f->shownName(), sideX + 85.0f + gfx_.parallaxX(0.1f), 54.0f, 0.7f, 160.0f, 0.42f, C2D_Color32(255, 255, 255, 255), true);
            }
        }

        // 3D Cards on this side
        const auto& cards = board.cards[s];
        int visibleIdx = 0;
        for (const auto& bc : cards) {
            if (!bc.model) continue;
            float cx = sideX + 34.0f + (visibleIdx % 3) * 50.0f;
            float cy = 112.0f + (visibleIdx / 3) * 48.0f - (1.0f - bc.animT) * 24.0f;
            float rotY = (s == 0 ? 12.0f : -12.0f) + (1.0f - bc.animT) * 75.0f;
            std::string ckey = bc.model->imageKey();
            if (assets_.hasSprite(ckey)) {
                gfx_.draw3DImage(assets_.getSprite(ckey), cx, cy, 0.25f + visibleIdx * 0.05f, 46.0f, 46.0f, rotY, 0.0f, 0.0f);
            }
            ++visibleIdx;
        }
    }

    // Attack / Defense Panels
    if (board.attackPanel.has_value()) {
        auto look = lookOfAttackPanel(*board.attackPanel, i18n_);
        if (look.valid) {
            float px = (board.attackSide() == Side::Left) ? 18.0f : 212.0f;
            gfx_.drawRectOutline(px, 168.0f, 170.0f, 22.0f, look.bgColor, look.fgColor, 1.5f, 0.2f);
            assets_.drawTextFitted(look.text, px + 85.0f + gfx_.parallaxX(0.2f), 172.0f, 0.7f, 160.0f, 0.42f, look.fgColor, true);
        }
    }
    if (board.defensePanel.has_value()) {
        auto look = lookOfDefensePanel(*board.defensePanel, i18n_);
        if (look.valid) {
            float px = (board.targetSide() == Side::Left) ? 18.0f : 212.0f;
            gfx_.drawRectOutline(px, 168.0f, 170.0f, 22.0f, look.bgColor, look.fgColor, 1.5f, 0.2f);
            assets_.drawTextFitted(look.text, px + 85.0f + gfx_.parallaxX(0.2f), 172.0f, 0.7f, 160.0f, 0.42f, look.fgColor, true);
        }
    }

    // 5. Pop-out Dramatic Effects (z = +0.6 .. +0.9)
    for (const auto& eff : battle_->effects()) {
        float ex = (eff.side == Side::Left) ? 103.0f : 297.0f;
        float ey = 115.0f - (eff.elapsedMs / std::max(1.0f, eff.durationMs)) * 20.0f;
        if (eff.kind == "damage") {
            std::string txt = "-" + std::to_string(eff.amount);
            assets_.drawTextShadow(txt, ex + gfx_.parallaxX(0.8f), ey, 0.8f, 0.78f,
                eff.isDark ? C2D_Color32(210, 90, 255, 255) : C2D_Color32(255, 80, 80, 255), C2D_AlignCenter);
        } else if (eff.kind == "stat") {
            std::string txt = (eff.amount >= 0 ? "+" : "") + std::to_string(eff.amount) + " " + eff.text;
            assets_.drawTextShadow(txt, ex + gfx_.parallaxX(0.8f), ey, 0.8f, 0.62f, C2D_Color32(90, 245, 140, 255), C2D_AlignCenter);
        } else if (eff.kind == "word" || eff.kind == "outcome") {
            std::string txt = i18n_.game(eff.text);
            if (eff.kind == "outcome") txt = i18n_.effect(eff.text);
            assets_.drawTextShadow(txt, 200.0f + gfx_.parallaxX(0.85f), 96.0f, 0.85f, 0.74f, C2D_Color32(255, 230, 90, 255), C2D_AlignCenter);
        } else if (eff.kind == "curse" && !eff.curse.empty()) {
            std::string ck = "curses/medium/" + eff.curse;
            if (assets_.hasSprite(ck)) {
                gfx_.draw3DImage(assets_.getSprite(ck), ex, 115.0f, 0.75f, 48.0f, 48.0f, 0.0f, 0.0f, 0.0f);
            }
        } else if (eff.kind == "death") {
            assets_.drawTextShadow("DEAD", ex + gfx_.parallaxX(0.85f), 108.0f, 0.85f, 0.72f, C2D_Color32(255, 70, 70, 255), C2D_AlignCenter);
        }
    }

    // 6. GF / Doom Counter & Turn Timer Bar (z = +0.15)
    std::string gfText = "GF " + std::to_string(battle_->doomCount());
    if (battle_->doomLimit().has_value()) gfText += "/" + std::to_string(*battle_->doomLimit());
    assets_.drawTextShadow(gfText, 12.0f + gfx_.parallaxX(0.15f), 196.0f, 0.7f, 0.40f,
        battle_->isLastJudgment() ? C2D_Color32(255, 100, 120, 255) : C2D_Color32(220, 230, 245, 255));

    float ratio = battle_->turnTotalMs() > 0.0f ? (battle_->turnRemainingMs() / battle_->turnTotalMs()) : 0.0f;
    ratio = std::max(0.0f, std::min(1.0f, ratio));
    gfx_.drawRect(95.0f, 200.0f, 290.0f, 6.0f, C2D_Color32(30, 35, 45, 200), 0.15f);
    gfx_.drawRect(95.0f, 200.0f, 290.0f * ratio, 6.0f,
        battle_->isOwnTurn() ? C2D_Color32(80, 230, 120, 255) : C2D_Color32(230, 170, 70, 255), 0.15f);

    // 7. Banner / Victory Overlay
    if (board.isOver) {
        gfx_.drawRectOutline(70 + gfx_.parallaxX(0.7f), 78, 260, 74, C2D_Color32(18, 22, 34, 235), C2D_Color32(255, 215, 80, 255), 2.0f, 0.7f);
        std::string winTxt = "DRAW";
        if (!board.winnerIds.empty()) {
            winTxt = "WINNER: ";
            for (size_t i = 0; i < board.winnerIds.size(); ++i) {
                if (const auto* wf = battle_->findFighter(board.winnerIds[i])) {
                    if (i > 0) winTxt += ", ";
                    winTxt += wf->shownName();
                }
            }
        }
        assets_.drawTextFitted(winTxt, 200.0f + gfx_.parallaxX(0.75f), 104.0f, 0.8f, 240.0f, 0.56f, C2D_Color32(255, 230, 120, 255), true);
    }

    // 8. Private Room Chat Ticker
    if (roomIsPrivate_ && !chatHidden_ && !chatLog_.empty()) {
        const auto& lastMsg = chatLog_.back();
        std::string line = lastMsg.sender + ": " + lastMsg.messageText;
        assets_.drawTextFitted(line, 200.0f + gfx_.parallaxX(0.5f), 218.0f, 0.8f, 380.0f, 0.38f,
            lastMsg.isTeamMessage ? C2D_Color32(140, 240, 180, 255) : C2D_Color32(240, 240, 255, 255), true);
    }
}

void App::renderBottomBattle() {
    if (!battle_) return;

    // Top bar: Tabs + Bible + Leave
    if (drawButton(4, 4, 62, 22, "Hand", battleTab_ == BattleTab::Hand ? C2D_Color32(55, 90, 140, 255) : C2D_Color32(34, 40, 52, 255), C2D_Color32(255, 255, 255, 255), battleTab_ == BattleTab::Hand, 0.38f)) {
        audio_.play("click");
        battleTab_ = BattleTab::Hand;
    }
    if (drawButton(70, 4, 68, 22, "Roster", battleTab_ == BattleTab::Roster ? C2D_Color32(55, 90, 140, 255) : C2D_Color32(34, 40, 52, 255), C2D_Color32(255, 255, 255, 255), battleTab_ == BattleTab::Roster, 0.38f)) {
        audio_.play("click");
        battleTab_ = BattleTab::Roster;
    }
    if (roomIsPrivate_) {
        if (drawButton(142, 4, 58, 22, "Chat", battleTab_ == BattleTab::Chat ? C2D_Color32(55, 90, 140, 255) : C2D_Color32(34, 40, 52, 255), C2D_Color32(255, 255, 255, 255), battleTab_ == BattleTab::Chat, 0.38f)) {
            audio_.play("click");
            battleTab_ = BattleTab::Chat;
        }
    }
    if (drawButton(212, 4, 50, 22, "Bible", C2D_Color32(85, 65, 45, 255), C2D_Color32(255, 255, 255, 255), false, 0.36f)) {
        audio_.play("click");
        bibleOpen_ = true;
    }
    if (drawButton(266, 4, 50, 22, "Leave", C2D_Color32(120, 48, 48, 255), C2D_Color32(255, 255, 255, 255), false, 0.36f)) {
        audio_.play("click");
        leaveRoom();
        return;
    }

    // Exchange HP <-> MP/CP modal overlay
    if (exchangeOpen_ && battle_->command().exchange.has_value()) {
        const auto& ex = *battle_->command().exchange;
        gfx_.drawRectOutline(20, 42, 280, 148, C2D_Color32(22, 28, 42, 245), C2D_Color32(255, 215, 80, 255), 2.0f);
        assets_.drawText("Exchange", 32.0f, 50.0f, 0.7f, 0.50f, C2D_Color32(255, 225, 130, 255));
        assets_.drawText("HP: " + std::to_string(ex.hp), 32.0f, 76.0f, 0.7f, 0.48f, C2D_Color32(255, 150, 150, 255));

        assets_.drawText("MP: " + std::to_string(ex.mp), 32.0f, 106.0f, 0.7f, 0.46f, C2D_Color32(150, 200, 255, 255));
        if (drawButton(130, 100, 40, 24, "-5", C2D_Color32(55, 65, 85, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(true, -5);
        if (drawButton(176, 100, 36, 24, "-1", C2D_Color32(55, 65, 85, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(true, -1);
        if (drawButton(218, 100, 36, 24, "+1", C2D_Color32(55, 85, 65, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(true, 1);
        if (drawButton(260, 100, 40, 24, "+5", C2D_Color32(55, 85, 65, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(true, 5);

        assets_.drawText("CP: " + std::to_string(ex.cp), 32.0f, 138.0f, 0.7f, 0.46f, C2D_Color32(255, 225, 130, 255));
        if (drawButton(130, 132, 40, 24, "-5", C2D_Color32(55, 65, 85, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(false, -5);
        if (drawButton(176, 132, 36, 24, "-1", C2D_Color32(55, 65, 85, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(false, -1);
        if (drawButton(218, 132, 36, 24, "+1", C2D_Color32(55, 85, 65, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(false, 1);
        if (drawButton(260, 132, 40, 24, "+5", C2D_Color32(55, 85, 65, 255), C2D_Color32(255, 255, 255, 255))) battle_->changeExchange(false, 5);

        if (drawButton(110, 162, 100, 22, "Done", C2D_Color32(45, 115, 75, 255), C2D_Color32(255, 255, 255, 255))) {
            exchangeOpen_ = false;
        }
        return;
    }

    if (battleTab_ == BattleTab::Hand) {
        const auto& hand = battle_->hand();
        const int cols = 6;
        const float cardW = 48.0f, cardH = 54.0f;
        int totalSlots = static_cast<int>(hand.size()) + (battle_->tradeCard().has_value() ? 1 : 0);

        for (int i = 0; i < totalSlots; ++i) {
            int r = i / cols;
            int c = i % cols;
            float x = 8.0f + c * 51.0f;
            float y = 32.0f + r * 56.0f;
            if (y + cardH > 194.0f) break; // fits 3 rows cleanly (up to 18 cards!)

            bool isTrade = (i == (int)hand.size());
            const HandCard& hc = isTrade ? *battle_->tradeCard() : hand[i];
            int idx = isTrade ? -1 : i;
            bool disabled = battle_->isOwnTurn() && !battle_->canChooseHandCard(idx);
            drawCardThumb(hc.shown(), x, y, cardW, cardH, hc.isChosen || (selectedHandCursor_ == i), hc.chosenOrder, disabled, hc.fake != nullptr, hc.used);
            if (input_.tapped(x, y, cardW, cardH)) {
                selectedHandCursor_ = i;
                battle_->toggleHandCard(idx);
                if (battle_->command().exchange.has_value()) exchangeOpen_ = true;
            }
        }

        // Bottom Context Action Bar (y = 196..238)
        gfx_.drawRect(0, 196, 320, 44, C2D_Color32(18, 22, 32, 255));
        // Inspected card name
        const HandCard* insp = nullptr;
        if (selectedHandCursor_ >= 0 && selectedHandCursor_ < (int)hand.size()) insp = &hand[selectedHandCursor_];
        else if (selectedHandCursor_ == (int)hand.size() && battle_->tradeCard().has_value()) insp = &(*battle_->tradeCard());
        if (insp && insp->shown()) {
            assets_.drawTextFitted(insp->shown()->name, 8.0f, 198.0f, 0.7f, 145.0f, 0.38f, C2D_Color32(220, 235, 255, 255));
        }

        if (battle_->isOver()) {
            if (roomIsPrivate_) {
                if (drawButton(160, 202, 152, 32, "Back to Lobby", C2D_Color32(50, 95, 130, 255), C2D_Color32(255, 255, 255, 255))) {
                    sendRoomAction("reset-game");
                }
            } else {
                if (drawButton(160, 202, 152, 32, "Exit", C2D_Color32(60, 75, 100, 255), C2D_Color32(255, 255, 255, 255))) {
                    leaveRoom();
                }
            }
        } else if (battle_->isOwnTurn()) {
            if (battle_->command().phase == CommandPhase::Purchase) {
                if (drawButton(156, 202, 74, 32, i18n_.game("buy"), C2D_Color32(45, 125, 75, 255), C2D_Color32(255, 255, 255, 255))) {
                    sendRoomAction("submit-command", {{"command", battle_->buildPurchaseCommand(true)}});
                }
                if (drawButton(236, 202, 76, 32, i18n_.game("no"), C2D_Color32(125, 55, 55, 255), C2D_Color32(255, 255, 255, 255))) {
                    sendRoomAction("submit-command", {{"command", battle_->buildPurchaseCommand(false)}});
                }
            } else {
                // Target cycler if attack phase
                if (battle_->command().phase == CommandPhase::Attack) {
                    const auto* aimF = battle_->findFighter(battle_->command().aimPlayerId);
                    std::string tgtLabel = aimF ? aimF->shownName() : "Random";
                    if (drawButton(8, 214, 140, 22, "Tgt: " + tgtLabel, C2D_Color32(45, 55, 78, 255), C2D_Color32(255, 220, 140, 255), false, 0.36f)) {
                        auto enemies = battle_->enemiesOfSelf();
                        if (!enemies.empty()) {
                            selectedTargetCursor_ = (selectedTargetCursor_ + 1) % (int)enemies.size();
                            battle_->aimAt(enemies[selectedTargetCursor_]->id);
                        }
                    }
                }
                std::string actLabel = battle_->command().chosenIndices.empty()
                    ? (battle_->command().phase == CommandPhase::Defense ? i18n_.game("forgive") : i18n_.game("pray"))
                    : "Confirm (X)";
                if (drawButton(158, 202, 154, 32, actLabel, C2D_Color32(45, 120, 75, 255), C2D_Color32(255, 255, 255, 255), true, 0.44f)) {
                    std::string alert;
                    auto cmd = battle_->buildSubmitCommand(alert);
                    if (cmd.has_value()) {
                        sendRoomAction("submit-command", {{"command", *cmd}});
                    } else if (!alert.empty()) {
                        setStatus(i18n_.alert(alert), 2200.0f);
                    }
                }
            }
        } else {
            assets_.drawText("Waiting...", 210.0f, 210.0f, 0.7f, 0.42f, C2D_Color32(160, 175, 195, 255));
        }
    } else if (battleTab_ == BattleTab::Roster) {
        const auto& fighters = battle_->fighters();
        for (size_t i = 0; i < fighters.size(); ++i) {
            const auto& f = fighters[i];
            float y = 34.0f + static_cast<float>(i) * 32.0f - rosterScroll_;
            if (y + 28.0f < 30.0f || y > 236.0f) continue;
            bool isAimed = (battle_->command().aimPlayerId == f.id);
            gfx_.drawRectOutline(8, y, 304, 28, isAimed ? C2D_Color32(95, 45, 55, 255) : C2D_Color32(28, 34, 48, 255), teamColor(f.team), 1.5f);
            assets_.drawTextFitted(f.shownName(), 14.0f, y + 6.0f, 0.7f, 120.0f, 0.40f, f.dead ? C2D_Color32(130, 130, 140, 255) : C2D_Color32(255, 255, 255, 255));
            std::string stats = "HP:" + std::to_string(f.stats.hp) + " MP:" + std::to_string(f.stats.mp) + " CP:" + std::to_string(f.stats.cp);
            assets_.drawText(stats, 142.0f, y + 7.0f, 0.7f, 0.38f, C2D_Color32(190, 235, 200, 255));
            if (input_.tapped(8, y, 304, 28) && battle_->command().phase == CommandPhase::Attack && !f.dead) {
                battle_->aimAt(f.id);
                battleTab_ = BattleTab::Hand;
            }
        }
    } else if (battleTab_ == BattleTab::Chat) {
        for (size_t i = 0; i < chatLog_.size(); ++i) {
            float y = 34.0f + static_cast<float>(i) * 18.0f - chatScroll_;
            if (y + 16.0f < 30.0f || y > 198.0f) continue;
            const auto& m = chatLog_[i];
            assets_.drawTextFitted(m.sender + ": " + m.messageText, 10.0f, y, 0.7f, 300.0f, 0.38f,
                m.isTeamMessage ? C2D_Color32(140, 240, 180, 255) : C2D_Color32(235, 240, 255, 255));
        }
        gfx_.drawRect(0, 200, 320, 40, C2D_Color32(18, 22, 32, 255));
        if (drawButton(8, 205, 110, 28, "Compose", C2D_Color32(45, 95, 130, 255), C2D_Color32(255, 255, 255, 255))) {
            std::string txt;
            if (showKeyboard("Chat message", "", 50, txt) && !txt.empty()) {
                nlohmann::json teamVal = (chatToTeam_ && chatTeamKey_ > 0) ? nlohmann::json(chatTeamKey_) : nlohmann::json(nullptr);
                sendRoomAction("post-message", {{"text", txt}, {"team", teamVal}});
            }
        }
        if (chatTeamKey_ > 0) {
            if (drawButton(124, 205, 90, 28, chatToTeam_ ? "To: Team" : "To: All", C2D_Color32(55, 70, 95, 255), C2D_Color32(255, 255, 255, 255))) {
                chatToTeam_ = !chatToTeam_;
            }
        }
        if (drawButton(220, 205, 92, 28, chatHidden_ ? "Show Top" : "Hide Top", C2D_Color32(65, 65, 85, 255), C2D_Color32(255, 255, 255, 255))) {
            chatHidden_ = !chatHidden_;
        }
    }
}

} // namespace gf
