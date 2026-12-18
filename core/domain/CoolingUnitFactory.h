#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "domain/CoolingUnit.h"

namespace cooling {

// Factory Method (creational): layout code names a unit type as data ("liquid", "air")
// and never instantiates a concrete CoolingUnit subclass itself.
class CoolingUnitFactory {
public:
    using Creator = std::function<std::unique_ptr<CoolingUnit>(
        const std::string& id, const std::string& zoneId, double capacityKw)>;

    static void registerType(const std::string& type, Creator creator);

    static std::vector<std::string> registeredTypes();

    // Throws std::invalid_argument for an unregistered type.
    static std::unique_ptr<CoolingUnit> create(const std::string& type, const std::string& id,
                                               const std::string& zoneId, double capacityKw);
};

}  // namespace cooling
