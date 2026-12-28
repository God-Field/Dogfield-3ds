#pragma once

#include <string>
#include <unordered_map>
#include <3ds.h>
#include <citro2d.h>
#include "pictures.hpp"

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
    /** Text that Roboto cannot show comes from the font for this language, and else from the system font. */
    void setLanguage(const std::string& language);

    /** Those of mods come from the server, so they may be there only later. */
    bool hasSprite(const std::string& key) const { return getSprite(key).tex != nullptr; }
    C2D_Image getSprite(const std::string& key) const;
    Pictures& pictures() { return pictures_; }

    /** Width of one line in pixels, at a font size in pixels. */
    float textWidth(const std::string& text, float size, bool bold) const;
    /** Draws one line. `y` is the middle of its capital letters. */
    void drawLine(const std::string& text, float x, float y, float size, bool bold, uint32_t color) const;

private:
    mutable Pictures pictures_;
    std::unordered_map<std::string, C2D_SpriteSheet> sheets_;
    std::unordered_map<std::string, SpriteEntry> manifest_;
    FontFace roboto_[2][2]; // bold, large
    FontFace asian_[2][2];
    std::string asianName_;
    FontFace system_;
    C2D_TextBuf textBuf_ = nullptr;
    mutable std::unordered_map<std::string, float> widths_;  // of texts at size 1, by raster
    mutable std::unordered_map<std::string, bool> covered_;  // whether a font has every character, by font

    void loadFaces(FontFace (&faces)[2][2], const std::string& prefix);
    void freeFaces(FontFace (&faces)[2][2]);
    const FontFace& faceFor(const std::string& text, float size, bool bold) const;
    bool isCovered(const FontFace (&faces)[2][2], const std::string& text) const;
};

} // namespace gf
