#include <cassert>
#include <fstream>
#include <iostream>
#include "game/types.hpp"
#include "game/catalog.hpp"
#include "game/card_summary.hpp"
#include "game/i18n.hpp"
#include "game/mods.hpp"
#include "game/decode.hpp"
#include "game/rules_engine.hpp"
#include "game/battle_director.hpp"
#include "net/config.hpp"

using namespace gf;

static nlohmann::json loadJsonFile(const std::string& path) {
    std::ifstream f(path);
    assert(f.is_open());
    nlohmann::json j;
    f >> j;
    return j;
}

/** Whoever does not answer is reported, until the battle goes on. */
static void testTurnTimeout() {
    nlohmann::json texts;
    std::ifstream("romfs/i18n/en.json") >> texts;
    ItemCatalog catalog;
    catalog.loadFromJson(texts["items"]);
    const auto player = [](int id, const char* user) { return nlohmann::json{{"id", id}, {"userId", user}, {"name", user}, {"hp", 40}, {"mp", 10}, {"cp", 20}, {"items", nlohmann::json::array()}}; };
    nlohmann::json game = {{"players", {player(1, "a"), player(2, "b")}}, {"gf", 3}, {"attackTurnPlayerId", 1}, {"updateCount", 7}, {"events", nlohmann::json::array()}};
    const auto reports = [&](const char* user, bool hasLimit, float seconds) {
        BattleSession session(catalog, Rules::forMode("duel"), user, true, hasLimit);
        session.receive(decodeGameState(game));
        int count = 0;
        for (float ms = 0; ms < seconds * 1000; ms += 10) {
            session.update(10);
            count += session.takeTimeoutReport();
        }
        assert(session.isOutOfTime() == (hasLimit && user == std::string("a") && seconds > 15));
        return count;
    };
    assert(reports("b", true, 17) == 0);
    assert(reports("b", true, 19) == 1);
    assert(reports("b", true, 25) == 2);
    assert(reports("b", false, 100) == 0);
    assert(reports("a", true, 100) == 0);
    assert(reports("somebody who watches", true, 100) == 0);
    assert(Rules::forMode("duel").with({{"turnSeconds", 5}, {"maxItems", 40}}).turnSeconds == 5);
    assert(Rules::forMode("duel").with(nullptr).turnSeconds == 15);
}

