#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "theme.hpp"

// The parts that several screens share. Sizes in comments and factors of 300 are the design pixels of the original.
namespace gf {

using namespace theme;

bool App::taps(float x, float y, float w, float h) const {
    return !areTapsBlocked_ && input_.tapped(x, y, w, h);
}

bool App::press(float x, float y, float w, float h, float radius) {
    const bool isHeld = !areTapsBlocked_ && input_.touchHeld && input_.touchX >= x && input_.touchX <= x + w && input_.touchY >= y && input_.touchY <= y + h;
    if (isHeld) paint_.round(x, y, w, h, radius, rgb(0x000000, 48));
    if (areTapsBlocked_) return false;
    areas_.push_back({x, y, w, h});
    if (isKeyPress_ && focus_.x == x && focus_.y == y && focus_.w == w && focus_.h == h) {
        isKeyPress_ = false;
        return true;
    }
    return taps(x, y, w, h);
}

/** Tells the screens apart, each of which starts with a focus of its own. */
int App::screenId() const {
    if (sheet_ != Sheet::None) return 1000 + static_cast<int>(sheet_);
    const int room = page_ != Page::Room ? 0 : !battle_ ? (cup_.cup ? 19 : 1) : 2 + static_cast<int>(battleTab_) * 2 + (exchangeOpen_ ? 1 : 0);
    return static_cast<int>(page_) * 20 + room;
}

bool App::hasFocusAt(float x, float y) const {
    return isFocusOn_ && hasFocus_ && x >= focus_.x && x <= focus_.x + focus_.w && y >= focus_.y && y <= focus_.y + focus_.h;
}

void App::updateFocus(float x, float y, uint32_t keys, bool isRepeating) {
    isFocusUsed_ = true;
    if (focusScreen_ != screenId()) {
        // The areas are those of the former screen. Nothing dangerous is ready to be pressed at once.
        focusScreen_ = screenId();
        areas_.clear();
        hasFocus_ = canRepeat_ = false;
        isFocusOn_ = wereKeysLast_ && sheet_ != Sheet::DeleteAccount && sheet_ != Sheet::Abandon;
        return;
    }
    if (input_.touchDown) isFocusOn_ = false;
    if (areas_.empty()) return;

    // What was there may have moved, or gone.
    if (hasFocus_) x = focus_.x + focus_.w / 2, y = focus_.y + focus_.h / 2;
    focus_ = *std::min_element(areas_.begin(), areas_.end(), [&](const Area& a, const Area& b) {
        auto away = [&](const Area& area) { return std::hypot(area.x + area.w / 2 - x, area.y + area.h / 2 - y); };
        return away(a) < away(b);
    });
    hasFocus_ = true;

    int dx = 0, dy = 0;
    if (input_.repeated(KEY_LEFT & keys)) dx = -1;
    else if (input_.repeated(KEY_RIGHT & keys)) dx = 1;
    else if (input_.repeated(KEY_UP & keys)) dy = -1;
    else if (input_.repeated(KEY_DOWN & keys)) dy = 1;
    if (dx || dy) {
        if (!isFocusOn_) {
            isFocusOn_ = true;
            return;
        }
        // The next one in this direction, and rather one straight ahead
        const Area from = focus_;
        float best = 1e9f;
        for (const Area& area : areas_) {
            const float overX = area.x + area.w / 2 - from.x - from.w / 2, overY = area.y + area.h / 2 - from.y - from.h / 2;
            const float ahead = dx ? overX * dx : overY * dy;
            if (ahead < 2) continue;
            const float gapX = std::max({0.0f, area.x - from.x - from.w, from.x - area.x - area.w}), gapY = std::max({0.0f, area.y - from.y - from.h, from.y - area.y - area.h});
            // Buttons beside each other are not above each other.
            const float clear = dx > 0 ? area.x - from.x - from.w : dx < 0 ? from.x - area.x - area.w : dy > 0 ? area.y - from.y - from.h : from.y - area.y - area.h;
            // Left and right stay in the row.
            if (clear < -1 || (dx && gapY > 4)) continue;
            const float score = (dx ? gapX + gapY * 4 : gapY + gapX * 4) + std::fabs(dx ? overY : overX) * 0.1f;
            if (score < best) best = score, focus_ = area;
        }
    }
    // The press that opened this screen does not go on in it.
    canRepeat_ |= input_.pressed(KEY_A);
    if (isFocusOn_ && (input_.pressed(KEY_A) || (isRepeating && canRepeat_ && input_.repeated(KEY_A)))) isKeyPress_ = true;
}

void App::drawFocusRing() {
    if (!isFocusUsed_ || !isFocusOn_ || !hasFocus_) return;
    const float x = focus_.x - 2, y = focus_.y - 2, w = focus_.w + 4, h = focus_.h + 4;
    for (float top : {y, y + h - 3}) paint_.rect(x + 2, top, w - 4, 3, ORANGE);
    for (float left : {x, x + w - 3}) paint_.rect(left, y + 2, 3, h - 4, ORANGE);
}

void App::drawBackdrop(const std::string& name, bool isBottom) {
    paint_.setDepth(-1.5f);
    // Deep pictures move sideways, so they reach over both edges.
    if (isBottom) paint_.sprite("screens/" + name, -40, 0, 400, 240);
    else paint_.sprite("screens/" + name, -8, -5, 416, 250);
    paint_.setDepth(0.0f);
}

void App::drawTitleBar(const std::string& title, const std::string& right) {
    paint_.setDepth(0.0f);
    paint_.rect(-8, 0, 416, 20, BRAND);
    paint_.text(title, 10, 0, 180, 20, {13, MINT, true});
    paint_.text(right, 210, 0, 180, 20, {11, MINT, false, Align::Right});
}

bool App::drawBarButton(float x, float y, float w, const std::string& icon, const std::string& label, bool isActive) {
    paint_.round(x, y, w, 18, 4, isActive ? YELLOW_PALE : MINT);
    if (label.empty()) {
        paint_.icon("icons/" + icon, x + (w - 14) / 2, y + 2, 14, BRAND);
    } else {
        paint_.icon("icons/" + icon, x + 4, y + 2, 14, BRAND);
        paint_.text(label, x + 20, y, w - 24, 18, {11, BRAND, false, Align::Center});
    }
    return press(x, y, w, 18, 4);
}

void App::drawNavigation(bool hasBack) {
    paint_.rect(0, 0, 320, 22, BRAND);
    if (hasBack && drawBarButton(4, 2, 44, "back")) {
        audio_.play("click");
        if (bibleOpen_) bibleOpen_ = false;
        else if (page_ == Page::Menu) goHome();
        else if (page_ == Page::Duel || page_ == Page::Rooms) enterMenu();
        else if (page_ == Page::Room) leaveLobby();
        else if (page_ == Page::Replays) enterMenu();
        else if (page_ == Page::Settings) signedInOnce_ ? enterMenu() : goHome();
    }
    if (!bibleOpen_ && page_ == Page::Menu && hasReplays() && drawReplaysButton(140, 2, 88)) return enterReplays();
    if (!bibleOpen_ && drawBarButton(236, 2, 80, "reference", i18n_.reference("reference"))) openBible();
}

void App::drawFooter(bool hasSettings) {
    paint_.rect(0, 218, 320, 22, BRAND);
    paint_.text(config_.playerName, 8, 218, 96, 22, {11, MINT});
    if (hasSettings && drawBarButton(112, 220, 96, "settings", i18n_.settings("settings"))) {
        audio_.play("click");
        page_ = Page::Settings;
    }
    // Ten steps of volume. The speaker mutes.
    const float left = 236;
    paint_.icon(config_.muted ? "icons/muted" : "icons/volume", left - 18, 221, 16, MINT);
    if (press(left - 22, 219, 20, 20, 4)) {
        config_.muted = !config_.muted;
        audio_.setMuted(config_.muted);
        audio_.play("click");
        config_.save();
    }
    for (int step = 0; step < 10; ++step) {
        const bool isOn = !config_.muted && config_.volume > step * 10;
        paint_.rect(left + step * 8, 222, 7, 14, isOn ? MINT : rgb(0xeeffee, 80));
        if (press(left + step * 8, 219, 8, 20, 0)) {
            config_.volume = (step + 1) * 10;
            config_.muted = false;
            audio_.setMuted(false);
            audio_.setVolume(config_.volume);
            audio_.play("click");
            config_.save();
        }
    }
}

uint32_t App::selectionColor() const {
    return (page_ == Page::Room || page_ == Page::Replay) && battle_ && battle_->isDark() ? GREEN_NEON : HOT_PINK;
}

void App::drawFocus(float x, float y, float w, float h, float radius) {
    paint_.round(x - 2, y - 2, w + 4, h + 4, radius + 2, selectionColor());
}

bool App::drawMainAction(float x, float y, float w, float h, const std::string& label, bool isFocused, bool isEnabled) {
    const float radius = std::min(12.0f, h / 3);
    if (isFocused && isEnabled && !isFocusOn_) drawFocus(x, y, w, h, radius);
    paint_.framed(x, y, w, h, radius, CREAM_YELLOW, TAN, h > 30 ? 3 : 2);
    paint_.text(label, x + 8, y, w - 16, h, {std::min(28.0f, h * 0.62f), TEXT, true, Align::Center});
    if (!isEnabled) {
        paint_.round(x, y, w, h, radius, HALF_BLACK);
        return false;
    }
    return press(x, y, w, h, radius);
}

bool App::drawPlateButton(float x, float y, float w, float h, const std::string& label, float size, uint32_t fill, uint32_t ink, bool isFocused) {
    const float radius = std::min(12.0f, h / 3);
    if (isFocused) drawFocus(x, y, w, h, radius);
    paint_.plate(x, y, w, h, radius, fill, ink);
    paint_.text(label, x + 7, y, w - 14, h, {size, ink, true, Align::Center});
    return press(x, y, w, h, radius);
}

void App::drawGf(float x, float y, float w, float h, float size, std::optional<int> gf) {
    if (!gf) {
        paint_.framed(x, y, w, h, h / 2, BRAND, MINT, 1);
        paint_.text(i18n_.privateRoom("tiebreakNone"), x + 6, y, w - 12, h, {size, MINT, false, Align::Center});
        return;
    }
    paint_.round(x, y, w, h, h / 2, MINT);
    const std::string number = std::to_string(*gf);
    const float name = paint_.width("G.F.", size, true), total = name + paint_.width(number, size, true);
    paint_.text("G.F.", x + (w - total) / 2, y, name + 1, h, {size, ORANGE_DARK, true});
    paint_.text(number, x + (w - total) / 2 + name, y, w, h, {size, PINK_LIGHT, true});
}

bool App::drawTiebreakButton(float x, float y, std::optional<int> gf, bool isEnabled) {
    const float w = 104, h = 38;
    paint_.plate(x, y, w, h, 6, BRAND, MINT);
    paint_.text(i18n_.privateRoom("tiebreak"), x + 6, y + 3, w - 12, 15, {13, MINT, true, Align::Center});
    drawGf(x + 18, y + 19, w - 36, 14, 11, gf);
    return isEnabled && press(x, y, w, h, 6);
}

std::string App::userCount(int index) const {
    auto it = userCounts_.find(modes_[index].key);
    return fillField(i18n_.menu("userCount"), "count", std::to_string(it == userCounts_.end() ? 0 : it->second));
}

void App::drawModeCard(float x, float y, float w, float h, int index, const std::string& strip) {
    const std::string &key = modes_[index].key, &base = modes_[index].base;
    uint32_t ground = LAVENDER, ink = BRAND_BLUE, band = BRAND_BLUE, bandInk = LAVENDER;
    const float radius = std::min(16.0f, h * 0.14f);
    if (base == "private") {
        ground = BRAND, ink = MINT, band = MINT, bandInk = BRAND;
        // Its colors the other way round, so that they are told apart
        if (key == "open-melee") ground = MINT, ink = BRAND, band = BRAND, bandInk = MINT;
        if (key == "tournament") ground = CREAM_YELLOW, ink = ORANGE_DARK, band = ORANGE_DARK, bandInk = CREAM_YELLOW;
        paint_.plate(x, y, w, h, radius, ground, ink, 2, 1);
    } else {
        if (base == "duel") ground = ROSE_WHISPER, ink = band = PINK, bandInk = ROSE_WHISPER;
        paint_.framed(x, y, w, h, radius, ground, ink, 2);
    }
    paint_.text(i18n_.modeName(key), x + 6, y + h * 0.04f, w - 12, h * 0.44f, {h * 0.33f, ink, true, Align::Center});
    paint_.rect(x + 4, y + h * 0.49f, w - 8, h * 0.23f, band);
    paint_.text(strip, x + 8, y + h * 0.49f, w - 16, h * 0.23f, {std::max(11.0f, h * 0.15f), bandInk, false, Align::Right});
    paint_.text(i18n_.modeDesc(key), x + 6, y + h * 0.74f, w - 12, h * 0.2f, {std::max(10.0f, h * 0.12f), ink, false, Align::Center});
}

bool App::drawServerChoice(float x, float y, float w) {
    static const char* const profiles[2] = {"official", "dogfield"};
    static const char* const names[2] = {"godfield.net", "Dogfield"};
    bool isChanged = false;
    for (int i = 0; i < 2; ++i) {
        const bool isOn = config_.serverProfile == profiles[i];
        const float width = (w - 6) / 2, left = x + i * (width + 6);
        paint_.framed(left, y, width, 24, 6, isOn ? BRAND : MINT, BRAND, 1);
        paint_.text(names[i], left + 6, y, width - 12, 24, {12, isOn ? MINT : BRAND, true, Align::Center});
        if (press(left, y, width, 24, 6) && !isOn) {
            audio_.play("click");
            setServer(profiles[i]);
            isChanged = true;
        }
    }
    return isChanged;
}

void App::drawNameBadge(float x, float y, float w, float h, const Fighter& fighter) {
    const TeamLook& team = teamLook(fighter.team);
    paint_.framed(x, y, w, h, h / 2, team.ground, team.line, 1);
    const float icon = h * 0.6f;
    paint_.icon(team.icon, x + h * 0.24f, y + (h - icon) / 2, icon, team.line);
    paint_.text(fighter.shownName(), x + h, y, w - h * 1.5f, h, {h * 0.68f, nameColor(fighter), true, Align::Center});
}

// A bubble is 300 x 90 in the original, with a frame of 5, a picture of 80 and two mint plates.
void App::drawBubbleFrame(float x, float y, float w, const std::string& title, uint32_t color) {
    const float s = w / 300, left = std::round(90 * s), right = std::round(w - 5 * s), middle = std::round(39 * s), pad = std::max(1.0f, std::round(5 * s));
    paint_.round(x, y, w, std::round(90 * s), 5 * s + 1, PAGE);
    paint_.rect(x + left, y + pad, right - left, middle - pad, MINT_PALE);
    const float line = std::max(1.0f, std::round(s));
    paint_.rect(x + left + line, y + pad + line, right - left - 2 * line, 1, PAGE);
    paint_.rect(x + left + line, y + middle - line - 1, right - left - 2 * line, 1, PAGE);
    paint_.rect(x + left + line, y + pad + line, 1, middle - pad - 2 * line, PAGE);
    paint_.rect(x + right - line - 1, y + pad + line, 1, middle - pad - 2 * line, PAGE);
    paint_.rect(x + left, y + middle + 1, right - left, std::round(85 * s) - middle - 1, MINT_PALE);
    paint_.text(title, x + left + 6 * s, y + pad, right - left - 10 * s, middle - pad, {23 * s, color, true});
}

void App::drawArt(const std::string& key, const std::string& name, uint32_t color, float x, float y, float w, float h) {
    if (assets_.hasSprite(key)) return paint_.sprite(key, x, y, w, h);
    paint_.round(x, y, w, h, std::min(w, h) * 0.12f, color);
    paint_.text(firstLetters(name, 1), x, y, w, h, {h * 0.6f, PAGE, true, Align::Center});
}

void App::drawItemArt(const ItemDefinition& item, float x, float y, float size, float turn) {
    const std::string key = item.imageKey();
    if (std::fabs(turn) > 1.0f && assets_.hasSprite(key)) paint_.standing(key, x, y, size, size, turn);
    else {
        if (item.isAdded) paint_.rect(x, y, size, size, MINT_PALE); // pictures of mods may be see-through
        drawArt(key, item.name, itemColor(item), x, y, size, size);
    }
}

void App::drawItemBubble(float x, float y, float w, const ItemDefinition& item, const ItemDisplay& display, bool isDisguised, float turn) {
    const float s = w / 300, left = x + 90 * s, top = y + 40 * s, art = 80 * s;
    const uint32_t color = itemColor(item);
    drawBubbleFrame(x, y, w, item.name, color);
    drawItemArt(item, x + 5 * s, y + 5 * s, art, turn);
    if (isDisguised) paint_.sprite("items/fake", x + 5 * s, y + 5 * s, art, art, 0.5f);

    const bool hasPrice = item.price > 0, hasCost = !hasPrice && item.cost > 0;
    const ItemSummary words = summarizeItem(item, i18n_, display);
    const float room = hasPrice ? 155 : hasCost ? 150 : 200;
    if (!item.element.empty()) drawArt("elements/" + item.element, i18n_.elementName(item.element), color, left + 3 * s, top + 3 * s, 20 * s, 20 * s);
    paint_.text(words.primary, left + 28 * s, top + 2 * s, (hasPrice || hasCost ? 125 : 170) * s, 23 * s, {23 * s, color, true});
    paint_.text(words.secondary, left + 5 * s, top + 26 * s, room * s, 18 * s, {17 * s, color});
    if (!words.markup.empty()) paint_.paragraph(words.markup, left + 5 * s, top, room * s, 45 * s, {17 * s, color}, 1.25f, true);
    if (hasPrice) {
        paint_.framed(left + 159 * s, top + 1 * s, 44 * s, 44 * s, 22 * s, YELLOW_PALE, KHAKI, 1);
        paint_.text(fillField(i18n_.game("priceCP"), "price", std::to_string(item.price)), left + 161 * s, top + 1 * s, 40 * s, 44 * s, {20 * s, TEXT, false, Align::Center});
    } else if (hasCost) {
        paint_.round(left + 153 * s, top + 2 * s, 50 * s, 42 * s, 5 * s, PERIWINKLE);
        paint_.text(i18n_.game("cost"), left + 155 * s, top + 5 * s, 46 * s, 18 * s, {16 * s, LAVENDER, false, Align::Center});
        paint_.text(fillField(i18n_.game("costMP"), "mp", std::to_string(item.cost)), left + 155 * s, top + 23 * s, 46 * s, 18 * s, {16 * s, LAVENDER, false, Align::Center});
    }
}

static constexpr float PORTRAIT_W = 142, PORTRAIT_H = 138, PORTRAIT_RASTER = 1.6f;

void App::drawItemPortrait(float s, const ItemDefinition& item, bool isDisguised) {
    const uint32_t color = itemColor(item);
    auto plate = [&](float x, float y, float w, float h) {
        paint_.rect(x * s, y * s, w * s, h * s, MINT_PALE);
    };
    paint_.round(0, 0, PORTRAIT_W * s, PORTRAIT_H * s, 10, PAGE);
    plate(4, 4, 134, 22);
    paint_.text(item.name, 9 * s, 4 * s, 124 * s, 22 * s, {17 * s, color, true, Align::Center});
    drawItemArt(item, 4 * s, 29 * s, 62 * s);
    if (isDisguised) paint_.sprite("items/fake", 4 * s, 29 * s, 62 * s, 62 * s, 0.5f);

    const ItemSummary words = summarizeItem(item, i18n_);
    const std::string kind = i18n_.reference(item.shownCategory());
    plate(69, 29, 69, 62);
    const bool hasElement = !item.element.empty(), isShort = item.price > 0 || item.cost > 0;
    const float middle = isShort ? 31 : 29, height = isShort ? 23 : 62;
    if (hasElement) drawArt("elements/" + item.element, i18n_.elementName(item.element), color, 72 * s, (middle + height / 2 - 8) * s, 16 * s, 16 * s);
    const float left = hasElement ? 90 : 72;
    paint_.text(words.primary.empty() ? kind : words.primary, left * s, middle * s, (135 - left) * s, height * s, {(words.primary.empty() ? 13 : 18) * s, color, true, Align::Center});
    if (item.price > 0) {
        paint_.framed(87 * s, 55 * s, 34 * s, 34 * s, 17 * s, YELLOW_PALE, KHAKI, 2);
        paint_.text(fillField(i18n_.game("priceCP"), "price", std::to_string(item.price)), 89 * s, 55 * s, 30 * s, 34 * s, {16 * s, TEXT, false, Align::Center});
    } else if (item.cost > 0) {
        paint_.round(76 * s, 56 * s, 55 * s, 32 * s, 6, PERIWINKLE);
        paint_.text(i18n_.game("cost"), 78 * s, 57 * s, 51 * s, 14 * s, {12 * s, LAVENDER, false, Align::Center});
        paint_.text(fillField(i18n_.game("costMP"), "mp", std::to_string(item.cost)), 78 * s, 71 * s, 51 * s, 16 * s, {14 * s, LAVENDER, true, Align::Center});
    }
    plate(4, 94, 134, 40);
    const std::string& about = !words.markup.empty() ? words.markup : !words.secondary.empty() ? words.secondary : kind;
    paint_.paragraph(about, 9 * s, 95 * s, 124 * s, 38 * s, {14 * s, color, false, Align::Center}, 1.2f, true);
}

void App::prepareCard(const ItemDefinition& item, bool isDisguised) {
    constexpr int panel = StereoRenderer::PANELS - 1;
    const std::string shown = config_.language + "|" + item.imageKey() + "|" + item.name + (isDisguised ? "|dream" : "")
        + (assets_.hasSprite(item.imageKey()) ? "|art" : "") + (item.element.empty() || assets_.hasSprite("elements/" + item.element) ? "" : "|plain");
    if (panelShows_[panel] == shown || !gfx_.beginPanel(panel, PAGE)) return;
    paint_.setDepth(0.0f);
    paint_.setAlpha(1.0f);
    drawItemPortrait(PORTRAIT_RASTER, item, isDisguised);
    gfx_.endPanel();
    panelShows_[panel] = shown;
}

void App::drawCardPanel(float x, float y, float scale, float turn, float tilt) {
    paint_.panel(StereoRenderer::PANELS - 1, PORTRAIT_W * PORTRAIT_RASTER, PORTRAIT_H * PORTRAIT_RASTER, x, y, scale / PORTRAIT_RASTER, turn, tilt);
}

void App::drawCurseBubble(float x, float y, float w, const std::string& curse) {
    const float s = w / 300;
    drawBubbleFrame(x, y, w, i18n_.curseName(curse), curseColor(curse));
    drawArt("curses/medium/" + curse, i18n_.curseName(curse), curseColor(curse), x + 15 * s, y + 15 * s, 60 * s, 60 * s);
    paint_.paragraph(i18n_.curseDesc(curse), x + 95 * s, y + 40 * s, 196 * s, 45 * s, {17 * s, curseColor(curse)}, 1.25f, true);
}

void App::drawGuardianBubble(float x, float y, float w, const std::string& guardian) {
    const float s = w / 300;
    drawBubbleFrame(x, y, w, i18n_.guardianName(guardian), guardianColor(guardian));
    drawArt("guardians/medium/" + guardian, i18n_.guardianName(guardian), guardianColor(guardian), x + 5 * s, y + 12 * s, 80 * s, 65 * s);
    paint_.paragraph(i18n_.guardianDesc(guardian), x + 95 * s, y + 40 * s, 196 * s, 45 * s, {17 * s, guardianColor(guardian)}, 1.25f, true);
}

void App::drawPanel(float x, float y, float w, float h, const PanelLook& look) {
    if (look.isFramed) paint_.framed(x, y, w, h, h / 4, look.bgColor, look.fgColor, 2);
    else paint_.round(x, y, w, h, h / 4, look.bgColor);
    if (!look.element.empty()) drawArt("elements/" + look.element, i18n_.elementName(look.element), look.fgColor, x + 5, y + (h - 12) / 2, 12, 12);
    paint_.text(look.text, x + 5, y, w - 10, h, {h * 0.72f, look.fgColor, true, Align::Center});
}

void App::drawAlert() {
    if (statusBanner_.empty()) return;
    const bool isDark = (page_ == Page::Room || page_ == Page::Replay) && battle_ && battle_->isDark();
    paint_.setDepth(0.9f);
    const uint32_t ground = isDark ? INK : RED, ink = isDark ? NEUTRAL : ROSE_WHISPER;
    const size_t end = statusBanner_.find('\n');
    if (end == std::string::npos) {
        paint_.round(20, 100, 360, 30, 8, ground);
        paint_.text(statusBanner_, 30, 100, 340, 30, {18, ink, true, Align::Center});
        return;
    }
    paint_.round(20, 90, 360, 50, 8, ground);
    paint_.text(statusBanner_.substr(0, end), 30, 93, 340, 24, {18, ink, true, Align::Center});
    paint_.text(statusBanner_.substr(end + 1), 30, 115, 340, 20, {14, ink, false, Align::Center});
}

void App::drawSheet(Sheet sheet) {
    paint_.rect(0, 0, 320, 240, DIM);
    auto close = [&]() { sheet_ = Sheet::None; };
    float x = 30, y = 40, w = 260, h = 160;
    switch (sheet) {
        case Sheet::None: return;

        case Sheet::Trainees: {
            const Rules rules = Rules::defaults();
            x = 40, y = 34, w = 240, h = 172;
            paint_.framed(x, y, w, h, 12, LAVENDER, BRAND_BLUE, 2);
            paint_.text(i18n_.training("players"), x + 10, y + 6, w - 20, 24, {20, BRAND_BLUE, true, Align::Center});
            for (int count = rules.minPlayers; count <= rules.maxPlayers; ++count) {
                const int place = count - rules.minPlayers;
                const float left = x + 15 + (place % 3) * 72, top = y + 38 + (place / 3) * 43;
                const bool isOn = count == trainingPlayers_;
                paint_.framed(left, top, 66, 37, 9, isOn ? BRAND_BLUE : LAVENDER, BRAND_BLUE, 2);
                paint_.text(std::to_string(count), left, top, 66, 37, {22, isOn ? LAVENDER : BRAND_BLUE, true, Align::Center});
                if (press(left, top, 66, 37, 9)) {
                    audio_.play("click");
                    trainingPlayers_ = count;
                    close();
                }
            }
            break;
        }
        case Sheet::Tiebreak: {
            const std::vector<int> values = roomRules().tiebreakValues;
            x = 40, y = 34, w = 240, h = 172;
            paint_.framed(x, y, w, h, 12, BRAND, MINT, 2);
            paint_.text(i18n_.privateRoom("tiebreak"), x + 10, y + 7, w - 20, 24, {20, MINT, true, Align::Center});
            for (int i = 0; i <= static_cast<int>(values.size()); ++i) {
                const float left = x + 14 + (i % 2) * 110, top = y + 42 + (i / 2) * 41;
                const std::optional<int> gf = i == 0 ? std::nullopt : std::optional<int>(values[i - 1]);
                drawGf(left, top, 102, 30, 18, gf);
                if (press(left, top, 102, 30, 15)) {
                    audio_.play("click");
                    selectTiebreak(gf);
                    close();
                }
            }
            break;
        }
        case Sheet::Language: {
            x = 20, y = 14, w = 280, h = 212;
            paint_.round(x, y, w, h, 14, MINT);
            const auto& languages = allLanguages();
            for (size_t i = 0; i < languages.size(); ++i) {
                const float left = x + 10 + (i % 2) * 133, top = y + 10 + (i / 2) * 39;
                if (drawPlateButton(left, top, 127, 34, i18n_.langName(languages[i].key), 16, BRAND, MINT, languages[i].key == config_.language)) {
                    audio_.play("click");
                    config_.language = languages[i].key;
                    config_.save();
                    loadLanguage(config_.language);
                    close();
                }
            }
            break;
        }
        case Sheet::Viewer: {
            if (!replay_) return close();
            const auto& players = replay_->recording().players;
            const int count = static_cast<int>(players.size()) + 1, columns = count > 6 ? 2 : 1, rows = (count + columns - 1) / columns;
            const float step = std::min(32.0f, 172.0f / rows);
            w = columns == 2 ? 280 : 200, h = 38 + rows * step;
            x = 160 - w / 2, y = 120 - h / 2;
            paint_.framed(x, y, w, h, 12, BRAND, MINT, 2);
            paint_.text(i18n_.text("mod:replays", "whoseHand"), x + 10, y + 5, w - 20, 24, {18, MINT, true, Align::Center});
            for (int i = 0; i < count; ++i) {
                const float width = (w - 14) / columns - 6, left = x + 10 + (i % columns) * (width + 6), top = y + 33 + (i / columns) * step;
                const int id = i == 0 ? 0 : players[i - 1].id;
                const bool isOn = id == replay_->viewer();
                paint_.framed(left, top, width, step - 4, 7, isOn ? YELLOW_PALE : MINT, isOn ? ORANGE : BRAND, isOn ? 2 : 1);
                paint_.text(i == 0 ? i18n_.text("mod:replays", "noHand") : players[i - 1].name, left + 8, top, width - 16, step - 4, {16, i == 0 ? SLATE : TEXT, true, Align::Center});
                if (press(left, top, width, step - 4, 7)) {
                    audio_.play("click");
                    replay_->watchAs(id);
                    battle_ = replay_->battle();
                    close();
                }
            }
            break;
        }
        case Sheet::Controls: {
            x = 20, y = 30, w = 280, h = 174;
            paint_.framed(x, y, w, h, 14, MINT, BRAND, 2);
            drawControlsSheet(x, y, w);
            break;
        }
        case Sheet::Abandon:
        case Sheet::DeleteAccount: {
            const bool isAccount = sheet == Sheet::DeleteAccount;
            x = 40, y = 60, w = 240, h = 120;
            paint_.round(x, y, w, h, 14, ROSE_WHISPER);
            if (isAccount) paint_.text(i18n_.settings("deleteAccount"), x + 10, y + 10, w - 20, 34, {24, RED, true, Align::Center});
            const std::string label = isAccount ? i18n_.settings("delete") : i18n_.game("abandon");
            if (drawPlateButton(x + 12, y + (isAccount ? 52 : 34), w - 24, 52, label, 26, RED, ROSE_WHISPER)) {
                audio_.play("click");
                close();
                if (isAccount) {
                    isBusy_ = true;
                    net_.stopAllWatches(); // they would sign in again
                    net_.deleteAccountAsync();
                } else {
                    leaveRoom();
                }
                return;
            }
            break;
        }
    }
    if (input_.touchDown && !input_.tapped(x, y, w, h)) {
        audio_.play("click");
        close();
    }
}

} // namespace gf
