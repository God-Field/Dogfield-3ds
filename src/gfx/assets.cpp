#include "assets.hpp"
#include <fstream>
#include "json.hpp"

namespace gf {

bool Assets::init() {
    textBuf_ = C2D_TextBufNew(4096);

    u8 region = CFG_REGION_USA;
    CFGU_SecureInfoGetRegion(&region);
    CFG_Region cfgRegion = CFG_REGION_USA;
    switch (region) {
        case CFG_REGION_JPN: cfgRegion = CFG_REGION_JPN; break;
        case CFG_REGION_EUR: cfgRegion = CFG_REGION_EUR; break;
        case CFG_REGION_KOR: cfgRegion = CFG_REGION_KOR; break;
        case CFG_REGION_CHN: cfgRegion = CFG_REGION_CHN; break;
        case CFG_REGION_TWN: cfgRegion = CFG_REGION_TWN; break;
        default: cfgRegion = CFG_REGION_USA; break;
    }
    font_ = C2D_FontLoadSystem(cfgRegion);

    static const char* sheetNames[] = {"cards_0", "cards_1", "guardians", "ui", "screens"};
    for (const char* name : sheetNames) {
        std::string path = std::string("romfs:/gfx/") + name + ".t3x";
        C2D_SpriteSheet s = C2D_SpriteSheetLoad(path.c_str());
        if (s) sheets_[name] = s;
    }

    std::ifstream mf("romfs:/gfx/manifest.json");
    if (mf.is_open()) {
        try {
            nlohmann::json j;
            mf >> j;
            for (auto it = j.begin(); it != j.end(); ++it) {
                SpriteEntry se;
                se.sheetName = it.value().value("sheet", "");
                se.index = it.value().value("index", 0);
                se.width = it.value().value("w", 0);
                se.height = it.value().value("h", 0);
                manifest_[it.key()] = std::move(se);
            }
        } catch (...) {
            return false;
        }
    }
    return !sheets_.empty() && !manifest_.empty();
}

void Assets::shutdown() {
    for (auto& [k, s] : sheets_) {
        if (s) C2D_SpriteSheetFree(s);
    }
    sheets_.clear();
    manifest_.clear();
    if (font_) {
        C2D_FontFree(font_);
        font_ = nullptr;
    }
    if (textBuf_) {
        C2D_TextBufDelete(textBuf_);
        textBuf_ = nullptr;
    }
}

bool Assets::hasSprite(const std::string& key) const {
    return manifest_.find(key) != manifest_.end();
}

const SpriteEntry* Assets::getEntry(const std::string& key) const {
    auto it = manifest_.find(key);
    return it != manifest_.end() ? &it->second : nullptr;
}

C2D_Image Assets::getSprite(const std::string& key) const {
    auto it = manifest_.find(key);
    if (it == manifest_.end()) {
        C2D_Image empty{};
        return empty;
    }
    auto sit = sheets_.find(it->second.sheetName);
    if (sit == sheets_.end() || !sit->second) {
        C2D_Image empty{};
        return empty;
    }
    return C2D_SpriteSheetGetImage(sit->second, it->second.index);
}

void Assets::measureText(const std::string& text, float scale, float& outW, float& outH) const {
    outW = 0.0f;
    outH = 0.0f;
    if (!textBuf_ || text.empty()) return;
    C2D_TextBufClear(textBuf_);
    C2D_Text t;
    C2D_TextFontParse(&t, font_, textBuf_, text.c_str());
    C2D_TextGetDimensions(&t, scale, scale, &outW, &outH);
}

void Assets::drawText(const std::string& text, float x, float y, float z, float scale, uint32_t color, uint32_t flags) const {
    if (!textBuf_ || text.empty()) return;
    C2D_TextBufClear(textBuf_);
    C2D_Text t;
    C2D_TextFontParse(&t, font_, textBuf_, text.c_str());
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | flags, x, y, z, scale, scale, color);
}

void Assets::drawTextShadow(const std::string& text, float x, float y, float z, float scale, uint32_t color, uint32_t flags) const {
    if (!textBuf_ || text.empty()) return;
    C2D_TextBufClear(textBuf_);
    C2D_Text t;
    C2D_TextFontParse(&t, font_, textBuf_, text.c_str());
    C2D_TextOptimize(&t);
    C2D_DrawText(&t, C2D_WithColor | flags, x + 1.0f, y + 1.0f, z, scale, scale, C2D_Color32(0, 0, 0, 180));
    C2D_DrawText(&t, C2D_WithColor | flags, x, y, z, scale, scale, color);
}

void Assets::drawTextFitted(const std::string& text, float x, float y, float z, float maxW, float baseScale, uint32_t color, bool centered) const {
    if (!textBuf_ || text.empty()) return;
    C2D_TextBufClear(textBuf_);
    C2D_Text t;
    C2D_TextFontParse(&t, font_, textBuf_, text.c_str());
    C2D_TextOptimize(&t);
    float w = 0, h = 0;
    C2D_TextGetDimensions(&t, baseScale, baseScale, &w, &h);
    float s = (w > maxW && w > 0.0f) ? (baseScale * (maxW / w)) : baseScale;
    uint32_t flags = C2D_WithColor | (centered ? C2D_AlignCenter : 0);
    C2D_DrawText(&t, flags, x, y, z, s, s, color);
}

} // namespace gf
