#include "app.hpp"
#include <algorithm>
#include <cmath>
#include "theme.hpp"

// The Bible: an index beside the pictures of one page below, and the chosen card above.
namespace gf {

using namespace theme;

static constexpr int PAGE_ELEMENTS = 0, PAGE_CURSES = 1, FIRST_CATEGORY = 2, PAGE_COUNT = 10;
static constexpr float TILES_LEFT = 94, TILES_TOP = 27, TILE = 42, TILE_STEP = 44, TILES_HEIGHT = 213;
static constexpr int TILES_PER_ROW = 5;
static constexpr float GUARDIAN_TILE = 35; // a guardian and its attacks fill a row of six

/** Texts name elements as {{fire}}; they get the colour of the element. */
std::string App::bibleNote(const std::string& key) const {
    std::string text = i18n_.has("reference", key) ? i18n_.reference(key) : i18n_.elementDesc(key);
    static const std::pair<const char*, const char*> colors[] = {
        {"fire", "ff6666"}, {"water", "6666ff"}, {"wood", "ff9900"}, {"stone", "6688aa"}, {"light", "c5c500"}, {"darkness", "aa55cc"}};
    for (const auto& [element, color] : colors) text = fillField(text, element, std::string("[#") + color + "]" + i18n_.elementName(element) + "[/]");
    return text;
}

/** Whether a new row starts after this card, and whether it stands apart. */
static int breakAfter(const ItemDefinition& item) {
    const std::string& category = item.category;
    if (category == "trade") return item.ability == "sacrifice" ? 2 : 0;
    if (category == "weapons") return item.ability == "atkBy2xMP" || item.ability == "danger" ? 2 : 0;
    if (category == "armor") return item.defense == 30 || item.guardian == "venus" ? 2 : 0;
    if (category == "sundries") return item.abilityValue == 20 ? 1 : item.ability == "removeAllCurses" || item.ability == "causePhenomenon" ? 2 : 0;
    if (category == "miracles") return item.attack == 25 || item.curse == "darkcloud" || item.attack == 30 ? 2 : 0;
    if (category == "devils") return item.abilityValue == 30 ? 2 : 0;
    if (category == "phenomena") return item.element == "darkness" ? 1 : 0;
    return 0;
}

std::vector<App::BibleTile> App::bibleTiles() const {
    std::vector<BibleTile> tiles;
    if (bibleCatIdx_ < FIRST_CATEGORY) return tiles;
    const std::string& category = allCategories()[bibleCatIdx_ - FIRST_CATEGORY];
    float y = 0;
    int column = 0;
    auto nextRow = [&](float gap) {
        if (column > 0) y += TILE_STEP;
        y += gap;
        column = 0;
    };
    if (category == "guardians") {
        // One row per guardian, whose picture comes first.
        for (const auto& guardian : allGuardians()) {
            tiles.push_back({nullptr, 0, y});
            column = 1;
            for (const auto& item : catalog_.models()) {
                if (item.shownCategory() == category && item.guardian == guardian) tiles.push_back({&item, column++ * (GUARDIAN_TILE + 2), y});
            }
            y += GUARDIAN_TILE + 6;
        }
        return tiles;
    }
    for (const auto& item : catalog_.models()) {
        if (item.shownCategory() != category) continue;
        if (column >= TILES_PER_ROW) nextRow(0);
        tiles.push_back({&item, column++ * TILE_STEP, y});
        if (const int gap = breakAfter(item)) nextRow(gap == 2 ? 8 : 0);
    }
    return tiles;
}

std::string App::bibleRate(const ItemDefinition& item) const {
    auto percent = [&](float rate) {
        char text[16];
        snprintf(text, sizeof text, "%g", std::round(rate * 10) / 10);
        return fillField(i18n_.reference("ratePercent"), "rate", text);
    };
    float total = 0;
    if (item.category == "devils") {
        for (const auto& other : catalog_.models()) total += other.appearanceRate;
        return total > 0 ? i18n_.reference("appearanceRate") + ": " + percent(item.appearanceRate / total * Rules::defaults().devilPercent) : "";
    }
    if (item.category == "guardians" && item.guardianAttackRate > 0) {
        for (const auto& other : catalog_.models()) if (other.category == "guardians" && other.guardian == item.guardian) total += other.guardianAttackRate;
        return i18n_.reference("guardianAttackRate") + ": " + percent(item.guardianAttackRate / total * 100);
    }
    if (item.giftRate <= 0) return "";
    return i18n_.reference("giftRate") + ": " + std::to_string(item.giftRate) + "/" + std::to_string(catalog_.totalGiftRate());
}

void App::selectBiblePage(int page) {
    audio_.play("click");
    bibleCatIdx_ = (page + PAGE_COUNT) % PAGE_COUNT;
    bibleSelectedIdx_ = 0;
    bibleScroll_ = 0.0f;
}

void App::updateBible() {
    if (input_.pressed(KEY_B) || input_.pressed(KEY_Y)) {
        audio_.play("click");
        bibleOpen_ = false;
        return;
    }
    if (input_.pressed(KEY_L)) selectBiblePage(bibleCatIdx_ - 1);
    if (input_.pressed(KEY_R)) selectBiblePage(bibleCatIdx_ + 1);

    // The Circle Pad turns the card on the top screen, which swings back.
    const float pace = 1 - std::exp(-frameMs_ / 70);
    auto tilt = [](int pad) { return std::abs(pad) < 20 ? 0.0f : std::clamp(pad / 150.0f, -1.0f, 1.0f); };
    bibleTurn_ += (tilt(input_.circle.dx) * 75 - bibleTurn_) * pace;
    bibleTilt_ += (tilt(input_.circle.dy) * -50 - bibleTilt_) * pace;

    const auto tiles = bibleTiles();
    if (tiles.empty()) return;
    const int count = static_cast<int>(tiles.size());
    int next = bibleSelectedIdx_;
    if (input_.pressed(KEY_DLEFT)) --next;
    if (input_.pressed(KEY_DRIGHT)) ++next;
    if (input_.pressed(KEY_DUP) || input_.pressed(KEY_DDOWN)) {
        // The nearest card of the row above or below.
        const int step = input_.pressed(KEY_DUP) ? -1 : 1;
        const BibleTile& from = tiles[bibleSelectedIdx_];
        int best = -1;
        for (int i = bibleSelectedIdx_ + step; i >= 0 && i < count; i += step) {
            if (tiles[i].y == from.y) continue;
            if (best >= 0 && tiles[i].y != tiles[best].y) break;
            if (best < 0 || std::fabs(tiles[i].x - from.x) < std::fabs(tiles[best].x - from.x)) best = i;
        }
        if (best >= 0) next = best;
    }
    next = std::clamp(next, 0, count - 1);
    if (next != bibleSelectedIdx_) {
        bibleSelectedIdx_ = next;
        bibleScroll_ = std::clamp(bibleScroll_, tiles[next].y + TILE_STEP - TILES_HEIGHT + 4, tiles[next].y);
    }
    if (input_.touchX >= TILES_LEFT) bibleScroll_ -= input_.dragDy;
    // Room for the frame around the last row
    bibleScroll_ = std::clamp(bibleScroll_, 0.0f, std::max(0.0f, tiles.back().y + TILE_STEP + 4 - TILES_HEIGHT));
}

void App::prepareBible() {
    if (bibleCatIdx_ < FIRST_CATEGORY || allCategories()[bibleCatIdx_ - FIRST_CATEGORY] == "guardians") return;
    const auto tiles = bibleTiles();
    if (tiles.empty()) return;
    prepareCard(*tiles[std::clamp(bibleSelectedIdx_, 0, static_cast<int>(tiles.size()) - 1)].item, false);
}

void App::renderTopBible() {
    paint_.rect(-8, 0, 416, 240, CHAT_GREEN);
    auto note = [&](const std::string& markup, float x, float y, float w, float h, float size) {
        paint_.framed(x, y, w, h, 5, NOTE_GREEN, BRAND, 1);
        paint_.paragraph(markup, x + 8, y + 2, w - 16, h - 4, {size, TEXT}, 1.15f, true);
    };

    if (bibleCatIdx_ == PAGE_ELEMENTS) {
        drawTitleBar(i18n_.reference("elements"));
        paint_.setDepth(0.2f);
        static const char* const elements[] = {"", "fire", "water", "wood", "stone", "light", "darkness"};
        float y = 28;
        for (int i = 0; i < 7; ++i) {
            const float h = i == 6 ? 38 : 28;
            paint_.framed(10, y, 380, h, 5, NOTE_GREEN, BRAND, 1, i == 0 ? 3 : i == 6 ? 12 : 0);
            if (*elements[i]) paint_.sprite(std::string("elements/") + elements[i], 17, y + 6, 16, 16);
            paint_.paragraph(bibleNote(elements[i]), 42, y + 2, 342, h - 4, {12, TEXT}, 1.2f, true);
            y += h - 1;
        }
        return;
    }
    if (bibleCatIdx_ == PAGE_CURSES) {
        drawTitleBar(i18n_.reference("curses"));
        paint_.setDepth(0.2f);
        const auto& curses = allCurses();
        for (size_t i = 0; i < curses.size(); ++i) drawCurseBubble(16 + (i / 4) * 188, 26 + (i % 4) * 53, 172, curses[i]);
        return;
    }

    const std::string& category = allCategories()[bibleCatIdx_ - FIRST_CATEGORY];
    drawTitleBar(i18n_.reference(category));
    const auto tiles = bibleTiles();
    if (tiles.empty()) return;
    const int selected = std::clamp(bibleSelectedIdx_, 0, static_cast<int>(tiles.size()) - 1);
    const ItemDefinition* item = tiles[selected].item;

    if (category == "guardians") {
        const int row = static_cast<int>(std::count_if(tiles.begin(), tiles.begin() + selected + 1, [](const BibleTile& tile) { return !tile.item; })) - 1;
        const std::string& guardian = allGuardians()[row];
        paint_.setDepth(-0.4f);
        paint_.standing("guardians/large/" + guardian, 6, 28, 152, 152, std::sin(timeSec_ * 1.5f) * 8.0f + bibleTurn_ * 0.8f);
        paint_.setDepth(0.3f);
        drawGuardianBubble(164, 28, 226, guardian);
        if (item) {
            drawItemBubble(164, 104, 226, *item);
            const std::string rate = bibleRate(*item);
            if (!rate.empty()) note(rate, 164, 178, 226, 20, 12);
        }
        paint_.setDepth(0.1f);
        note(bibleNote("guardianAttackNote") + "<br>" + bibleNote("guardiansNote"), 10, 202, 380, 34, 12);
        return;
    }

    paint_.setDepth(0.5f);
    drawCardPanel(118, 92, 0.96f, std::sin(timeSec_ * 1.5f) * 7 + bibleTurn_, bibleTilt_);
    paint_.setDepth(0.2f);
    const std::string rate = bibleRate(*item);
    if (!rate.empty()) note(rate, 214, 78, 176, 28, 14);
    static const std::unordered_map<std::string, std::vector<const char*>> notes = {
        {"trade", {"discardNote", "sacrificeNote"}}, {"armor", {"bounceNote"}}, {"miracles", {"miraclesNote", "usedMiraclesNote"}}, {"devils", {"devilsNote"}}};
    auto found = notes.find(category);
    if (found == notes.end()) return;
    float y = 236 - 36.0f * found->second.size();
    for (const char* key : found->second) {
        note(bibleNote(key), 10, y, 380, 32, 12);
        y += 36;
    }
}

void App::renderBottomBible() {
    paint_.rect(0, 0, 320, 240, CHAT_GREEN);

    if (bibleCatIdx_ < FIRST_CATEGORY) {
        std::vector<const char*> notes = {"elementsNote", "lightNote"};
        if (bibleCatIdx_ == PAGE_CURSES) notes = {"diseasesNote", "diseaseUpgradeNote", "fogNote"};
        float y = 30;
        for (const char* key : notes) {
            paint_.framed(TILES_LEFT, y, 220, 56, 5, NOTE_GREEN, BRAND, 1);
            paint_.paragraph(bibleNote(key), TILES_LEFT + 8, y + 3, 204, 50, {13, TEXT}, 1.2f, true);
            y += 62;
        }
    } else {
        const auto tiles = bibleTiles();
        int row = -1;
        const float size = tiles[0].item ? TILE : GUARDIAN_TILE;
        for (int i = 0; i < static_cast<int>(tiles.size()); ++i) {
            const auto& [item, left, top] = tiles[i];
            if (!item) ++row;
            const float x = TILES_LEFT + left, y = TILES_TOP + top - bibleScroll_;
            if (y < -size || y > 240) continue;
            if (i == bibleSelectedIdx_) paint_.rect(x - 2, y - 2, size + 4, size + 4, HOT_PINK);
            if (item) paint_.sprite(item->imageKey(), x, y, size, size);
            else {
                paint_.rect(x, y, size, size, NOTE_GREEN);
                paint_.sprite("guardians/medium/" + allGuardians()[row], x, y + size * 0.1f, size, size * 0.8f);
            }
            if (input_.touchY > 24 && taps(x, y, size, size)) {
                audio_.play("click");
                bibleSelectedIdx_ = i;
            }
        }
    }

    // The index
    paint_.rect(0, 0, 6, 240, BRAND);
    paint_.rect(314, 0, 6, 240, BRAND);
    static const char* const names[] = {"elements", "curses"};
    for (int i = 0; i < PAGE_COUNT; ++i) {
        const float y = 25 + i * 21.0f + (i >= FIRST_CATEGORY ? 3 : 0);
        const std::string label = i18n_.reference(i < FIRST_CATEGORY ? names[i] : allCategories()[i - FIRST_CATEGORY]);
        paint_.plate(8, y, 82, 19, 4, i == bibleCatIdx_ ? BLUE_LIGHT : BLUE, LAVENDER, 1);
        paint_.text(label, 13, y, 72, 19, {12, LAVENDER, true, Align::Center});
        if (press(8, y, 82, 19, 4)) selectBiblePage(i);
    }
    drawNavigation(true);
    paint_.text(i18n_.reference("reference"), 60, 0, 200, 22, {14, MINT, true, Align::Center});
}

} // namespace gf
