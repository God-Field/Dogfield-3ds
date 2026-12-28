#pragma once

#include <cstdint>
#include <optional>
#include <set>
#include <string>
#include <vector>
#include "json.hpp"

namespace gf {

struct Disease {
    std::string id;
    int damage = 0;
};

struct Rules {
    int startingHp = 40;
    int startingMp = 10;
    int startingCp = 20;
    int maxHp = 99;
    int maxMp = 99;
    int maxCp = 99;
    int initialItems = 9;
    int maxItems = 18;
    int minPlayers = 2;
    int maxPlayers = 9;
    int maxTeams = 4;
    int turnSeconds = 60;
    int animationPercent = 100;
    int maxChatLength = 50;
    int confusionTurns = 3;
    int guardianLeavePercent = 10;
    int guardianActionPercent = 25;
    int diseaseWorsenPercent = 5;
    int devilPercent = 25;
    int tearHealPercent = 50;
    int broomItems = 3;
    int soapMiracles = 2;
    int tricksterItems = 2;
    int mpAttackMultiplier = 2;
    int doubleAttackStrikes = 2;
    int counterMultiplier = 2;
    int dyingAttack = 30;
    int dyingHitRate = 75;
    std::vector<int> tiebreakValues = {1, 50, 75, 100, 150};
    std::vector<Disease> diseases = {
        {"cold", 1}, {"fever", 2}, {"hell", 5}, {"heaven", -5}
    };

    static Rules defaults();
    static Rules forMode(const std::string& modeKey);
    /** With what the mods of a room changed. */
    Rules with(const nlohmann::json& changes) const;
};

// Constants matching src/domain/constants.ts
inline constexpr int ITEM_SLOTS_PER_ROW = 9;
inline constexpr int BASE_RATING = 1500;
inline constexpr int MAX_CHAT_MESSAGES_PER_USER = 5;
inline constexpr int PRIVATE_TURN_TIMEOUT_MS = 60000;
inline constexpr int DUEL_TURN_TIMEOUT_MS = 15000;

struct ItemDefinition {
    int id = 0;
    std::string name;
    std::string imageName;
    std::string category;       // "trade", "weapons", "armor", "sundries", "miracles", "devils", "guardians", "phenomena"
    std::string group;          // optional mod category override
    std::string element;        // "", "fire", "water", "wood", "stone", "light", "darkness"
    int attack = 0;
    bool isPlusAttack = false;
    int hitRate = 0;
    int defense = 0;
    std::string ability;
    std::string effect;         // optional mod ability override
    int abilityValue = 0;
    std::string curse;          // "", "cold", "fever", "hell", "heaven", "fog", "flash", "dream", "darkcloud"
    std::string guardian;       // "", "mars", "mercury", "jupiter", "saturn", "uranus", "pluto", "neptune", "venus", "earth", "moon"
    int price = 0;
    int cost = 0;
    int giftRate = 0;
    int appearanceRate = 0;
    int guardianAttackRate = 0;
    bool targeted = false;
    std::vector<std::string> combinesWith;
    std::vector<std::string> defendsAgainst;

    const std::string& shownCategory() const {
        return group.empty() ? category : group;
    }

    std::string imageKey() const {
        if (!imageName.empty() && imageName[0] == '/') return imageName;
        return "items/" + shownCategory() + "/" + imageName;
    }

    bool isItemTargetingCommand() const;
    bool isDirectTargetCommand(bool isGuardian = false) const;
    std::string getWeaponResponseAction(const std::string& itemCategory, const std::string& filterElement) const;
    bool matchesCommandElement(const std::string& elem) const;
};

struct ItemSlot {
    int id = 0;
    int modelId = 0;
    int fakeModelId = 0;
    bool used = false;

