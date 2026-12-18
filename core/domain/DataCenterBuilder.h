#pragma once

#include <memory>
#include <string>
#include <vector>

#include "domain/DataCenter.h"

namespace cooling {

// Builder (creational): assembles a valid DataCenter step by step from layout data,
// so callers never juggle a growing constructor or half-built zones.
class DataCenterBuilder {
public:
    DataCenterBuilder(IClock& clock, ITemperatureSensor& sensor);

    DataCenterBuilder& withThrottlingPolicy(std::unique_ptr<ThrottlingPolicy> policy);
    DataCenterBuilder& withFailoverStrategy(std::unique_ptr<FailoverStrategy> failover);

    DataCenterBuilder& addZone(const std::string& zoneId, ZoneConfig config = {});
    DataCenterBuilder& addRack(const std::string& zoneId, const std::string& workloadType,
                               double utilization);
    DataCenterBuilder& addCoolingUnit(const std::string& zoneId, const std::string& unitType,
                                      double capacityKw);

    // Throws std::invalid_argument if the layout is unusable (no zones, a zone without a cooling unit).
    std::unique_ptr<DataCenter> build();

private:
    struct RackSpec {
        std::string workloadType;
        double utilization;
    };
    struct UnitSpec {
        std::string unitType;
        double capacityKw;
    };
    struct ZoneSpec {
        std::string id;
        ZoneConfig config;
        std::vector<RackSpec> racks;
        std::vector<UnitSpec> units;
    };

    ZoneSpec& requireZone(const std::string& zoneId);

    IClock& clock_;
    ITemperatureSensor& sensor_;
    std::unique_ptr<ThrottlingPolicy> policy_;
    std::unique_ptr<FailoverStrategy> failover_;
    std::vector<ZoneSpec> zones_;
};

}  // namespace cooling
