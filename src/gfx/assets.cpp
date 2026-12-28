#include "assets.hpp"
#include "json.hpp"
#include "net/read_file.hpp"
#include <zlib.h>

namespace gf {

static FontFace makeFace(C2D_Font font, float em) {
    FontFace face;
    face.font = font;
    face.em = em;
    const TGLP_s* glyphs = C2D_FontGetInfo(font)->tglp;
    face.cell = glyphs->cellHeight;
    face.baseline = glyphs->baselinePos;
    return face;
}

// The fonts are mostly empty, so they are packed with gzip, which ends with the unpacked size.
static std::string unpack(const std::string& packed) {
    constexpr size_t kLargest = 4 * 1024 * 1024;
    if (packed.size() < 18) return {};
    size_t size = 0;
    for (size_t i = 1; i <= 4; ++i) size = size << 8 | static_cast<u8>(packed[packed.size() - i]);
    if (size == 0 || size > kLargest) return {};

    std::string data(size, '\0');
    z_stream stream{};
    if (inflateInit2(&stream, 16 + MAX_WBITS) != Z_OK) return {};
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(packed.data()));
    stream.avail_in = packed.size();
    stream.next_out = reinterpret_cast<Bytef*>(data.data());
    stream.avail_out = data.size();
    const int result = inflate(&stream, Z_FINISH);
    const bool whole = result == Z_STREAM_END && stream.total_out == size;
    inflateEnd(&stream);
    return whole ? data : std::string();
}

void Assets::loadFaces(FontFace (&faces)[2][2], const std::string& prefix) {
    for (int bold = 0; bold < 2; ++bold) {
        for (int large = 0; large < 2; ++large) {
            const std::string path = "romfs:/gfx/" + prefix + (bold ? "bold-" : "regular-") + (large ? "24" : "12") + ".bcfnt.gz";
            const std::string data = unpack(readFile(path));
            if (data.empty()) continue;
            if (C2D_Font font = C2D_FontLoadFromMem(data.data(), data.size())) faces[bold][large] = makeFace(font, large ? 24.0f : 12.0f);
        }
    }
}

void Assets::freeFaces(FontFace (&faces)[2][2]) {
    for (auto& weight : faces) {
        for (auto& face : weight) {
            if (face.font) C2D_FontFree(face.font);
            face.font = nullptr;
        }
    }
}

bool Assets::init() {
    textBuf_ = C2D_TextBufNew(4096);

    u8 region = CFG_REGION_USA;
    CFGU_SecureInfoGetRegion(&region);
    system_ = makeFace(C2D_FontLoadSystem(static_cast<CFG_Region>(region)), 24.0f);
    loadFaces(roboto_, "");
    setLanguage("ja");

    static const char* sheetNames[] = {"cards_0", "cards_1", "guardians", "ui", "screens"};
    for (const char* name : sheetNames) {
        std::string path = std::string("romfs:/gfx/") + name + ".t3x";
        const std::string data = readFile(path);
        C2D_SpriteSheet s = data.empty() ? nullptr : C2D_SpriteSheetLoadFromMem(data.data(), data.size());
        if (s) sheets_[name] = s;
    }

    const std::string manifest = readFile("romfs:/gfx/manifest.json");
    if (!manifest.empty()) {
        try {
            const nlohmann::json j = nlohmann::json::parse(manifest);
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
    pictures_.shutdown();
    for (auto& [k, s] : sheets_) {
        if (s) C2D_SpriteSheetFree(s);
    }
    sheets_.clear();
    manifest_.clear();
    freeFaces(roboto_);
    freeFaces(asian_);
    if (system_.font) C2D_FontFree(system_.font);
    system_.font = nullptr;
    if (textBuf_) {
        C2D_TextBufDelete(textBuf_);
        textBuf_ = nullptr;
    }
}

C2D_Image Assets::getSprite(const std::string& key) const {
    auto it = manifest_.find(key);
    if (it == manifest_.end()) return pictures_.get(key);
    auto sit = sheets_.find(it->second.sheetName);
    if (sit == sheets_.end() || !sit->second) {
        C2D_Image empty{};
        return empty;
    }
    return C2D_SpriteSheetGetImage(sit->second, it->second.index);
}

void Assets::setLanguage(const std::string& language) {
    // The other languages need Asian letters only for the names of languages and players.
    const std::string name = language == "ko" || language == "zh-hans" || language == "zh-hant" ? language : "ja";
    if (name == asianName_) return;
    freeFaces(asian_);
    loadFaces(asian_, name + "-");
    asianName_ = name;
    widths_.clear();
    covered_.clear();
}

bool Assets::isCovered(const FontFace (&faces)[2][2], const std::string& text) const {
    const C2D_Font font = faces[0][0].font;
    if (!font) return false;
    const std::string key = (&faces == &roboto_ ? "r" : "a") + text;
    auto known = covered_.find(key);
    if (known != covered_.end()) return known->second;
    bool covered = true;
    const int missing = C2D_FontGetInfo(font)->alterCharIndex;
    const uint8_t* at = reinterpret_cast<const uint8_t*>(text.c_str());
    while (*at && covered) {
        uint32_t code = 0;
        const ssize_t units = decode_utf8(&code, at);
        if (units <= 0) break;
        at += units;
        covered = code == '\n' || C2D_FontGlyphIndexFromCodePoint(font, code) != missing;
    }
    if (covered_.size() > 1024) covered_.clear();
    covered_[key] = covered;
    return covered;
}

const FontFace& Assets::faceFor(const std::string& text, float size, bool bold) const {
    const auto& faces = isCovered(roboto_, text) ? roboto_ : asian_;
    const FontFace& face = faces[bold][size > 15.0f];
    return face.font && (&faces == &roboto_ || isCovered(asian_, text)) ? face : system_;
}

// citro2d scales every font to lines of 30 pixels.
static float scaleOf(const FontFace& face, float size) { return size / face.em * face.cell / 30.0f; }

float Assets::textWidth(const std::string& text, float size, bool bold) const {
    if (text.empty()) return 0.0f;
    const FontFace& face = faceFor(text, size, bold);
    std::string key = text;
    key += static_cast<char>(1 + bold + 2 * (size > 15.0f));
    auto known = widths_.find(key);
    if (known != widths_.end()) return known->second * size;
    C2D_TextBufClear(textBuf_);
    C2D_Text line;
    C2D_TextFontParse(&line, face.font, textBuf_, text.c_str());
    float width = 0.0f, height = 0.0f;
    C2D_TextGetDimensions(&line, scaleOf(face, 1.0f), 1.0f, &width, &height);
    if (widths_.size() > 2048) widths_.clear();
    widths_[key] = width;
    return width * size;
}

void Assets::drawLine(const std::string& text, float x, float y, float size, bool bold, uint32_t color) const {
    if (text.empty()) return;
    const FontFace& face = faceFor(text, size, bold);
    C2D_TextBufClear(textBuf_);
    C2D_Text line;
    C2D_TextFontParse(&line, face.font, textBuf_, text.c_str());
    C2D_TextOptimize(&line);
    const float scale = scaleOf(face, size), top = y + size * 0.355f - face.baseline * size / face.em;
    // The system font has no bold letters.
    if (bold && face.font == system_.font) C2D_DrawText(&line, C2D_WithColor, x + size * 0.04f, top, 0.5f, scale, scale, color);
    C2D_DrawText(&line, C2D_WithColor, x, top, 0.5f, scale, scale, color);
}

} // namespace gf
