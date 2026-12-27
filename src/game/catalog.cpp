#include "catalog.hpp"
#include <set>
#include <stdexcept>
#include <unordered_map>

namespace gf {

Rules Rules::defaults() {
    return Rules{};
}

Rules Rules::forMode(const std::string& modeKey) {
    Rules r = defaults();
    if (modeKey == "duel") {
        r.turnSeconds = DUEL_TURN_TIMEOUT_MS / 1000;
    }
    return r;
}

Rules Rules::with(const nlohmann::json& changes) const {
    Rules next = *this;
    if (!changes.is_object()) return next;
    const auto read = [&](const char* name, int& value) {
        const auto it = changes.find(name);
        if (it != changes.end() && it->is_number_integer()) value = it->get<int>();
    };
    read("startingHp", next.startingHp);
    read("startingMp", next.startingMp);
    read("startingCp", next.startingCp);
    read("maxHp", next.maxHp);
    read("maxMp", next.maxMp);
    read("maxCp", next.maxCp);
    read("initialItems", next.initialItems);
    read("maxItems", next.maxItems);
    read("minPlayers", next.minPlayers);
    read("maxPlayers", next.maxPlayers);
    read("maxTeams", next.maxTeams);
    read("turnSeconds", next.turnSeconds);
    read("confusionTurns", next.confusionTurns);
    read("mpAttackMultiplier", next.mpAttackMultiplier);
    read("doubleAttackStrikes", next.doubleAttackStrikes);
    read("counterMultiplier", next.counterMultiplier);
    read("dyingAttack", next.dyingAttack);
    read("dyingHitRate", next.dyingHitRate);
    if (const auto it = changes.find("diseases"); it != changes.end() && it->is_array()) {
        next.diseases.clear();
        for (const auto& disease : *it) {
            if (disease.is_object() && disease.contains("id") && disease["id"].is_string()) next.diseases.push_back({disease["id"].get<std::string>(), disease.value("damage", 0)});
        }
    }
    return next;
}

static const std::set<std::string> kNonTargetingSundryAbilities = {
    "cutCost", "revive", "attractDanger"
};

static const std::set<std::string> kResponseAbilities = {
    "bounceWeapon", "reflectWeapon", "blockWeapon", "reflectAnything",
    "bounceMiracle", "reflectMiracle", "blockMiracle"
};

static const std::set<std::string> kDirectTargetAbilities = {
    "sell", "buy", "boostCPToEnemy", "takeCP", "addCurse", "removeItems", "removeUsedMiracles"
};

static const std::unordered_map<std::string, std::string> kWeaponResponses = {
    {"bounceWeapon", "bounce"},
    {"reflectWeapon", "reflect"},
    {"blockWeapon", "block"}
};

static const std::unordered_map<std::string, std::string> kMiracleResponses = {
    {"bounceMiracle", "bounce"},
    {"reflectMiracle", "reflect"},
    {"blockMiracle", "block"}
};

bool ItemDefinition::isItemTargetingCommand() const {
    if (category == "trade" || category == "weapons") {
        return true;
    }
    if (category == "sundries") {
        if (isPlusAttack) return false;
        return kNonTargetingSundryAbilities.find(ability) == kNonTargetingSundryAbilities.end();
    }
    if (category == "miracles") {
        if (isPlusAttack && attack == 0) return false;
        return kResponseAbilities.find(ability) == kResponseAbilities.end();
    }
    return false;
}

bool ItemDefinition::isDirectTargetCommand(bool isGuardian) const {
    if (hitRate > 0) return false;
    if (attack > 0 || (!isGuardian && category == "weapons")) return true;
    return targeted || kDirectTargetAbilities.find(ability) != kDirectTargetAbilities.end();
}

std::string ItemDefinition::getWeaponResponseAction(const std::string& itemCategory, const std::string& filterElement) const {
    if (ability == "reflectAnything") return "reflect";
    if (itemCategory == "weapons" && filterElement.empty()) {
        auto it = kWeaponResponses.find(ability);
        if (it != kWeaponResponses.end()) return it->second;
    }
    if (itemCategory == "miracles") {
        auto it = kMiracleResponses.find(ability);
        if (it != kMiracleResponses.end()) return it->second;
    }
    return "";
}

bool ItemDefinition::matchesCommandElement(const std::string& elem) const {
    if (elem == "fire") return element == "water" || element == "light";
    if (elem == "water") return element == "fire" || element == "light";
    if (elem == "wood") return element == "stone" || element == "light";
    if (elem == "stone") return element == "wood" || element == "light";
    if (elem == "light") return false;
    return true;
}

static int getInt(const nlohmann::json& j, const char* key, int fallback = 0) {
    auto it = j.find(key);
    if (it != j.end() && it->is_number_integer()) return it->get<int>();
    return fallback;
}

static std::string getStr(const nlohmann::json& j, const char* key, const std::string& fallback = "") {
    auto it = j.find(key);
    if (it != j.end() && it->is_string()) return it->get<std::string>();
    return fallback;
}

static bool getBool(const nlohmann::json& j, const char* key, bool fallback = false) {
    auto it = j.find(key);
    if (it != j.end() && it->is_boolean()) return it->get<bool>();
    return fallback;
}

void ItemCatalog::clear() {
    models_.clear();
    totalGiftRate_ = 0;
}

void ItemCatalog::recalculateGiftRates() {
    totalGiftRate_ = 0;
    for (const auto& m : models_) {
        totalGiftRate_ += m.giftRate;
    }
}

void ItemCatalog::loadFromJson(const nlohmann::json& itemsArray) {
    clear();
    if (!itemsArray.is_array()) return;

    for (const auto& row : itemsArray) {
        if (!row.is_object()) continue;
        ItemDefinition def;
        def.id = static_cast<int>(models_.size()) + 1;
        def.name = getStr(row, "name");
        def.imageName = getStr(row, "imageName");
        def.category = getStr(row, "category");
        def.element = getStr(row, "element");
        def.attack = getInt(row, "atk");
        auto plusIt = row.find("isPlusAtk");
        def.isPlusAttack = (plusIt != row.end() && !plusIt->is_null() && !(plusIt->is_boolean() && !plusIt->get<bool>()));
        def.hitRate = getInt(row, "hitRate");
        def.defense = getInt(row, "def");
        def.ability = getStr(row, "ability");
        def.abilityValue = getInt(row, "abilityValue");
        def.curse = getStr(row, "curse");
        def.guardian = getStr(row, "guardian");
        def.price = getInt(row, "price");
        def.cost = getInt(row, "cost");
        def.giftRate = getInt(row, "giftRate");
        def.appearanceRate = getInt(row, "appearanceRate");
        def.guardianAttackRate = getInt(row, "guardianAttackRate");
        if (def.guardianAttackRate == 0) {
            def.guardianAttackRate = getInt(row, "guardianActionRate");
        }
        def.targeted = getBool(row, "targeted");

        if (row.contains("combinesWith") && row["combinesWith"].is_array()) {
            for (const auto& v : row["combinesWith"]) {
                if (v.is_string()) def.combinesWith.push_back(v.get<std::string>());
            }
        }
        if (row.contains("defendsAgainst") && row["defendsAgainst"].is_array()) {
            for (const auto& v : row["defendsAgainst"]) {
                if (v.is_string()) def.defendsAgainst.push_back(v.get<std::string>());
            }
        }

        totalGiftRate_ += def.giftRate;
        models_.push_back(std::move(def));
    }
}

void ItemCatalog::applyItemOverride(int id, const nlohmann::json& data) {
    if (!data.is_object() || id < 1 || id > static_cast<int>(models_.size())) return;
    ItemDefinition& def = models_[id - 1];
    if (data.contains("name") && data["name"].is_string()) def.name = data["name"].get<std::string>();
    if (data.contains("imageName") && data["imageName"].is_string()) def.imageName = data["imageName"].get<std::string>();
    if (data.contains("category") && data["category"].is_string()) def.category = data["category"].get<std::string>();
    if (data.contains("element")) def.element = data["element"].is_string() ? data["element"].get<std::string>() : "";
    if (data.contains("atk")) def.attack = getInt(data, "atk", def.attack);
    if (data.contains("hitRate")) def.hitRate = getInt(data, "hitRate", def.hitRate);
    if (data.contains("def")) def.defense = getInt(data, "def", def.defense);
    if (data.contains("ability") && data["ability"].is_string()) def.ability = data["ability"].get<std::string>();
    if (data.contains("abilityValue")) def.abilityValue = getInt(data, "abilityValue", def.abilityValue);
    if (data.contains("price")) def.price = getInt(data, "price", def.price);
    if (data.contains("cost")) def.cost = getInt(data, "cost", def.cost);
    if (data.contains("giftRate")) {
        def.giftRate = getInt(data, "giftRate", def.giftRate);
        recalculateGiftRates();
    }
}

const ItemDefinition* ItemCatalog::findById(int id) const {
    if (id >= 1 && id <= static_cast<int>(models_.size())) {
        return &models_[id - 1];
    }
    return nullptr;
}

const ItemDefinition* ItemCatalog::findByIndex(int index) const {
    if (index >= 0 && index < static_cast<int>(models_.size())) {
        return &models_[index];
    }
    return nullptr;
}

const ItemDefinition& ItemCatalog::requireModel(int id) const {
    const auto* m = findById(id);
    if (!m) throw std::out_of_range("Invalid item model id: " + std::to_string(id));
    return *m;
}

} // namespace gf
