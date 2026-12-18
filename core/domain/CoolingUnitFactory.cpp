#include "domain/CoolingUnitFactory.h"

#include <map>
#include <stdexcept>
#include <utility>

namespace cooling {
namespace {

std::map<std::string, CoolingUnitFactory::Creator>& registry() {
    static std::map<std::string, CoolingUnitFactory::Creator> creators = {
        {"liquid",
         [](const std::string& id, const std::string& zone, double kw) {
             return std::unique_ptr<CoolingUnit>(std::make_unique<LiquidCoolingUnit>(id, zone, kw));
         }},
        {"air",
         [](const std::string& id, const std::string& zone, double kw) {
             return std::unique_ptr<CoolingUnit>(std::make_unique<AirCoolingUnit>(id, zone, kw));
         }},
    };
    return creators;
}

}  // namespace

void CoolingUnitFactory::registerType(const std::string& type, Creator creator) {
    registry()[type] = std::move(creator);
}

std::vector<std::string> CoolingUnitFactory::registeredTypes() {
    std::vector<std::string> types;
    for (const auto& entry : registry()) {
        types.push_back(entry.first);
    }
    return types;
}

std::unique_ptr<CoolingUnit> CoolingUnitFactory::create(const std::string& type, const std::string& id,
                                                        const std::string& zoneId, double capacityKw) {
    auto it = registry().find(type);
    if (it == registry().end()) {
        throw std::invalid_argument("Unknown cooling unit type: " + type);
    }
    return it->second(id, zoneId, capacityKw);
}

}  // namespace cooling