/** Modes only show when the server has them, and rooms with unknown cards are recognized. */
static void testMods() {
    const auto content = nlohmann::json::parse(R"({
        "mods": [{"id": "open-melee", "name": "Open Melee"}, {"id": "storm", "name": "Storm"}],
        "cards": {"storm/bolt": {"mod": "storm"}},
        "modes": {"open-melee": {"base": "private", "mod": "open-melee"}, "thunderstorm": {"base": "training", "mod": "storm"}},
        "setups": {"private": {"mods": [], "rules": {}}, "open-melee": {"mods": ["open-melee"], "rules": {"maxPlayers": 12}}, "thunderstorm": {"mods": ["storm"]}},
        "locales": {"open-melee": {"en": {"modeNames": {"open-melee": "Open Melee", "duel": "Changed"}, "mod:open-melee": {"none": "No rooms yet"}},
            "ja": {"modeNames": {"open-melee": "公衆乱闘"}}}, "storm": {"en": {"modeNames": {"thunderstorm": "Thunderstorm"}}}}
    })");
    const ServerMods mods = ServerMods::read(content);
    assert(mods.modes.size() == 1 && mods.modes[0].key == "open-melee" && mods.modes[0].base == "private");
    assert(Rules::forMode("open-melee").with(mods.rules.at("open-melee")).maxPlayers == 12);

    I18n i18n;
    const auto en = loadJsonFile("romfs/i18n/en.json"), ja = loadJsonFile("romfs/i18n/ja.json");
    i18n.loadFromJson(en, ja);
    i18n.setLanguageKey("ja");
    const std::string duel = i18n.modeName("duel");
    assert(i18n.modeName("open-melee") == "open-melee");
    i18n.setModTexts(mods.locales);
    assert(i18n.modeName("open-melee") == "公衆乱闘");
    assert(i18n.text("mod:open-melee", "none") == "No rooms yet"); // not translated
    assert(i18n.modeName("duel") == duel);

    const auto room = [](const char* text) { return decodeLobbyState(nlohmann::json::parse(text)); };
    assert(mods.unknownMod("open-melee", room("{}")).empty());
    assert(mods.unknownMod("thunderstorm", room("{}")) == "Storm");
    assert(mods.unknownMod("private", room(R"({"setup": {"mods": ["storm"]}})")) == "Storm");
    assert(mods.unknownMod("thunderstorm", room(R"({"setup": {"mods": []}})")).empty());

    // Servers without mods, godfield.net, and answers that are something else
    for (const char* text : {"null", "[]", "{}", R"({"modes": []})", R"({"modes": {"open-melee": 1}, "setups": [1], "mods": {}, "cards": {"a": 2}})", R"({"modes": {"open-melee": {"base": "duel"}}})"}) {
        assert(ServerMods::read(nlohmann::json::parse(text)).modes.empty());
    }

    const auto rooms = OpenRoom::readAll(nlohmann::json::parse(R"({"rooms": [
        {"id": "a", "name": "Fun", "users": 3, "state": "waiting", "gf": 0, "limit": 100, "players": [{"team": 2, "dead": false}], "places": 9},
        {"id": "b", "name": "Fun 2", "users": 1, "state": "closed", "gf": 0, "limit": null, "players": [], "places": 9}, {"name": "no id"}, 7]})"));
    assert(rooms.size() == 2 && rooms[0].tiebreakGF == 100 && rooms[0].players[0].team == 2 && rooms[1].state == OpenRoom::Closed && !rooms[1].tiebreakGF);
    assert(OpenRoom::readAll(nullptr).empty());
    assert(OpenRoom::freeName("Fun", rooms, 20) == "Fun 3" && OpenRoom::freeName("New", rooms, 20) == "New");
    assert(OpenRoom::freeName("Fun with a long name", {OpenRoom{"c", "Fun with a long name"}}, 20) == "Fun with a long na 2");
    assert(firstLetters("公衆乱闘", 2) == "公衆" && firstLetters("ab", 5) == "ab" && firstLetters("ab", 0).empty());
}

