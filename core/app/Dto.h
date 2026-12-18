#pragma once

#include <cstddef>
#include <string>
#include <vector>

namespace cooling {

// Plain value types handed to the UI so it never touches domain classes directly.

struct ZoneSnapshot {
    std::string id;
    std::string state;
    double temperatureC;
    double heatKw;
    double coolingKw;
    std::size_t activeUnits;
    std::size_t totalUnits;
    std::size_t throttledRacks;
    std::size_t totalRacks;
    bool sensorDegraded;
};

// A layout the operator edits (FR7): zones with their racks and cooling units, as plain data.
struct RackSpecDto {
    std::string workloadType;
    double utilization;
};

struct UnitSpecDto {
    std::string unitType;
    double capacityKw;
};

struct ZoneSpecDto {
    std::string id;
    std::vector<RackSpecDto> racks;
    std::vector<UnitSpecDto> units;
};

struct FailedUnitRow {
    std::string zoneId;
    std::string unitId;
    bool maintenanceLogged;
};

// What the UI shows after an operator action: whether it worked and a sentence for the user.
struct OperationResult {
    bool ok;
    std::string message;
};

struct IncidentRow {
    double timestampSeconds;
    std::string type;
    std::string zoneId;
    std::string description;
};

}  // namespace cooling
