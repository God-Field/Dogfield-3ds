#pragma once

#include <string>
#include <vector>
#include "assets.hpp"
#include "stereo_renderer.hpp"

namespace gf {

enum class Align { Left, Center, Right };

struct TextStyle {
    float size = 12.0f;
    uint32_t color = 0xFF4F4F4F;
    bool bold = false;
    Align align = Align::Left;
    uint32_t halo = 0; // an outline of one pixel in this colour
};

/** Draws the parts of the interface, on whole pixels and at the current depth. Later parts cover earlier ones. */
class Painter {
public:
    Painter(const Assets& assets, StereoRenderer& gfx) : assets_(assets), gfx_(gfx) {}

    /** Depth on the top screen, from far (-2) to near (+1). */
    void setDepth(float z) { depth_ = z; }
    float depth() const { return depth_; }
    /** Everything becomes this visible. */
    void setAlpha(float alpha) { alpha_ = alpha < 0.0f ? 0.0f : alpha > 1.0f ? 1.0f : alpha; }

    void rect(float x, float y, float w, float h, uint32_t color) const;
    void triangle(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t color) const;
    /** Corners: 1 top left, 2 top right, 4 bottom left, 8 bottom right. */
    void round(float x, float y, float w, float h, float radius, uint32_t color, int corners = 15) const;
    void framed(float x, float y, float w, float h, float radius, uint32_t fill, uint32_t border, float width = 1.0f, int corners = 15) const;
    /** A plate with a thin line inside its edge, like the buttons of the original. */
    void plate(float x, float y, float w, float h, float radius, uint32_t fill, uint32_t line, float inset = 2.0f, float width = 1.0f) const;

    void sprite(const std::string& key, float x, float y, float w, float h, float alpha = 1.0f) const;
    void icon(const std::string& key, float x, float y, float size, uint32_t color) const;
    /** A picture that stands in space on the top screen. */
    void standing(const std::string& key, float x, float y, float w, float h, float turn, float alpha = 1.0f) const;

    /** A panel that was drawn before, w x h large there, around a point of the top screen. Degrees turn it. */
    void panel(int panel, float w, float h, float x, float y, float scale, float turn, float tilt) const;

    /** One line in a box: in the middle of its height, and smaller when it would be too wide. */
    void text(const std::string& text, float x, float y, float w, float h, TextStyle style) const;
    /**
     * Several lines in a box, broken at <br> and between words, and smaller when there would be too many.
     * `[#rrggbb]` starts another colour and `[/]` ends it. Returns the height of the text.
     */
    float paragraph(const std::string& markup, float x, float y, float w, float h, TextStyle style, float lineHeight = 1.2f, bool centered = false) const;

    float width(const std::string& text, float size, bool bold) const { return assets_.textWidth(text, size, bold); }

private:
    const Assets& assets_;
    StereoRenderer& gfx_;
    float depth_ = 0.0f;
    float alpha_ = 1.0f;

    float shift() const;
    uint32_t fade(uint32_t color) const;
    void line(const std::string& text, float x, float y, const TextStyle& style, uint32_t color) const;
};

} // namespace gf
