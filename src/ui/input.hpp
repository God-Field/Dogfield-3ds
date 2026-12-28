#pragma once

#include <cstdint>
#include <string>
#include <3ds.h>

namespace gf {

struct InputState {
    uint32_t down = 0;
    uint32_t held = 0;
    uint32_t up = 0;
    uint32_t repeats = 0; // like down, and again and again while a button is held

    bool touchDown = false;
    bool touchHeld = false;
    bool touchUp = false;
    float touchX = 0.0f;
    float touchY = 0.0f;
    float lastTouchX = 0.0f;
    float lastTouchY = 0.0f;
    float dragDy = 0.0f;

    circlePosition circle{};

#ifdef GODFIELD_MONKEY
    bool isStopped = false;
#endif
    void update();
    bool tapped(float x, float y, float w, float h) const;
    bool pressed(uint32_t key) const { return (down & key) != 0; }
    bool repeated(uint32_t key) const { return (repeats & key) != 0; }
};

bool showKeyboard(const std::string& hint, const std::string& initial, int maxLen, std::string& outText);

} // namespace gf
