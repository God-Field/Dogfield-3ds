#pragma once

#include <string>
#include <vector>
#include "types.hpp"
#include "json.hpp"

namespace gf {

class ItemCatalog {
public:
    void clear();
    void loadFromJson(const nlohmann::json& itemsArray);
    void applyItemOverride(int id, const nlohmann::json& data);

    const std::vector<ItemDefinition>& models() const { return models_; }
    size_t size() const { return models_.size(); }
    int totalGiftRate() const { return totalGiftRate_; }

    const ItemDefinition* findById(int id) const;
    const ItemDefinition* findByIndex(int index) const;
    const ItemDefinition& requireModel(int id) const;

private:
    std::vector<ItemDefinition> models_;
    int totalGiftRate_ = 0;
    void recalculateGiftRates();
};

} // namespace gf
