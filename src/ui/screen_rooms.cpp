#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "theme.hpp"

// The rooms of a mode where everybody can join: a list below, and what is known about the chosen one above.
namespace gf {

using namespace theme;

static constexpr float LIST_TOP = 28, LIST_BOTTOM = 214, NEW_HEIGHT = 34, ROW_TOP = 42, ROW_HEIGHT = 34, ROW_STEP = 38;
static constexpr float LIST_LEFT = 14, LIST_WIDTH = 292, REFRESH_MS = 2000;
static constexpr int ROOM_NAME_LENGTH = 20;

static const char* const STATES[] = {"waiting", "battle", "closed"};

static uint32_t groundOf(OpenRoom::State state) { return state == OpenRoom::Waiting ? YELLOW_WHISPER : state == OpenRoom::Battle ? ROSE_WHISPER : NEUTRAL; }
static uint32_t inkOf(OpenRoom::State state) { return state == OpenRoom::Waiting ? rgb(0xaa7722) : state == OpenRoom::Battle ? PINK : SLATE; }

void App::enterRooms(const std::string& mode) {
    net_.stopAllWatches();
    page_ = Page::Rooms;
    // The list of a moment ago is better than none.
    if (listMode_ != mode) {
        openRooms_.clear();
        areRoomsKnown_ = false;
        chosenRoomId_.clear();
        roomScroll_ = 0;
    }
    listMode_ = mode;
    isRoomListHeld_ = false;
    roomListTag_ = net_.callFunctionAsync(mode + ":list", {{"data", nullptr}});
}

int App::chosenRoom() const {
    for (size_t i = 0; i < openRooms_.size(); ++i) if (openRooms_[i].id == chosenRoomId_) return static_cast<int>(i);
    return -1;
}

/** -1 is the button for a new room. */
void App::chooseRoom(int index) {
    chosenRoomId_ = index < 0 ? "" : openRooms_[index].id;
    const float top = index < 0 ? 0 : ROW_TOP + index * ROW_STEP, bottom = index < 0 ? NEW_HEIGHT : top + ROW_HEIGHT;
    roomScroll_ = std::clamp(roomScroll_, bottom - (LIST_BOTTOM - LIST_TOP), top);
}

void App::askRoomName() {
    const std::string proposal = fillField(i18n_.text("mod:open-melee", "room"), "name", config_.playerName);
    askText(i18n_.text("mod:open-melee", "roomName"), firstLetters(proposal, ROOM_NAME_LENGTH), ROOM_NAME_LENGTH, [this](const std::string& text) {
        const size_t first = text.find_first_not_of(' '), last = text.find_last_not_of(' ');
        if (first == std::string::npos || page_ != Page::Rooms || isBusy_) return;
        createRoom(listMode_, {{"password", OpenRoom::freeName(text.substr(first, last - first + 1), openRooms_, ROOM_NAME_LENGTH)}});
    });
}

void App::enterOpenRoom(int index) {
    if (isBusy_) return;
    if (index < 0) {
        audio_.play("click");
        return askRoomName();
    }
    const OpenRoom room = openRooms_[index];
    if (room.state == OpenRoom::Closed) return;
    audio_.play("click");
    openRoom(listMode_, room.id);
}

void App::updateRooms() {
    if (input_.pressed(KEY_B)) {
        audio_.play("click");
        return enterMenu();
    }
    if (input_.pressed(KEY_Y)) return openBible();
    if (roomListTag_ == 0 && (roomListTimerMs_ += frameMs_) >= REFRESH_MS) {
        roomListTag_ = net_.callFunctionAsync(listMode_ + ":list", {{"data", nullptr}});
    }

    const int count = static_cast<int>(openRooms_.size()), chosen = chosenRoom();
    if (input_.repeated(KEY_DOWN)) chooseRoom(std::min(count - 1, chosen + 1));
    if (input_.repeated(KEY_UP)) chooseRoom(std::max(-1, chosen - 1));
    if (input_.pressed(KEY_X)) return enterOpenRoom(-1);
    if (input_.pressed(KEY_A)) return enterOpenRoom(chosenRoom());

    // The stylus moves the list, and a tap opens a room.
    const bool isInside = input_.touchY > 22 && input_.touchY < 218;
    if (input_.touchDown && isInside) {
        isRoomListHeld_ = true;
        roomListMoved_ = 0;
    }
    if (isRoomListHeld_) {
        const float y = input_.touchY - LIST_TOP + roomScroll_;
        const bool isAcross = input_.touchX >= LIST_LEFT && input_.touchX <= LIST_LEFT + LIST_WIDTH;
        int under = -2;
        if (isAcross && y >= 0 && y <= NEW_HEIGHT) under = -1;
        else if (isAcross && y >= ROW_TOP && std::fmod(y - ROW_TOP, ROW_STEP) <= ROW_HEIGHT && static_cast<int>((y - ROW_TOP) / ROW_STEP) < count) under = static_cast<int>((y - ROW_TOP) / ROW_STEP);
        if (input_.touchHeld) {
            if (input_.touchDown && under >= -1) chosenRoomId_ = under < 0 ? "" : openRooms_[under].id;
            roomListMoved_ += std::fabs(input_.dragDy);
            if (roomListMoved_ > 5) roomScroll_ -= input_.dragDy;
        } else {
            isRoomListHeld_ = false;
            // The list may have changed under the stylus.
            if (roomListMoved_ <= 5 && under >= -1 && under == chosenRoom()) return enterOpenRoom(under);
        }
    }
    roomScroll_ = std::clamp(roomScroll_, 0.0f, std::max(0.0f, ROW_TOP + count * ROW_STEP - (LIST_BOTTOM - LIST_TOP)));
}

void App::renderTopRooms() {
    drawBackdrop("menu", false);
    int users = 0;
    for (const auto& room : openRooms_) users += room.users;
    drawTitleBar(i18n_.modeName(listMode_), fillField(i18n_.menu("userCount"), "count", std::to_string(users)));

    paint_.setDepth(0.3f);
    const int chosen = chosenRoom();
    if (chosen < 0) {
        const std::string words = !areRoomsKnown_ ? std::string(1 + static_cast<int>(timeSec_ * 2) % 3, '.')
            : i18n_.text("mod:open-melee", openRooms_.empty() ? "none" : "newRoom");
        paint_.plate(60, 88, 280, 72, 12, MINT, BRAND);
        paint_.text(words, 72, 88, 256, 72, {28, BRAND, true, Align::Center});
        paint_.setDepth(0.0f);
        return;
    }

    const OpenRoom& room = openRooms_[chosen];
    paint_.framed(40, 40, 320, 176, 14, MINT, BRAND, 3);
    paint_.text(room.name, 54, 46, 292, 38, {28, BRAND, true, Align::Center});
    paint_.framed(54, 90, 140, 26, 8, groundOf(room.state), inkOf(room.state), 1);
    paint_.text(i18n_.text("mod:open-melee", STATES[room.state]), 60, 90, 128, 26, {17, inkOf(room.state), true, Align::Center});
    paint_.round(206, 90, 140, 26, 13, BRAND);
    const std::string year = std::to_string(room.gf) + (room.tiebreakGF ? " /" + std::to_string(*room.tiebreakGF) : "");
    paint_.text("G.F." + year, 212, 90, 128, 26, {17, MINT, true, Align::Center});

    // A place for everybody who fits, with the signs of the teams
    const int seats = std::max<int>(room.places, room.players.size()), columns = std::max(1, std::min(seats, 9)), rows = std::max(1, (seats + columns - 1) / columns);
    const float step = std::min(32.0f, 292.0f / columns), size = std::min(step - 4, 52.0f / rows - 2);
    paint_.round(54, 124, 292, 58, 8, PAGE);
    for (int i = 0; i < seats; ++i) {
        const float x = 200 - columns * step / 2 + (i % columns) * step + (step - size) / 2, y = 153 - rows * (size + 2) / 2 + (i / columns) * (size + 2);
        if (i >= static_cast<int>(room.players.size())) {
            paint_.round(x + size / 2 - 4, y + size / 2 - 4, 8, 8, 4, MINT);
            continue;
        }
        const TeamLook& team = teamLook(room.players[i].team);
        paint_.setAlpha(room.players[i].dead ? 0.4f : 1.0f);
        paint_.framed(x, y, size, size, size / 4, team.ground, team.line, 1);
        paint_.icon(team.icon, x + size * 0.18f, y + size * 0.18f, size * 0.64f, team.line);
        paint_.setAlpha(1.0f);
    }
    paint_.text(fillField(i18n_.menu("userCount"), "count", std::to_string(room.users)), 54, 187, 292, 22, {15, BRAND, false, Align::Center});
    paint_.setDepth(0.0f);
}

void App::renderBottomRooms() {
    drawBackdrop("menu", true);
    const float top = LIST_TOP - roomScroll_;
    const int chosen = chosenRoom();
    if (top + NEW_HEIGHT > 20) {
        if (chosen < 0) drawFocus(60, top, 200, NEW_HEIGHT, 10);
        paint_.plate(60, top, 200, NEW_HEIGHT, 10, MINT, BRAND);
        paint_.text(isBusy_ ? std::string(1 + static_cast<int>(timeSec_ * 2) % 3, '.') : i18n_.text("mod:open-melee", "newRoom"), 70, top, 180, NEW_HEIGHT, {22, BRAND, true, Align::Center});
    }
    for (int i = 0; i < static_cast<int>(openRooms_.size()); ++i) {
        const OpenRoom& room = openRooms_[i];
        const float y = top + ROW_TOP + i * ROW_STEP;
        if (y > 222 || y + ROW_HEIGHT < 18) continue;
        if (i == chosen) drawFocus(LIST_LEFT, y, LIST_WIDTH, ROW_HEIGHT, 8);
        paint_.framed(LIST_LEFT, y, LIST_WIDTH, ROW_HEIGHT, 8, MINT, BRAND, 2);
        paint_.round(LIST_LEFT + 6, y + 7, 78, 20, 6, groundOf(room.state));
        paint_.text(i18n_.text("mod:open-melee", STATES[room.state]), LIST_LEFT + 9, y + 7, 72, 20, {13, inkOf(room.state), true, Align::Center});
        paint_.text(room.name, LIST_LEFT + 92, y, 146, ROW_HEIGHT, {17, BRAND, true});
        const std::string taken = std::to_string(room.players.size()) + (room.places > 0 ? "/" + std::to_string(room.places) : "");
        paint_.icon("icons/users", LIST_LEFT + 242, y + 10, 14, BRAND);
        paint_.text(taken, LIST_LEFT + 258, y, 28, ROW_HEIGHT, {14, BRAND, true, Align::Center});
        if (room.state == OpenRoom::Closed) paint_.round(LIST_LEFT, y, LIST_WIDTH, ROW_HEIGHT, 8, rgb(0x000000, 70));
    }
    drawNavigation(true);
    drawFooter(false);
}

} // namespace gf
