#include "app.hpp"
#include <algorithm>
#include <map>
#include "theme.hpp"

namespace gf {

using namespace theme;

/** The original has no word for this. */
static std::string motionLabel(const std::string& language) {
    static const std::map<std::string, std::string> labels = {
        {"ja", "バトルの動き"}, {"es", "Movimiento en batalla"}, {"fr", "Mouvements de bataille"}, {"ko", "전투 움직임"}, {"pt", "Movimento na batalha"},
        {"ru", "Движение в битве"}, {"tr", "Savaş hareketi"}, {"zh-hans", "战斗动作"}, {"zh-hant", "戰鬥動作"},
    };
    const auto label = labels.find(language);
    return label == labels.end() ? "Battle motion" : label->second;
}

void App::updateSettings() {
    if (input_.pressed(KEY_Y)) return openBible();
    updateFocus(108, 42);
    if (!input_.pressed(KEY_B)) return;
    audio_.play("click");
    signedInOnce_ ? enterMenu() : goHome();
}

void App::renderTopSettings() {
    paint_.rect(-8, 0, 416, 240, CREAM);
    drawTitleBar(i18n_.settings("settings"));
    paint_.setDepth(0.2f);
    paint_.framed(130, 28, 140, 28, 6, CREAM, LEAF, 2);
    paint_.text(i18n_.app("title"), 136, 28, 128, 28, {17, LEAF, true, Align::Center});
    auto credit = [&](const std::string& name, float x, float y, float w, float size) {
        paint_.text(i18n_.settings(name), x, y, w, size + 3, {size * 0.8f, LEAF, false, Align::Center});
        paint_.text(i18n_.settings(name + "Credit"), x, y + size + 1, w, size + 4, {size, LEAF, true, Align::Center});
    };
    credit("design", 20, 62, 115, 15);
    credit("art", 142, 62, 115, 15);
    credit("soundMaterials", 264, 62, 118, 13);
    static const char* const languages[] = {"pt", "zhHans", "fr", "zhHant", "ko", "ru", "es", "tr"};
    for (int i = 0; i < 8; ++i) credit(std::string(languages[i]) + "Translation", 10 + (i % 2) * 195, 104 + (i / 2) * 33, 185, 11);
}

void App::renderBottomSettings() {
    paint_.rect(0, 0, 320, 240, CREAM);
    drawNavigation(true);
    drawFooter(false);

    auto control = [&](float x, float y, float w, const std::string& icon, const std::string& label, bool isOn = false) {
        paint_.framed(x, y, w, 28, 7, isOn ? BRAND : MINT, BRAND, 1);
        if (!icon.empty()) paint_.icon("icons/" + icon, x + 7, y + 4, 20, isOn ? MINT : BRAND);
        const float edge = icon.empty() ? 8 : 32;
        paint_.text(label, x + edge, y, w - (w > 200 ? 2 * edge : edge + 8), 28, {16, isOn ? MINT : BRAND, true, Align::Center});
        return press(x, y, w, 28, 7);
    };
    if (control(40, 28, 136, "language", i18n_.langName(config_.language))) {
        audio_.play("click");
        sheet_ = Sheet::Language;
    }
    const std::string depth = config_.depth3d > 1.1f ? "3D  x1.3" : config_.depth3d > 0.1f ? "3D  x1" : "3D  -";
    if (control(182, 28, 98, "", depth)) {
        audio_.play("click");
        config_.depth3d = config_.depth3d < 0.2f ? 1.0f : config_.depth3d < 1.1f ? 1.3f : 0.0f;
        gfx_.setDepthScale(config_.depth3d);
        config_.save();
    }

    if (control(40, 60, 240, "", controlsLabel())) {
        audio_.play("click");
        sheet_ = Sheet::Controls;
    }
    drawKey("pad", 48, 65, 18);

    // Filled while it is on, like the chosen server
    if (control(40, 92, 240, config_.battleMotion ? "selection" : "close", motionLabel(config_.language), config_.battleMotion)) {
        audio_.play("click");
        config_.battleMotion = !config_.battleMotion;
        config_.save();
    }

    drawServerChoice(40, 126, 240);
    paint_.framed(40, 154, 240, 24, 5, INPUT, OLIVE, 1);
    paint_.text(config_.dogfieldUrl, 47, 154, 226, 24, {12, BRAND});
    if (press(40, 154, 240, 24, 5)) {
        audio_.play("click");
        askServerUrl();
    }

    if (drawPlateButton(80, 185, 160, 28, i18n_.settings("deleteAccount"), 16, LEAF, CREAM)) {
        audio_.play("click");
        sheet_ = Sheet::DeleteAccount;
    }
}

} // namespace gf
