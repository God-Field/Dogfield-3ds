#include "i18n.hpp"

namespace gf {

bool I18n::loadFromJson(const nlohmann::json& enJson, const nlohmann::json& activeJson) {
    if (enJson.contains("texts") && enJson["texts"].is_object()) {
        fallbackTexts_ = enJson["texts"];
    } else if (enJson.is_object()) {
        fallbackTexts_ = enJson;
    }
    if (activeJson.contains("texts") && activeJson["texts"].is_object()) {
        activeTexts_ = activeJson["texts"];
    } else if (activeJson.is_object()) {
        activeTexts_ = activeJson;
    } else {
        activeTexts_ = fallbackTexts_;
    }
    return true;
}

static std::string lookupSectionKey(const nlohmann::json& root, const std::string& section, const std::string& key) {
    auto sit = root.find(section);
    if (sit == root.end() || !sit->is_object()) return "";
    auto kit = sit->find(key);
    if (kit == sit->end() || !kit->is_string()) return "";
    return kit->get<std::string>();
}

bool I18n::has(const std::string& section, const std::string& key) const {
    return !lookupSectionKey(activeTexts_, section, key).empty() || !lookupSectionKey(fallbackTexts_, section, key).empty();
}

std::string I18n::text(const std::string& section, const std::string& key) const {
    std::string res = lookupSectionKey(activeTexts_, section, key);
    if (res.empty()) res = lookupSectionKey(fallbackTexts_, section, key);
    if (res.empty()) res = modText(langKey_, section, key);
    if (res.empty()) res = modText("en", section, key);
    return res.empty() ? key : res;
}

std::string I18n::modText(const std::string& language, const std::string& section, const std::string& key) const {
    for (const auto& languages : modTexts_) {
        const auto texts = languages.find(language);
        if (texts == languages.end()) continue;
        std::string found = lookupSectionKey(*texts, section, key);
        if (!found.empty()) return found;
    }
    return "";
}

std::string I18n::replaceFirst(const std::string& src, const std::string& token, const std::string& val) {
    size_t pos = src.find(token);
    if (pos == std::string::npos) return src;
    std::string out = src;
    out.replace(pos, token.size(), val);
    return out;
}

std::string I18n::formatAttackSummary(int atk, int hitRate, bool isPlus) const {
    if (isPlus) return replaceFirst(game("plusAtk"), "{{atk}}", std::to_string(atk));
    const std::string damage = replaceFirst(game("atk"), "{{atk}}", std::to_string(atk));
    return hitRate == 0 ? damage : replaceFirst(game("hitRate"), "{{hitRate}}", std::to_string(hitRate)) + damage;
}

} // namespace gf
