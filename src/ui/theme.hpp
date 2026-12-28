#pragma once

#include <cstdint>
#include <string>
#include "game/battle_director.hpp"
#include "game/types.hpp"

// The colours of the original client: vendor/Dogfield/modern/src/design/tokens.css and vendor/Dogfield/src/ui/palette.ts.
namespace gf::theme {

/** 0xRRGGBB to the 0xAABBGGRR of citro2d. */
constexpr uint32_t rgb(uint32_t c, uint8_t alpha = 255) {
    return (static_cast<uint32_t>(alpha) << 24) | ((c & 0xFF) << 16) | (c & 0xFF00) | ((c >> 16) & 0xFF);
}

inline constexpr uint32_t PAGE = rgb(0x55bb99), BRAND = rgb(0x008f6f), BRAND_BLUE = rgb(0x006f8f);
inline constexpr uint32_t MINT = rgb(0xeeffee), MINT_PALE = rgb(0xddffcc), CREAM = rgb(0xffffee), INPUT = rgb(0xeeffaa);
inline constexpr uint32_t OLIVE = rgb(0x889955), LEAF = rgb(0x77bb33), LAVENDER = rgb(0xeeeeff), ROSE_WHISPER = rgb(0xffeeee);
inline constexpr uint32_t PINK = rgb(0xdd6699), RED = rgb(0xdd4444), TEXT = rgb(0x4f4f4f), YELLOW_WHISPER = rgb(0xffffdd);
inline constexpr uint32_t BLUE = rgb(0x1177bb), BLUE_LIGHT = rgb(0x88aaff), CREAM_YELLOW = rgb(0xffeebb), TAN = rgb(0xccbb88);
inline constexpr uint32_t ORANGE_DARK = rgb(0xcc6644), PINK_LIGHT = rgb(0xdd7799), CHAT_GREEN = rgb(0xeeffbf);
inline constexpr uint32_t PERIWINKLE = rgb(0x7777ff), NOTE_GREEN = rgb(0xf4ffdd), YELLOW_PALE = rgb(0xffffaa), KHAKI = rgb(0xdddd88);
inline constexpr uint32_t SLATE = rgb(0x668888), NEUTRAL = rgb(0xeeeeee), VIOLET = rgb(0x6666ff), INDIGO = rgb(0x4444dd);
inline constexpr uint32_t INK = rgb(0x111111), HOT_PINK = rgb(0xff6699), PURPLE_BRIGHT = rgb(0x9966ff), ROSE = rgb(0xee99bb);
inline constexpr uint32_t PEACH = rgb(0xffddaa), ORANGE = rgb(0xff9900), OLIVE_BRIGHT = rgb(0xccbb44), AMBER_PALE = rgb(0xffeeaa);
inline constexpr uint32_t GREEN = rgb(0x00aa00), GREEN_NEON = rgb(0x44ff44), GREEN_BRIGHT = rgb(0x00cc77), RED_DARK = rgb(0xaa0000), RED_BRIGHT = rgb(0xff0000);
inline constexpr uint32_t DIM = rgb(0x000000, 178), HALF_BLACK = rgb(0x000000, 128), FOG = rgb(0x6666ff, 166);

/** The colours of a team, with 0 for people on their own. */
struct TeamLook { uint32_t ground, line; const char* icon; };
const TeamLook& teamLook(int team);

uint32_t guardianColor(const std::string& guardian);
uint32_t curseColor(const std::string& curse);
/** The ground of a curse that lands on someone. */
uint32_t curseGround(const std::string& curse);
uint32_t itemColor(const ItemDefinition& item);
/** People, people under another name, and computers. */
uint32_t nameColor(const Fighter& fighter);

} // namespace gf::theme