int main() {
    testTurnTimeout();
    testMods();
    std::cout << "1. Loading romfs/i18n/en.json & ja.json...\n";
    auto enJson = loadJsonFile("romfs/i18n/en.json");
    auto jaJson = loadJsonFile("romfs/i18n/ja.json");

    ItemCatalog catalog;
    catalog.loadFromJson(enJson["items"]);
    assert(catalog.size() >= 290);
    assert(catalog.requireModel(1).ability == "discard");
    assert(catalog.requireModel(2).ability == "sacrifice");

    I18n i18n;
    assert(i18n.loadFromJson(enJson, jaJson));
    assert(!i18n.game("pray").empty());
    assert(i18n.modeName("duel").size() > 0);

    std::cout << "1b. Testing the words on cards...\n";
    I18n english;
    assert(english.loadFromJson(enJson, enJson));
    assert(english.formatAttackSummary(20, 25) == "25%ATK20");
    assert(english.formatAttackSummary(4, 0, true) == "+ATK4");
    for (const auto& item : catalog.models()) {
        const ItemSummary words = summarizeItem(item, english);
        for (const std::string* text : {&words.primary, &words.secondary, &words.markup}) {
            assert(text->find("{{") == std::string::npos);
        }
    }
    ItemDefinition ring;
    ring.category = "sundries";
    ring.ability = "counterAtk";
    ring.hitRate = 50;
    assert(summarizeItem(ring, english).primary == "Counterattack");
    assert(summarizeItem(ring, english).secondary == "50%ATK{damage}");
    ItemDisplay hit;
    hit.damage = 7;
    assert(summarizeItem(ring, english, hit).primary == "50%ATK7");

    std::cout << "2. Testing Firestore REST decoding...\n";
    nlohmann::json fsDoc = {
        {"updateTime", "2026-12-27T00:00:00Z"},
        {"fields", {
            {"isLocked", {{"booleanValue", true}}},
            {"tiebreakGF", {{"integerValue", "40"}}},
            {"users", {{"arrayValue", {{"values", {
                {{"mapValue", {{"fields", {
                    {"id", {{"stringValue", "uid1"}}},
                    {"name", {{"stringValue", "Alice"}}}
                }}}}}
            }}}}}}
        }}
    };
    auto decoded = decodeFirestoreDocument(fsDoc);
    auto lobby = decodeLobbyState(decoded);
    assert(lobby.isLocked == true);
    assert(lobby.tiebreakGF == 40);
    assert(lobby.users.size() == 1);
    assert(lobby.users[0].userId == "uid1");
    assert(lobby.users[0].displayName == "Alice");

    std::cout << "3. Testing calculations, validation, and element matching...\n";
    assert(combineElements("fire", "fire") == "fire");
    assert(combineElements("fire", "light") == "fire");
    assert(combineElements("fire", "water") == "");
    assert(combineElements("fire", "darkness") == "");

    // Find a fire weapon and a water armor
    const ItemDefinition* fireSword = nullptr;
    const ItemDefinition* waterShield = nullptr;
    const ItemDefinition* woodShield = nullptr;
    for (const auto& m : catalog.models()) {
        if (!fireSword && m.category == "weapons" && m.element == "fire" && m.attack > 0) fireSword = &m;
        if (!waterShield && m.category == "armor" && m.element == "water" && m.defense > 0) waterShield = &m;
        if (!woodShield && m.category == "armor" && m.element == "wood" && m.defense > 0) woodShield = &m;
    }
    assert(fireSword && waterShield && woodShield);
    assert(waterShield->matchesCommandElement("fire") == true);
    assert(woodShield->matchesCommandElement("fire") == false);

    // Flash curse restricts defense to 1 card
    CommandSelectionContext defCtx;
    defCtx.mode = CommandMode::Defense;
    defCtx.hasFlashCurse = true;
    defCtx.incomingAttack = IncomingAttackContext{{fireSword}, true};
    assert(canApplyCommand({}, *waterShield, defCtx) == true);
    assert(canApplyCommand({waterShield}, *waterShield, defCtx) == false);

    // Command payload wire format
    auto wire = createCommandPayload({{10, 20}, std::nullopt, std::nullopt, 2, std::nullopt});
    assert(wire["itemIds"].size() == 2);
    assert(wire["targetPlayerId"] == 2);
    assert(!wire.contains("bought"));

    std::cout << "4. Testing BattleSession & Director replay...\n";
    Rules rules = Rules::defaults();
    BattleSession session(catalog, rules, "u1", false);

    nlohmann::json snap1 = {
        {"updateCount", 1},
        {"gf", 0},
        {"tiebreakGF", 40},
        {"attackTurnPlayerId", 1},
        {"isOver", false},
        {"players", {
            {{"id", 1}, {"userId", "u1"}, {"name", "Alice"}, {"team", 0}, {"hp", 40}, {"mp", 10}, {"cp", 20}},
            {{"id", 2}, {"userId", "u2"}, {"name", "Bob"}, {"team", 0}, {"hp", 40}, {"mp", 10}, {"cp", 20}}
        }},
        {"events", {
            {{"action", "startGame"}, {"itemCount", 2}},
            {{"action", "gift"}, {"playerId", 1}, {"item", {{"id", 101}, {"modelId", fireSword->id}, {"fakeModelId", 0}, {"used", false}}}},
            {{"action", "gift"}, {"playerId", 1}, {"item", {{"id", 102}, {"modelId", waterShield->id}, {"fakeModelId", 0}, {"used", false}}}},
            {{"action", "advanceGF"}, {"playerId", 1}}
        }}
    };
    session.receive(decodeGameState(snap1));
    for (int i = 0; i < 40; ++i) session.update(100.0f);
    assert(session.hasStarted());
    assert(!session.isPlaying());
    assert(session.isOwnTurn());
    assert(session.command().phase == CommandPhase::Attack);
    assert(session.hand().size() == 2);

    // Select fire sword and submit
    assert(session.canChooseHandCard(0) || session.canChooseHandCard(1));
    int swordIdx = (session.hand()[0].model == fireSword) ? 0 : 1;
    session.toggleHandCard(swordIdx);
    session.aimAt(2);
    std::string alert;
    auto cmd = session.buildSubmitCommand(alert);
    assert(cmd.has_value());
    assert((*cmd)["targetPlayerId"] == 2);

    // Snapshot 2: attack -> hit -> dealDamage -> addCurse -> die -> endGame
    nlohmann::json snap2 = {
        {"updateCount", 2},
        {"gf", 1},
        {"tiebreakGF", 40},
        {"attackTurnPlayerId", 1},
        {"isOver", true},
        {"players", {
            {{"id", 1}, {"userId", "u1"}, {"name", "Alice"}, {"team", 0}, {"hp", 40}, {"mp", 10}, {"cp", 20}},
            {{"id", 2}, {"userId", "u2"}, {"name", "Bob"}, {"team", 0}, {"hp", 0}, {"mp", 10}, {"cp", 20}, {"dead", true}}
        }},
        {"events", {
            {{"action", "useAttackItems"}, {"items", {{{"id", 101}, {"modelId", fireSword->id}, {"fakeModelId", 0}, {"used", false}}}}},
            {{"action", "setTargetPlayer"}, {"playerId", 2}},
            {{"action", "hit"}, {"playerId", 2}},
            {{"action", "dealDamage"}, {"playerId", 2}, {"damage", 40}},
            {{"action", "addCurse"}, {"curse", "cold"}},
            {{"action", "die"}, {"playerId", 2}},
            {{"action", "endGame"}}
        }}
    };
    session.receive(decodeGameState(snap2));
    for (int i = 0; i < 120; ++i) session.update(100.0f);
    assert(session.isOver());
    assert(session.findFighter(2)->dead == true);
    assert(session.findFighter(2)->stats.hp == 0);
    assert(session.findFighter(2)->hasCurse("cold"));

    std::cout << "5. Testing AppConfig & AccountStore...\n";
    AppConfig cfg;
    cfg.battleMotion = false;
    cfg.playerName = "Tester";
    cfg.serverProfile = "dogfield";
    cfg.dogfieldUrl = "http://127.0.0.1:8787";
    // Saving writes over the old file, which may be longer.
    gf::AppConfig longer = cfg;
    longer.roomPassword = std::string(6000, 'x');
    longer.save("/tmp/gf_test_cfg.json");
    cfg.save("/tmp/gf_test_cfg.json");
    AppConfig cfg2;
    assert(cfg2.load("/tmp/gf_test_cfg.json"));
    assert(cfg2.playerName == "Tester");
    assert(!cfg2.battleMotion);
    assert(cfg2.dogfieldUrl == "http://127.0.0.1:8787");

    assert(!cfg2.canReturn());
    cfg2.lastMode = "training";
    cfg2.lastRoomId = "room";
    cfg2.lastServer = cfg2.activeServerKey();
    assert(cfg2.canReturn());
    cfg2.serverProfile = "official"; // where that room does not exist
    assert(!cfg2.canReturn());

    AccountStore accs;
    accs.set("official", SavedAccount{"uid_off", "", "ref_123"});
    accs.save("/tmp/gf_test_accs.json");
    AccountStore accs2;
    assert(accs2.load("/tmp/gf_test_accs.json"));
    assert(accs2.get("official")->refreshToken == "ref_123");

    std::cout << "ALL CORE TESTS PASSED!\n";
    return 0;
}
