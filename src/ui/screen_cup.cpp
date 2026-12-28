#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "net/http_client.hpp"
#include "theme.hpp"

// Tournaments: people sign up in a private room, whose bracket leads to the rooms of the games.
namespace gf {

using namespace theme;

/** How long everybody sees the end of a game before the next one opens. */
static constexpr float END_MS = 4000;

void App::setCup(std::optional<Cup> cup) {
    // The next one begins with new rooms.
    if (!cup) cup_.opened.clear();
    cup_.cup = std::move(cup);
    if (!cup_.hub.empty()) rememberRoom(isCupContestant(), cup_.hub);
}

void App::openCupRoom(const std::string& roomId) {
    if (roomId.empty() || roomId == roomId_) return;
    // Whoever leaves the own game before its end would leave the tournament.
    const bool isPlaying = battle_ && battle_->self() && !battle_->isOver();
    if (isCupGame() && !isPlaying) sendRoomAction("leave-room");
    openRoom(roomMode_, roomId, true);
    if (roomId != cup_.hub) net_.startWatch(3, "modes/" + roomMode_ + "/rooms/" + cup_.hub);
}

/** The own game opens by itself, but only once. For that one and those of others there is the list. */
void App::updateCup(float dtMs) {
    if (page_ != Page::Room || !cup_.cup || roomLeaving_) return;
    if (battle_ && battle_->isOver()) cup_.overMs += dtMs;
    const CupMatch* own = cup_.cup->playingOf(net_.userId());
    if (!own || cup_.opened.contains(own->roomId)) return;
    const std::string next = own->roomId;
    if (next != roomId_) {
        if (battle_ && battle_->self() && (!battle_->isOver() || cup_.overMs < END_MS)) return;
        bibleOpen_ = false;
        openCupRoom(next);
    }
    cup_.opened.insert(next);
}

void App::readyForCup() {
    const std::string uid = net_.userId();
    const CupMatch* match = cup_.cup ? cup_.cup->waitingOf(uid) : nullptr;
    if (!match) return;
    for (int player : match->players) if (player >= 0 && cup_.cup->entrants[player].userId == uid && cup_.cup->isReady(*match, player)) return;
    audio_.play("click");
    cup_.overMs = END_MS; // the next game need not wait either
    sendRoomAction("tournament:ready", {{"data", nullptr}});
}

std::string App::roundName(int matches) const {
    return i18n_.text("mod:tournament", matches == 1 ? "final" : matches == 2 ? "semiFinals" : matches == 4 ? "quarterFinals" : "firstRound");
}

std::optional<App::CupNote> App::cupNote(bool isOnlyOwn) const {
    if (!cup_.cup) return std::nullopt;
    const Cup& cup = *cup_.cup;
    const std::string uid = net_.userId();
    auto word = [this](const char* key) { return i18n_.text("mod:tournament", key); };
    if (const auto* champion = cup.champion()) return isOnlyOwn ? std::nullopt : std::optional<CupNote>({word("champion"), champion->name, ""});
    const bool isIn = cup.isContestant(uid);
    if (cup.playingOf(uid) || (isOnlyOwn && !isIn)) return std::nullopt;
    const CupMatch* own = cup.waitingOf(uid);
    if (!own && isIn) return CupNote{word("after"), word(cup.rounds[cup.currentRound()].size() == 2 ? "otherSemiFinal" : "otherGames"), ""};
    const auto waiting = own ? std::vector<const CupMatch*>{own} : cup.waiting();
    if (waiting.empty()) return std::nullopt;
    int64_t startsAt = waiting[0]->startsAt;
    for (const auto* match : waiting) startsAt = std::min(startsAt, match->startsAt);
    const int64_t now = HttpClient::serverTimeMs();
    CupNote note{word(own ? "yourGame" : "nextGame"), now ? std::to_string(std::max<int64_t>(0, (startsAt - now + 500) / 1000)) : "...", ""};
    if (own) for (int player : own->players) {
        if (player < 0) continue;
        const auto& other = cup.entrants[player];
        if (!other.userId.empty() && other.userId != uid) note.other = i18n_.replaceFirst(word(cup.isReady(*own, player) ? "isReady" : "waitsFor"), "{{name}}", other.name);
    }
    return note;
}

void App::drawCupNote(float x, float y, float w, float h, const CupNote& note) {
    paint_.framed(x, y, w, h, 10, CREAM_YELLOW, ORANGE_DARK, 2);
    const float line = note.other.empty() ? h * 0.36f : h * 0.25f;
    paint_.text(note.title, x + 8, y + 2, w - 16, line, {std::min(17.0f, line), ORANGE_DARK, true, Align::Center});
    const float rest = note.other.empty() ? h - line - 2 : h - 2 * line - 3;
    paint_.text(note.words, x + 8, y + line, w - 16, rest, {std::min(32.0f, rest * 0.95f), HOT_PINK, true, Align::Center});
    if (!note.other.empty()) paint_.text(note.other, x + 8, y + h - line - 3, w - 16, line, {std::min(15.0f, line), BRAND, true, Align::Center});
}

/** A column for every round, and the winners of two matches meet between them. */
void App::drawBracket(float x, float y, float w, float h) {
    if (!cup_.cup) return;
    const Cup& cup = *cup_.cup;
    const std::string uid = net_.userId();
    const int rounds = static_cast<int>(cup.rounds.size()), current = cup.currentRound();
    const float gap = 12, width = std::min(150.0f, (w - (rounds - 1) * gap) / rounds), start = x + (w - rounds * width - (rounds - 1) * gap) / 2;
    const float top = y + 18, room = h - 18;
    for (int r = 0; r < rounds; ++r) {
        const auto& round = cup.rounds[r];
        const int count = static_cast<int>(round.size());
        const float left = start + r * (width + gap), step = room / count, height = std::min(42.0f, step - 3);
        paint_.round(left, y, width, 15, 7, r == current ? ORANGE_DARK : BRAND);
        paint_.text(roundName(count), left + 4, y, width - 8, 15, {12, r == current ? CREAM_YELLOW : MINT, true, Align::Center});
        for (int i = 0; i < count; ++i) {
            const CupMatch& match = round[i];
            const float middle = top + (i + 0.5f) * step, boxTop = middle - height / 2;
            if (r + 1 < rounds) {
                const float turn = left + width + gap / 2, target = top + (i / 2 + 0.5f) * step * 2;
                paint_.rect(left + width, middle, gap / 2, 1, BRAND);
                paint_.rect(turn, std::min(middle, target), 1, std::fabs(target - middle) + 1, BRAND);
                if (i % 2 == 0) paint_.rect(turn, target, gap / 2, 1, BRAND);
            }
            paint_.setAlpha(match.isBye() ? 0.55f : 1.0f);
            paint_.framed(left, boxTop, width, height, 5, match.isPlaying ? PEACH : CREAM, match.isPlaying ? ORANGE : TAN, match.isPlaying ? 2 : 1);
            const float line = (height - 2) / 2;
            for (int side : {0, 1}) {
                const int player = match.players[side];
                if (player < 0) continue;
                const auto& entrant = cup.entrants[player];
                const bool isOwn = !entrant.userId.empty() && entrant.userId == uid, hasLost = match.winner == 1 - side;
                const float lineTop = boxTop + 1 + side * line, size = std::min(16.0f, line * 0.88f);
                paint_.setAlpha(match.isBye() ? 0.55f : hasLost ? 0.45f : 1.0f);
                if (isOwn) paint_.round(left + 2, lineTop, width - 4, line, 3, YELLOW_PALE);
                paint_.text(entrant.name, left + 5, lineTop, width - 24, line, {size, isOwn ? HOT_PINK : entrant.userId.empty() ? SLATE : TEXT, !hasLost});
                if (!match.isBye()) paint_.text(std::to_string(match.wins[side]), left + width - 18, lineTop, 13, line, {size, match.winner == side ? HOT_PINK : BRAND, true, Align::Right});
            }
            paint_.setAlpha(1.0f);
        }
    }
}

void App::renderTopCup() {
    drawBackdrop("room", false);
    drawTitleBar(i18n_.modeName(roomMode_), roomState_.users.empty() ? "" : fillField(i18n_.privateRoom("userCount"), "count", std::to_string(roomState_.users.size())));
    paint_.setDepth(0.3f);
    drawBracket(8, 25, 384, 211);
    paint_.setDepth(0.0f);
}

void App::updateCupHub() {
    updateFocus(160, 110);
    if (input_.pressed(KEY_X)) readyForCup();
}

/** Under the board after a game. */
void App::drawCupActions(float x, float y, float w, float h) {
    const std::string uid = net_.userId();
    const CupMatch* match = cup_.cup ? cup_.cup->waitingOf(uid) : nullptr;
    const float part = match ? (w - 6) / 2 : w;
    if (match) {
        const bool isReady = std::any_of(match->players, match->players + 2, [&](int player) { return player >= 0 && cup_.cup->entrants[player].userId == uid && cup_.cup->isReady(*match, player); });
        if (drawMainAction(x, y, part, h, i18n_.text("mod:tournament", "ready"), true, !isReady)) readyForCup();
    }
    if (drawMainAction(x + w - part, y, part, h, i18n_.text("mod:tournament", "bracket"), !match)) {
        audio_.play("click");
        openCupRoom(cup_.hub);
    }
}

void App::renderBottomCup() {
    drawBackdrop("room", true);
    const std::string uid = net_.userId();
    const Cup& cup = *cup_.cup;
    float y = 28;
    if (const auto note = cupNote(false)) {
        drawCupNote(40, y, 240, 72, *note);
        y += 80;
    }
    // What the player can do now
    if (const CupMatch* match = cup.waitingOf(uid)) {
        const bool isReady = std::any_of(match->players, match->players + 2, [&](int player) { return player >= 0 && cup.entrants[player].userId == uid && cup.isReady(*match, player); });
        if (drawMainAction(70, y, 180, 38, i18n_.text("mod:tournament", "ready"), true, !isReady)) readyForCup();
        y += 46;
    } else if (cup.currentRound() < 0 && !roomState_.users.empty() && roomState_.users[0].userId == uid) {
        if (drawMainAction(50, y, 220, 40, i18n_.text("mod:tournament", "again"), true)) {
            audio_.play("click");
            sendRoomAction("tournament:again", {{"data", nullptr}});
        }
        y += 48;
    }

    // The games that are played now
    std::vector<const CupMatch*> playing;
    for (const auto& round : cup.rounds) for (const auto& match : round) if (match.isPlaying) playing.push_back(&match);
    const int count = static_cast<int>(playing.size()), columns = count > 3 ? 2 : 1, rows = std::max(1, (count + columns - 1) / columns);
    const float step = std::min(40.0f, (214 - y) / rows), width = columns == 2 ? 150 : 250, left = 160 - (columns * width + (columns - 1) * 4) / 2;
    std::string chosen;
    for (int i = 0; i < count; ++i) {
        const CupMatch& match = *playing[i];
        const bool isOwn = cup.playsIn(match, uid);
        const float x = left + (i % columns) * (width + 4), top = y + (i / columns) * step, h = step - 4, tag = columns == 2 ? 44 : 66;
        auto name = [&](int side) { return match.players[side] < 0 ? std::string() : cup.entrants[match.players[side]].name; };
        paint_.framed(x, top, width, h, std::min(8.0f, h / 3), PEACH, ORANGE, 2);
        paint_.text(name(0) + " " + std::to_string(match.wins[0]) + " : " + std::to_string(match.wins[1]) + " " + name(1), x + 7, top, width - tag - 14, h, {std::min(17.0f, h * 0.6f), TEXT, true});
        paint_.round(x + width - tag - 4, top + 4, tag, h - 8, 5, isOwn ? HOT_PINK : ORANGE_DARK);
        paint_.text(i18n_.text("mod:tournament", isOwn ? "play" : "watch"), x + width - tag, top + 4, tag - 8, h - 8, {std::min(15.0f, h * 0.5f), CREAM, true, Align::Center});
        if (press(x, top, width, h, 8)) chosen = match.roomId;
    }

    drawFooter(false);
    drawNavigation(true);
    if (drawBarButton(110, 2, 44, "chat-all")) {
        audio_.play("click");
        writeMessage();
    }
    // The page changes only once everything is drawn.
    if (!chosen.empty() && page_ == Page::Room) {
        audio_.play("click");
        cup_.opened.insert(chosen);
        openCupRoom(chosen);
    }
}

} // namespace gf
