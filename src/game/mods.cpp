#include "mods.hpp"
#include <algorithm>

namespace gf {

// The modes of mods that have a screen here, and the original modes they are like.
static const std::vector<ModeInfo> KNOWN_MODES = {{"open-melee", "private", false, false, 0}};

static const nlohmann::json& at(const nlohmann::json& object, const std::string& key) {
    static const nlohmann::json nothing;
    if (!object.is_object()) return nothing;
    const auto found = object.find(key);
    return found == object.end() ? nothing : *found;
}

static std::string textAt(const nlohmann::json& object, const std::string& key) {
    const auto& value = at(object, key);
    return value.is_string() ? value.get<std::string>() : "";
}

static int numberAt(const nlohmann::json& object, const std::string& key) {
    const auto& value = at(object, key);
    return value.is_number_integer() ? value.get<int>() : 0;
}

ServerMods ServerMods::read(const nlohmann::json& content) {
    ServerMods found;
    for (const auto& known : KNOWN_MODES) {
        const auto& mode = at(at(content, "modes"), known.key);
        if (textAt(mode, "base") != known.base) continue;
        found.modes.push_back(known);
        const std::string mod = textAt(mode, "mod");
        const auto& texts = at(at(content, "locales"), mod);
        if (texts.is_object()) found.locales[mod] = texts;
    }
    const auto& setups = at(content, "setups");
    if (setups.is_object()) {
        for (const auto& [mode, setup] : setups.items()) {
            if (at(setup, "rules").is_object()) found.rules[mode] = at(setup, "rules");
            const auto& mods = at(setup, "mods");
            if (mods.is_array()) for (const auto& mod : mods) if (mod.is_string()) found.modsOf[mode].push_back(mod.get<std::string>());
        }
    }
    for (const char* kind : {"cards", "curses", "elements", "guardians", "categories"}) {
        const auto& entries = at(content, kind);
        if (!entries.is_object()) continue;
        for (const auto& [key, entry] : entries.items()) {
            const std::string mod = textAt(entry, "mod");
            if (!mod.empty()) found.contentMods.try_emplace(mod, mod);
        }
    }
    const auto& mods = at(content, "mods");
    if (mods.is_array()) {
        for (const auto& mod : mods) {
            const auto named = found.contentMods.find(textAt(mod, "id"));
            if (named != found.contentMods.end() && !textAt(mod, "name").empty()) named->second = textAt(mod, "name");
        }
    }
    return found;
}

std::string ServerMods::unknownMod(const std::string& mode, const RoomState& room) const {
    const auto defaults = modsOf.find(mode);
    if (!room.hasSetup && defaults == modsOf.end()) return "";
    for (const auto& mod : room.hasSetup ? room.modIds : defaults->second) {
        const auto found = contentMods.find(mod);
        if (found != contentMods.end()) return found->second;
    }
    return "";
}

std::vector<OpenRoom> OpenRoom::readAll(const nlohmann::json& answer) {
    std::vector<OpenRoom> rooms;
    const auto& list = at(answer, "rooms");
    if (!list.is_array()) return rooms;
    for (const auto& entry : list) {
        OpenRoom room;
        room.id = textAt(entry, "id");
        room.name = textAt(entry, "name");
        if (room.id.empty()) continue;
        room.users = numberAt(entry, "users");
        const std::string state = textAt(entry, "state");
        room.state = state == "battle" ? Battle : state == "closed" ? Closed : Waiting;
        room.gf = numberAt(entry, "gf");
        if (at(entry, "limit").is_number_integer()) room.tiebreakGF = numberAt(entry, "limit");
        const auto& players = at(entry, "players");
        if (players.is_array()) {
            for (const auto& player : players) room.players.push_back({numberAt(player, "team"), at(player, "dead") == true});
        }
        room.places = numberAt(entry, "places");
        rooms.push_back(std::move(room));
    }
    return rooms;
}

std::string firstLetters(const std::string& text, size_t count) {
    size_t end = 0;
    for (; end < text.size(); ++end) {
        const bool isStart = (text[end] & 0xC0) != 0x80;
        if (isStart && count-- == 0) break;
    }
    return text.substr(0, end);
}

std::string OpenRoom::freeName(const std::string& name, const std::vector<OpenRoom>& rooms, size_t maxLength) {
    std::string free = firstLetters(name, maxLength);
    for (int count = 2; std::any_of(rooms.begin(), rooms.end(), [&](const OpenRoom& room) { return room.name == free; }); ++count) {
        const std::string number = " " + std::to_string(count);
        free = firstLetters(name, maxLength - number.size()) + number;
    }
    return free;
}

} // namespace gf
