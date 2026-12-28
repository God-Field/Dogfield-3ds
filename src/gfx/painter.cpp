#include "painter.hpp"
#include <algorithm>
#include <cmath>
#include <cstdlib>

namespace gf {

float Painter::shift() const { return std::round(gfx_.parallaxX(depth_)); }

uint32_t Painter::fade(uint32_t color) const {
    if (alpha_ >= 1.0f) return color;
    return (color & 0xFFFFFF) | (static_cast<uint32_t>((color >> 24) * alpha_) << 24);
}

void Painter::rect(float x, float y, float w, float h, uint32_t color) const {
    if (w <= 0.0f || h <= 0.0f) return;
    C2D_DrawRectSolid(std::round(x) + shift(), std::round(y), 0.5f, std::round(w), std::round(h), fade(color));
}

void Painter::triangle(float x1, float y1, float x2, float y2, float x3, float y3, uint32_t color) const {
    const uint32_t faded = fade(color);
    C2D_DrawTriangle(x1 + shift(), y1, faded, x2 + shift(), y2, faded, x3 + shift(), y3, faded, 0.5f);
}

void Painter::round(float x, float y, float w, float h, float radius, uint32_t color, int corners) const {
    x = std::round(x) + shift();
    y = std::round(y);
    w = std::round(w);
    h = std::round(h);
    if (w <= 0.0f || h <= 0.0f) return;
    color = fade(color);
    // There are corners of every radius up to 20, and then of every fourth up to 36.
    float r = std::min({std::round(radius), std::floor(w / 2), std::floor(h / 2), 36.0f});
    if (r > 20.0f) r = std::floor(r / 4) * 4;
    if (r < 2.0f) {
        C2D_DrawRectSolid(x, y, 0.5f, w, h, color);
        return;
    }
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, color, 1.0f);
    const std::string prefix = "corner/" + std::to_string(static_cast<int>(r)) + "/";
    C2D_DrawRectSolid(x + r, y, 0.5f, w - 2 * r, r, color);
    C2D_DrawRectSolid(x, y + r, 0.5f, w, h - 2 * r, color);
    C2D_DrawRectSolid(x + r, y + h - r, 0.5f, w - 2 * r, r, color);
    for (int corner = 0; corner < 4; ++corner) {
        const float cx = (corner & 1) ? x + w - r : x, cy = (corner & 2) ? y + h - r : y;
        if (corners & (1 << corner)) C2D_DrawImageAt(assets_.getSprite(prefix + std::to_string(corner)), cx, cy, 0.5f, &tint);
        else C2D_DrawRectSolid(cx, cy, 0.5f, r, r, color);
    }
}

void Painter::framed(float x, float y, float w, float h, float radius, uint32_t fill, uint32_t border, float width, int corners) const {
    round(x, y, w, h, radius, border, corners);
    round(x + width, y + width, w - 2 * width, h - 2 * width, radius - width, fill, corners);
}

void Painter::plate(float x, float y, float w, float h, float radius, uint32_t fill, uint32_t line, float inset, float width) const {
    round(x, y, w, h, radius, fill);
    framed(x + inset, y + inset, w - 2 * inset, h - 2 * inset, radius - inset, fill, line, width);
}

void Painter::sprite(const std::string& key, float x, float y, float w, float h, float alpha) const {
    const C2D_Image image = assets_.getSprite(key);
    if (!image.tex || !image.subtex || !image.subtex->width || !image.subtex->height) return;
    C2D_ImageTint tint;
    C2D_AlphaImageTint(&tint, alpha * alpha_);
    C2D_DrawImageAt(image, std::round(x) + shift(), std::round(y), 0.5f, &tint, w / image.subtex->width, h / image.subtex->height);
}

void Painter::icon(const std::string& key, float x, float y, float size, uint32_t color) const {
    const C2D_Image image = assets_.getSprite(key);
    if (!image.tex || !image.subtex || !image.subtex->width) return;
    C2D_ImageTint tint;
    C2D_PlainImageTint(&tint, fade(color), 1.0f);
    const float scale = size / image.subtex->width;
    C2D_DrawImageAt(image, std::round(x) + shift(), std::round(y), 0.5f, &tint, scale, scale);
}

void Painter::standing(const std::string& key, float x, float y, float w, float h, float turn, float alpha) const {
    const uint32_t tint = 0xFFFFFF | (static_cast<uint32_t>(255 * alpha * alpha_) << 24);
    gfx_.draw3DImage(assets_.getSprite(key), x + w / 2, y + h / 2, depth_, w, h, turn, 0.0f, 0.0f, tint);
}

void Painter::panel(int panel, float w, float h, float x, float y, float scale, float turn, float tilt) const {
    const uint32_t tint = 0xFFFFFF | (static_cast<uint32_t>(255 * alpha_) << 24);
    gfx_.draw3DImage(gfx_.panelImage(panel, w, h), x, y, depth_, w * scale, h * scale, turn, tilt, 0.0f, tint);
}