    int shownModelId() const {
        return fakeModelId != 0 ? fakeModelId : modelId;
    }
    bool isDisguised() const {
        return fakeModelId != 0;
    }
};

struct AttackCommand {
    int playerId = 0;
    std::string guardian;
    std::vector<int> itemModelIds;
    int attack = 0;
    int hitRate = 0;
    int mp = 0;
    int cp = 0;
    int targetPlayerId = 0;
    bool reversed = false;
    int buyingItemModelId = 0;
};

struct PlayerStatus {
    int id = 0;
    std::string userId;
    std::string name;
    std::string alias;
    int team = 0;               // 0 = solo, 1..8 = team1..team8
    bool isBot = false;
    int hp = 0;
    int mp = 0;
    int cp = 0;
    std::set<std::string> curses;
    std::string guardian;
    int confusionCount = 0;
    bool dead = false;
    std::vector<ItemSlot> items;
    int rating = 0;
    int ratingGain = 0;
};

struct BattleEvent {
    std::string action;
    int playerId = 0;
    std::optional<AttackCommand> attack;
    int damage = 0;
    int hp = 0;
    int mp = 0;
    int cp = 0;
    std::string curse;
    std::vector<std::string> curses;
    std::string guardian;
    std::vector<std::string> guardians;
    int itemModelId = 0;
    std::optional<ItemSlot> item;
    std::vector<ItemSlot> items;
    std::optional<ItemSlot> overflowItem;
    int index = 0;
    bool bought = false;
    bool natural = false;
    nlohmann::json raw;
};

struct GameState {
    std::vector<PlayerStatus> players;
    int gf = 0;
    std::optional<int> tiebreakGF;
    int attackTurnPlayerId = 0;
    std::optional<AttackCommand> attack;
    bool isOver = false;
    std::vector<BattleEvent> events;
    int updateCount = 0;
};

struct RoomUser {
    std::string userId;
    std::string displayName;
    bool isAway = false;
};

struct RoomPlayer {
    std::string userId;
    int team = 0;
};

struct RoomState {
    std::string password; // or the name of an open room
    nlohmann::json rules; // those of the server, null when it does not tell
    std::vector<RoomUser> users;
    bool isLocked = false;
    std::vector<RoomPlayer> entries;
    std::optional<int> tiebreakGF;
    std::optional<GameState> game;
    bool teamsShuffled = false;
    std::vector<std::string> droppedUserIds;
    bool hasSetup = false; // whether the server tells the mods of this room, or else they are those of its mode
    std::vector<std::string> modIds;
};

struct ChatMessage {
    std::string userId;
    std::string messageText;
    std::string sender;
    bool isTeamMessage = false;
};

struct StatValues {
    int hp = 0;
    int mp = 0;
    int cp = 0;
};

// Known enums / lists
inline const std::vector<std::string>& allCategories() {
    static const std::vector<std::string> cats = {
        "trade", "weapons", "armor", "sundries", "miracles", "devils", "guardians", "phenomena"
    };
    return cats;
}

inline const std::vector<std::string>& allElements() {
    static const std::vector<std::string> elems = {
        "fire", "water", "wood", "stone", "light", "darkness"
    };
    return elems;
}

inline const std::vector<std::string>& allCurses() {
    static const std::vector<std::string> curses = {
        "cold", "fever", "hell", "heaven", "fog", "flash", "dream", "darkcloud"
    };
    return curses;
}

inline const std::vector<std::string>& allGuardians() {
    static const std::vector<std::string> guards = {
        "mars", "mercury", "jupiter", "saturn", "uranus", "pluto", "neptune", "venus", "earth", "moon"
    };
    return guards;
}

struct LanguageInfo {
    std::string key;
    std::string name;
};

inline const std::vector<LanguageInfo>& allLanguages() {
    static const std::vector<LanguageInfo> langs = {
        {"en", "English"},
        {"ja", "日本語"},
        {"es", "Español"},
        {"fr", "Français"},
        {"ko", "한국어"},
        {"pt", "Português"},
        {"ru", "Русский"},
        {"tr", "Türkçe"},
        {"zh-hans", "简体中文"},
        {"zh-hant", "繁體中文"},
    };
    return langs;
}

struct ModeInfo {
    std::string key;
    std::string base; // the original mode that it works and looks like
    bool isQueue = false;
    bool rated = true;
    int waitSeconds = 0;
};

/** The modes that every server has. */
inline const std::vector<ModeInfo>& originalModes() {
    static const std::vector<ModeInfo> modes = {
        {"training", "training", false, false, 0},
        {"private", "private", false, false, 0},
        {"duel", "duel", true, true, 10},
    };
    return modes;
}

} // namespace gf
