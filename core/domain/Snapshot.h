#pragma once

#include <string>
#include <vector>

#include "domain/CoolingZone.h"
#include "domain/IncidentEvent.h"
#include "domain/Types.h"

namespace cooling {

// A plain-data copy of the whole data center (DP8). It is the only thing that crosses the
// persistence boundary, so a store never needs to know any domain class.
inline constexpr int kSnapshotVersion = 1;

struct RackData {
    std::string id;
    std::string workloadType;
    double utilization = 0.0;
    double throttleFactor = 1.0;
};

struct UnitData {
    std::string id;
    std::string type;
    double capacityKw = 0.0;
    UnitStatus status = UnitStatus::Active;
};

struct ZoneData {
    std::string id;
    ZoneConfig config;
    ZoneRuntimeState runtime;
    std::vector<RackData> racks;
    std::vector<UnitData> units;
};

// Load one zone moved to another during a failover, kept so it can be returned after repair.
struct TransferData {
    std::string sourceZoneId;
    std::string targetZoneId;
    double loadKw = 0.0;
};

struct MaintenanceData {
    std::string unitId;
    std::string technician;
    double completedAtSeconds = 0.0;
};

struct DataCenterSnapshot {
    int version = kSnapshotVersion;
    double nowSeconds = 0.0;
    std::string throttlingPolicy;
    std::string failoverStrategy;
    std::vector<ZoneData> zones;
    std::vector<TransferData> transfers;
    std::vector<MaintenanceData> maintenance;
    std::vector<IncidentEvent> incidents;
};

}  // namespace cooling