void Painter::line(const std::string& text, float x, float y, const TextStyle& style, uint32_t color) const {
    if (style.halo) {
        static const int around[8][2] = {{-1, -1}, {0, -1}, {1, -1}, {-1, 0}, {1, 0}, {-1, 1}, {0, 1}, {1, 1}};
        for (const auto& [dx, dy] : around) assets_.drawLine(text, x + dx, y + dy, style.size, style.bold, fade(style.halo));
    }
    assets_.drawLine(text, x, y, style.size, style.bold, fade(color));
}

void Painter::text(const std::string& text, float x, float y, float w, float h, TextStyle style) const {
    if (text.empty()) return;
    float width = assets_.textWidth(text, style.size, style.bold);
    // The small raster has letters of another width, so one step may not be enough.
    for (int i = 0; i < 3 && width > w; ++i) {
        style.size *= w / width;
        width = assets_.textWidth(text, style.size, style.bold);
    }
    const float left = style.align == Align::Center ? x + (w - width) / 2 : style.align == Align::Right ? x + w - width : x;
    line(text, std::round(left) + shift(), std::round(y + h / 2), style, style.color);
}

namespace {
struct Word {
    std::string text;
    uint32_t color = 0;
    bool spaceBefore = false;
    bool lineBefore = false;
};

/** Words between spaces. Scripts without spaces may break after every character. */
std::vector<Word> splitWords(const std::string& markup, uint32_t color) {
    std::vector<Word> words;
    Word word;
    uint32_t current = color;
    word.color = current;
    bool space = false, newLine = false;
    auto flush = [&]() {
        if (word.text.empty()) return;
        word.spaceBefore = space;
        word.lineBefore = newLine;
        words.push_back(word);
        word.text.clear();
        space = newLine = false;
    };
    for (size_t i = 0; i < markup.size();) {
        if (markup.compare(i, 4, "<br>") == 0) {
            flush();
            newLine = true;
            i += 4;
        } else if (markup.compare(i, 2, "[#") == 0 && i + 9 <= markup.size() && markup[i + 8] == ']') {
            flush();
            const uint32_t c = std::strtoul(markup.substr(i + 2, 6).c_str(), nullptr, 16);
            word.color = current = 0xFF000000 | ((c & 0xFF) << 16) | (c & 0xFF00) | (c >> 16);
            i += 9;
        } else if (markup.compare(i, 3, "[/]") == 0) {
            flush();
            word.color = current = color;
            i += 3;
        } else if (markup[i] == ' ') {
            flush();
            space = true;
            ++i;
        } else {
            const uint8_t lead = markup[i];
            const size_t units = lead < 0x80 ? 1 : lead < 0xE0 ? 2 : lead < 0xF0 ? 3 : 4;
            const bool isWide = units >= 3 && lead >= 0xE3;
            if (isWide) flush();
            word.text += markup.substr(i, units);
            i += units;
            if (isWide) flush();
        }
    }
    flush();
    return words;
}
} // namespace

float Painter::paragraph(const std::string& markup, float x, float y, float w, float h, TextStyle style, float lineHeight, bool centered) const {
    const std::vector<Word> words = splitWords(markup, style.color);
    if (words.empty()) return 0.0f;
    struct Row { size_t first, last; float width; };
    std::vector<Row> rows;
    for (;;) {
        rows.clear();
        const float space = assets_.textWidth(" ", style.size, style.bold);
        float widest = 0.0f;
        for (size_t i = 0; i < words.size(); ++i) {
            const float width = assets_.textWidth(words[i].text, style.size, style.bold);
            const float gap = words[i].spaceBefore ? space : 0.0f;
            if (rows.empty() || words[i].lineBefore || rows.back().width + gap + width > w) rows.push_back({i, i, width});
            else {
                rows.back().last = i;
                rows.back().width += gap + width;
            }
            widest = std::max(widest, rows.back().width);
        }
        if ((rows.size() * style.size * lineHeight <= h && widest <= w) || style.size <= 6.0f) break;
        style.size -= 0.5f;
    }
    const float step = style.size * lineHeight, height = rows.size() * step, space = assets_.textWidth(" ", style.size, style.bold);
    float top = centered ? y + (h - height) / 2 : y;
    for (const Row& row : rows) {
        float left = style.align == Align::Center ? x + (w - row.width) / 2 : style.align == Align::Right ? x + w - row.width : x;
        left = std::round(left) + shift();
        for (size_t i = row.first; i <= row.last; ++i) {
            if (i > row.first && words[i].spaceBefore) left += space;
            line(words[i].text, left, std::round(top + step / 2), style, words[i].color);
            left += assets_.textWidth(words[i].text, style.size, style.bold);
        }
        top += step;
    }
    return height;
}

} // namespace gf
