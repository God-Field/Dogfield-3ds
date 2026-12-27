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

class Assets {
public:
    bool init();
    void shutdown();

    bool hasSprite(const std::string& key) const;
    C2D_Image getSprite(const std::string& key) const;
    const SpriteEntry* getEntry(const std::string& key) const;
    C2D_Font font() const { return font_; }

    // Text helpers
    void measureText(const std::string& text, float scale, float& outW, float& outH) const;
    void drawText(const std::string& text, float x, float y, float z, float scale, uint32_t color, uint32_t flags = 0) const;
    void drawTextShadow(const std::string& text, float x, float y, float z, float scale, uint32_t color, uint32_t flags = 0) const;
    void drawTextFitted(const std::string& text, float x, float y, float z, float maxW, float baseScale, uint32_t color, bool centered = false) const;

private:
    std::unordered_map<std::string, C2D_SpriteSheet> sheets_;
    std::unordered_map<std::string, SpriteEntry> manifest_;
    C2D_Font font_ = nullptr;
    mutable C2D_TextBuf textBuf_ = nullptr;
};

} // namespace gf
