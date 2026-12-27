#include "app.hpp"
#include <algorithm>
#include "theme.hpp"

namespace gf {

using namespace theme;

void App::updateSettings() {
    if (!input_.pressed(KEY_B)) return;
    audio_.play("click");
    page_ = signedInOnce_ ? Page::Menu : Page::Home;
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

    auto control = [&](float y, const std::string& icon, const std::string& label) {
        paint_.framed(40, y, 240, 30, 7, MINT, BRAND, 1);
        if (!icon.empty()) paint_.icon("icons/" + icon, 47, y + 5, 20, BRAND);
        paint_.text(label, 72, y, 176, 30, {16, BRAND, true, Align::Center});
        return press(40, y, 240, 30, 7);
    };
    if (control(30, "language", i18n_.langName(config_.language))) {
        audio_.play("click");
        sheet_ = Sheet::Language;
    }
    const std::string depth = config_.depth3d > 1.1f ? "3D  x1.3" : config_.depth3d > 0.1f ? "3D  x1" : "3D  -";
    if (control(66, "", depth)) {
        audio_.play("click");
        config_.depth3d = config_.depth3d < 0.2f ? 1.0f : config_.depth3d < 1.1f ? 1.3f : 0.0f;
        gfx_.setDepthScale(config_.depth3d);
        config_.save();
    }

    drawServerChoice(40, 106, 240);
    paint_.framed(40, 136, 240, 24, 5, INPUT, OLIVE, 1);
    paint_.text(config_.dogfieldUrl, 47, 136, 226, 24, {12, BRAND});
    if (press(40, 136, 240, 24, 5)) {
        audio_.play("click");
        askServerUrl();
    }

    if (drawPlateButton(80, 174, 160, 32, i18n_.settings("deleteAccount"), 16, LEAF, CREAM)) {
        audio_.play("click");
        sheet_ = Sheet::DeleteAccount;
    }
}

} // namespace gf
