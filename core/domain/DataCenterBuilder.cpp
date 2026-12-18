#include "domain/DataCenterBuilder.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

#include "domain/CoolingUnitFactory.h"
#include "domain/WorkloadFactory.h"

namespace cooling {

DataCenterBuilder::DataCenterBuilder(IClock& clock, ITemperatureSensor& sensor)
    : clock_(clock), sensor_(sensor) {}

DataCenterBuilder& DataCenterBuilder::withThrottlingPolicy(std::unique_ptr<ThrottlingPolicy> policy) {
    policy_ = std::move(policy);
    return *this;
}

DataCenterBuilder& DataCenterBuilder::withFailoverStrategy(std::unique_ptr<FailoverStrategy> failover) {
    failover_ = std::move(failover);
    return *this;
}

DataCenterBuilder& DataCenterBuilder::addZone(const std::string& zoneId, ZoneConfig config) {
    const bool duplicate = std::any_of(zones_.begin(), zones_.end(),
                                       [&zoneId](const ZoneSpec& z) { return z.id == zoneId; });
    if (duplicate) {
        throw std::invalid_argument("Duplicate zone id: " + zoneId);
    }
    zones_.push_back({zoneId, config, {}, {}});
    return *this;
}

DataCenterBuilder& DataCenterBuilder::addRack(const std::string& zoneId, const std::string& workloadType,
                                              double utilization) {
    requireZone(zoneId).racks.push_back({workloadType, utilization});
    return *this;
}

DataCenterBuilder& DataCenterBuilder::addCoolingUnit(const std::string& zoneId,
                                                     const std::string& unitType, double capacityKw) {
    requireZone(zoneId).units.push_back({unitType, capacityKw});
    return *this;
}

std::unique_ptr<DataCenter> DataCenterBuilder::build() {
    if (zones_.empty()) {
        throw std::invalid_argument("A data center needs at least one zone");
    }
    for (const ZoneSpec& spec : zones_) {
        if (spec.units.empty()) {
            throw std::invalid_argument("Zone " + spec.id + " has no cooling unit");
        }
    }

    if (!policy_) {
        policy_ = std::make_unique<LoadPriorityThrottlingPolicy>();
    }
    if (!failover_) {
        failover_ = std::make_unique<NearestZoneFailoverStrategy>();
    }
    auto dataCenter = std::make_unique<DataCenter>(clock_, sensor_, std::move(policy_), std::move(failover_));

    for (const ZoneSpec& spec : zones_) {
        auto zone = std::make_unique<CoolingZone>(spec.id, spec.config);
        int rackNumber = 1;
        for (const RackSpec& rack : spec.racks) {
            zone->addRack(std::make_unique<ComputeRack>(
                spec.id + "-R" + std::to_string(rackNumber++),
                WorkloadFactory::create(rack.workloadType, rack.utilization)));
        }
        int unitNumber = 1;
        for (const UnitSpec& unit : spec.units) {
            zone->addCoolingUnit(CoolingUnitFactory::create(
                unit.unitType, spec.id + "-U" + std::to_string(unitNumber++), spec.id, unit.capacityKw));
        }
        dataCenter->addZone(std::move(zone));
    }
    return dataCenter;
}

DataCenterBuilder::ZoneSpec& DataCenterBuilder::requireZone(const std::string& zoneId) {
    auto it = std::find_if(zones_.begin(), zones_.end(),
                           [&zoneId](const ZoneSpec& z) { return z.id == zoneId; });
    if (it == zones_.end()) {
        throw std::invalid_argument("Unknown zone id: " + zoneId);
    }
    return *it;
}

}  // namespace cooling
