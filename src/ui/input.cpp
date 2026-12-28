#include "input.hpp"
#include <algorithm>
#include <cstdlib>
#include <vector>

namespace gf {

void InputState::update() {
    // Counted in scans, one per frame. Setting it starts the count again, so only once.
    static const bool isReady = (hidSetRepeatParameters(20, 5), true);
    (void)isReady;
    hidScanInput();
    repeats = hidKeysDownRepeat();
    down = hidKeysDown();
    held = hidKeysHeld();
    up   = hidKeysUp();
    hidCircleRead(&circle);

    touchPosition tp{};
    hidTouchRead(&tp);

#ifdef GODFIELD_MONKEY
    isStopped = held & KEY_START; // by a real finger
    // Random buttons and taps, mostly those that play cards.
    static int rest = (std::srand(static_cast<unsigned>(osGetTime())), 0);
    static uint32_t key = 0;
    static circlePosition pad{};
    down = up = repeats = 0;
    if (--rest <= 0) {
        up = key;
        static constexpr uint32_t KEYS[] = {KEY_A, KEY_A, KEY_A, KEY_A, KEY_X, KEY_X, KEY_X, KEY_X, KEY_X, KEY_DUP, KEY_DDOWN, KEY_DLEFT, KEY_DRIGHT, KEY_DRIGHT, KEY_L, KEY_R, KEY_B, KEY_ZL, KEY_ZL, KEY_ZR};
        const int choice = std::rand() % 100;
        key = choice < 75 ? KEYS[std::rand() % std::size(KEYS)] : choice < 97 ? static_cast<uint32_t>(KEY_TOUCH) : choice == 97 && std::rand() % 4 == 0 ? static_cast<uint32_t>(KEY_Y) : choice == 98 && std::rand() % 100 == 0 ? static_cast<uint32_t>(KEY_START) : 0;
        if (key == KEY_TOUCH) tp = {static_cast<u16>(std::rand() % 320), static_cast<u16>(std::rand() % 240)};
        // Leaves a battle only now and then.
        if (key == KEY_TOUCH && tp.px < 50 && tp.py < 24 && std::rand() % 300) tp.py += 100;
        down = repeats = key;
        rest = 1 + std::rand() % (std::rand() % 30 == 0 ? 60 : 3);
        pad = std::rand() % 4 ? circlePosition{} : circlePosition{static_cast<s16>(std::rand() % 300 - 150), static_cast<s16>(std::rand() % 300 - 150)};
    } else if (key == KEY_TOUCH) tp = {static_cast<u16>(std::clamp(touchX + std::rand() % 9 - 4, 0.0f, 319.0f)), static_cast<u16>(std::clamp(touchY + std::rand() % 9 - 4, 0.0f, 239.0f))};
    held = key;
    circle = pad;
#endif

    bool wasHeld = touchHeld;
    touchDown = (down & KEY_TOUCH) != 0;
    touchHeld = (held & KEY_TOUCH) != 0;
    touchUp   = (up & KEY_TOUCH) != 0;

    if (touchHeld) {
        float nx = static_cast<float>(tp.px);
        float ny = static_cast<float>(tp.py);
        dragDy = wasHeld ? (ny - touchY) : 0.0f;
        touchX = nx;
        touchY = ny;
        lastTouchX = nx;
        lastTouchY = ny;
    } else {
        dragDy = 0.0f;
    }
}

bool InputState::tapped(float x, float y, float w, float h) const {
    if (!touchDown) return false;
    return touchX >= x && touchX <= x + w && touchY >= y && touchY <= y + h;
}

bool showKeyboard(const std::string& hint, const std::string& initial, int maxLen, std::string& outText) {
#ifdef GODFIELD_MONKEY
    outText = std::rand() % 2 ? "monkey" : "ape";
    return std::rand() % 8 != 0;
#endif
    SwkbdState swkbd;
    swkbdInit(&swkbd, SWKBD_TYPE_NORMAL, 2, maxLen);
    swkbdSetHintText(&swkbd, hint.c_str());
    swkbdSetInitialText(&swkbd, initial.c_str());
    swkbdSetFeatures(&swkbd, SWKBD_ALLOW_HOME | SWKBD_ALLOW_RESET | SWKBD_ALLOW_POWER);

    std::vector<char> buf(static_cast<size_t>(maxLen) * 4 + 16, '\0');
    SwkbdButton btn = swkbdInputText(&swkbd, buf.data(), buf.size());
    if (btn == SWKBD_BUTTON_RIGHT) {
        outText = std::string(buf.data());
        return true;
    }
    return false;
}

} // namespace gf
