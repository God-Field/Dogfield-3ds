#pragma once

#include <string>
#include <unordered_map>
#include <3ds.h>
#include <citro2d.h>

namespace gf {

struct SpriteEntry {
    std::string sheetName;
    size_t index = 0;
    int width = 0;
    int height = 0;
};

/** A font in one raster size. The original's Roboto exists in two, so that small letters stay sharp. */
struct FontFace {
    C2D_Font font = nullptr;
    float em = 24.0f;       // font size of the raster in pixels
    float cell = 30.0f;     // height of a line of the raster
    float baseline = 23.0f; // from the top of the line
};

class Assets {
public:
    bool init();
    void shutdown();
    /** Characters that Roboto does not have come from the system font for this language. */
    void setLanguage(const std::string& language);

    bool hasSprite(const std::string& key) const;
    C2D_Image getSprite(const std::string& key) const;

    /** Width of one line in pixels, at a font size in pixels. */
    float textWidth(const std::string& text, float size, bool bold) const;
    /** Draws one line. `y` is the middle of its capital letters. */
    void drawLine(const std::string& text, float x, float y, float size, bool bold, uint32_t color) const;

private:
    std::unordered_map<std::string, C2D_SpriteSheet> sheets_;
    std::unordered_map<std::string, SpriteEntry> manifest_;
    FontFace roboto_[2][2]; // bold, large
    FontFace system_;
    CFG_Region systemRegion_ = CFG_REGION_USA;
    CFG_Region ownRegion_ = CFG_REGION_USA;
    C2D_TextBuf textBuf_ = nullptr;
    mutable std::unordered_map<std::string, float> widths_;  // of texts at size 1, by raster
    mutable std::unordered_map<std::string, bool> covered_;  // whether Roboto has every character

    const FontFace& faceFor(const std::string& text, float size, bool bold) const;
    bool isCovered(const std::string& text) const;
};

} // namespace gf
