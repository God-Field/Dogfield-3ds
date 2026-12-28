#include "theme.hpp"
#include <algorithm>
#include "game/content.hpp"

namespace gf::theme {

const TeamLook& teamLook(int team) {
    static const TeamLook looks[] = {
        {rgb(0xeeeeee), rgb(0xaaaaaa), "icons/team/circle"},
        {rgb(0xccffcc), rgb(0x88bb88), "icons/team/triangle"},
        {rgb(0xffcccc), rgb(0xbb8888), "icons/team/triangle-down"},
        {rgb(0xffffcc), rgb(0xaaaa88), "icons/team/diamond"},
        {rgb(0xccccff), rgb(0x8888bb), "icons/team/square"},
    };
    return looks[team <= 0 ? 0 : (team - 1) % 4 + 1];
}

template <typename Names>
static int indexOf(const Names& names, const std::string& key) {
    auto it = std::find(names.begin(), names.end(), key);
    return it == names.end() ? -1 : static_cast<int>(it - names.begin());
}

uint32_t guardianColor(const std::string& guardian) {
    static const uint32_t colors[] = {rgb(0xff6666), rgb(0x6666ff), rgb(0xff9900), rgb(0x6688aa), rgb(0xc5c500),
                                      rgb(0xaa55cc), rgb(0x00aaee), rgb(0x008800), rgb(0xeeaaaa), rgb(0xbbbb77)};
    const int index = indexOf(allGuardians(), guardian);
    if (index >= 0) return colors[index];
    const auto* added = findAdded(addedContent().guardians, guardian);
    return added ? added->color : TEXT;
}

uint32_t curseColor(const std::string& curse) {
    static const uint32_t colors[] = {rgb(0x6688aa), rgb(0xff6666), TEXT, TEXT, rgb(0x6666ff), rgb(0xc5c500), rgb(0xff9900), rgb(0xaa55cc)};
    const int index = indexOf(allCurses(), curse);
    if (index >= 0) return colors[index];
    const auto* added = findAdded(addedContent().curses, curse);
    return added ? added->color.value_or(TEXT) : TEXT;
}

uint32_t curseGround(const std::string& curse) {
    return curse == "hell" ? INK : curse == "heaven" ? NEUTRAL : curseColor(curse);
}

uint32_t itemColor(const ItemDefinition& item) {
    return item.guardian.empty() ? elementColorRGBA(item.element) : guardianColor(item.guardian);
}

uint32_t nameColor(const Fighter& fighter) {
    return fighter.isBot ? INDIGO : fighter.alias.empty() ? BRAND : BRAND_BLUE;
}

} // namespace gf::theme
