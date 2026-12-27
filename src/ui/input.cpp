#include "input.hpp"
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
