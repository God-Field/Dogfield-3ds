#pragma once

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>
#include "json.hpp"
#include "types.hpp"

namespace gf {

/** A room that everybody can join. */
struct OpenRoom {
    std::string id, name;
    int users = 0;
    enum State { Waiting, Battle, Closed } state = Waiting;
    int gf = 0;
    std::optional<int> tiebreakGF;
    struct Seat { int team = 0; bool dead = false; };
    std::vector<Seat> players;
    int places = 0; // how many players fit, or 0 during a battle

    static std::vector<OpenRoom> readAll(const nlohmann::json& answer);
    /** Rooms with the same name are the same room, so a new one gets a number. The server allows `maxLength` letters. */
    static std::string freeName(const std::string& name, const std::vector<OpenRoom>& rooms, size_t maxLength);
};

/** The first letters of a text. */
std::string firstLetters(const std::string& text, size_t count);

/** What a server tells about its mods. This app only has screens for some modes, and only knows the original cards. */
struct ServerMods {
    std::vector<ModeInfo> modes;                                         // those that this app can show
    std::unordered_map<std::string, nlohmann::json> rules;               // by mode
    std::unordered_map<std::string, std::vector<std::string>> modsOf;    // that are on in a mode unless its room says otherwise
    std::unordered_map<std::string, std::string> contentMods;            // names of mods that add cards, curses and so on
    nlohmann::json locales = nlohmann::json::object();                   // texts of the mods of `modes`, by mod and language

    /** Anything unexpected counts as no mods. */
    static ServerMods read(const nlohmann::json& content);
    /** The name of a mod in this room that this app cannot show, or nothing. */
    std::string unknownMod(const std::string& mode, const RoomState& room) const;
};

} // namespace gf
