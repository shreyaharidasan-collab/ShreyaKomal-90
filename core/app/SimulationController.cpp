#include "app/SimulationController.h"

#include <stdexcept>

#include <cmath>

#include "domain/CoolingUnitFactory.h"
#include "domain/PolicyCatalog.h"
#include "domain/WorkloadFactory.h"

namespace cooling {

SimulationController::SimulationController(DataCenter& dataCenter, ISimulationClock& clock,
                                           double tickSeconds)
    : dataCenter_(dataCenter), clock_(clock), tickSeconds_(tickSeconds) {}

void SimulationController::step() {
    clock_.advance(tickSeconds_);
    dataCenter_.tick(tickSeconds_);
}

double SimulationController::elapsedSeconds() const {
    return clock_.nowSeconds();
}

bool SimulationController::triggerFailure(const std::string& zoneId, const std::string& unitId) {
    return dataCenter_.failUnit(zoneId, unitId);
}

std::vector<std::string> SimulationController::throttlingPolicyNames() const {
    return PolicyCatalog::throttlingPolicyNames();
}

std::vector<std::string> SimulationController::failoverStrategyNames() const {
    return PolicyCatalog::failoverStrategyNames();
}

std::string SimulationController::currentThrottlingPolicy() const {
    return dataCenter_.throttlingPolicy().name();
}

std::string SimulationController::currentFailoverStrategy() const {
    return dataCenter_.failoverStrategy().name();
}

OperationResult SimulationController::selectThrottlingPolicy(const std::string& name) {
    try {
        dataCenter_.setThrottlingPolicy(PolicyCatalog::createThrottlingPolicy(name));
    } catch (const std::invalid_argument& error) {
        return {false, error.what()};
    }
    return {true, "Throttling policy is now: " + name};
}

OperationResult SimulationController::selectFailoverStrategy(const std::string& name) {
    try {
        dataCenter_.setFailoverStrategy(PolicyCatalog::createFailoverStrategy(name));
    } catch (const std::invalid_argument& error) {
        return {false, error.what()};
    }
    return {true, "Failover strategy is now: " + name};
}

std::vector<std::string> SimulationController::failedUnitIds(const std::string& zoneId) const {
    std::vector<std::string> ids;
    if (const CoolingZone* zone = dataCenter_.findZone(zoneId)) {
        for (const auto& unit : zone->units()) {
            if (unit->status() == UnitStatus::Failed) {
                ids.push_back(unit->id());
            }
        }
    }
    return ids;
}

OperationResult SimulationController::logMaintenance(const std::string& zoneId, const std::string& unitId,
                                                     const std::string& technician) {
    if (technician.empty()) {
        return {false, "Enter the technician's name before logging a repair."};
    }
    if (!dataCenter_.logMaintenanceCompletion(zoneId, unitId, technician)) {
        return {false, unitId + " is not a failed unit, so there is nothing to log."};
    }
    return {true, "Maintenance record for " + unitId + " logged by " + technician + "."};
}

OperationResult SimulationController::resolveIncident(const std::string& zoneId, const std::string& unitId) {
    switch (dataCenter_.repairUnit(zoneId, unitId)) {
        case RepairOutcome::Repaired:
            return {true, unitId + " is back in service."};
        case RepairOutcome::NoMaintenanceRecord:
            return {false, "Log a maintenance record for " + unitId + " before resolving the incident."};
        case RepairOutcome::NotFailed:
            return {false, unitId + " has not failed."};
        case RepairOutcome::UnknownUnit:
            break;
    }
    return {false, "Unknown unit " + unitId + "."};
}

OperationResult SimulationController::saveState(IDataStore& store) const {
    try {
        store.save(dataCenter_.snapshot());
    } catch (const StoreError& error) {
        return {false, std::string("Save failed: ") + error.what()};
    }
    return {true, "State saved."};
}

OperationResult SimulationController::loadState(IDataStore& store) {
    try {
        const DataCenterSnapshot snapshot = store.load();
        dataCenter_.restore(snapshot);
        clock_.setNow(snapshot.nowSeconds);
    } catch (const StoreError& error) {
        return {false, std::string("Load failed, the current state was kept: ") + error.what()};
    } catch (const std::invalid_argument& error) {
        return {false, std::string("Load failed, the current state was kept: ") + error.what()};
    }
    return {true, "State loaded."};
}

std::vector<ZoneSpecDto> SimulationController::currentLayout() const {
    std::vector<ZoneSpecDto> layout;
    for (const ZoneData& zone : dataCenter_.snapshot().zones) {
        ZoneSpecDto spec{zone.id, {}, {}};
        for (const RackData& rack : zone.racks) {
            spec.racks.push_back({rack.workloadType, rack.utilization});
        }
        for (const UnitData& unit : zone.units) {
            spec.units.push_back({unit.type, unit.capacityKw});
        }
        layout.push_back(std::move(spec));
    }
    return layout;
}

std::vector<std::string> SimulationController::workloadTypeNames() const {
    return WorkloadFactory::registeredTypes();
}

std::vector<std::string> SimulationController::coolingUnitTypeNames() const {
    return CoolingUnitFactory::registeredTypes();
}

OperationResult SimulationController::applyLayout(const std::vector<ZoneSpecDto>& layout) {
    if (layout.empty()) {
        return {false, "The layout needs at least one zone."};
    }
    DataCenterSnapshot snapshot;
    snapshot.throttlingPolicy = dataCenter_.throttlingPolicy().name();
    snapshot.failoverStrategy = dataCenter_.failoverStrategy().name();

    for (const ZoneSpecDto& zone : layout) {
        if (zone.id.empty()) {
            return {false, "Every zone needs a name."};
        }
        ZoneData data;
        data.id = zone.id;
        data.runtime.temperatureC = data.config.setpointC;
        data.runtime.observedC = data.config.setpointC;
        data.runtime.lastSafeC = data.config.setpointC;
        int number = 1;
        for (const RackSpecDto& rack : zone.racks) {
            if (!(rack.utilization >= 0.0 && rack.utilization <= 1.0)) {
                return {false, "Rack utilization in " + zone.id + " must be between 0 and 1."};
            }
            data.racks.push_back({zone.id + "-R" + std::to_string(number++), rack.workloadType,
                                  rack.utilization, 1.0});
        }
        number = 1;
        for (const UnitSpecDto& unit : zone.units) {
            if (!(unit.capacityKw > 0.0) || !std::isfinite(unit.capacityKw)) {
                return {false, "Cooling capacity in " + zone.id + " must be more than 0 kW."};
            }
            data.units.push_back({zone.id + "-U" + std::to_string(number++), unit.unitType,
                                  unit.capacityKw, UnitStatus::Active});
        }
        snapshot.zones.push_back(std::move(data));
    }

    try {
        dataCenter_.restore(snapshot);  // validates everything; the old layout is kept on failure
    } catch (const std::invalid_argument& error) {
        return {false, std::string("Layout not applied: ") + error.what()};
    }
    clock_.setNow(0.0);
    return {true, "Layout applied. The simulation restarted at time 0."};
}

std::vector<FailedUnitRow> SimulationController::failedUnits() const {
    std::vector<FailedUnitRow> rows;
    for (const auto& zone : dataCenter_.zones()) {
        for (const auto& unit : zone->units()) {
            if (unit->status() == UnitStatus::Failed) {
                rows.push_back({zone->id(), unit->id(), dataCenter_.hasMaintenanceRecord(unit->id())});
            }
        }
    }
    return rows;
}

std::vector<std::string> SimulationController::activeUnitIds(const std::string& zoneId) const {
    std::vector<std::string> ids;
    if (const CoolingZone* zone = dataCenter_.findZone(zoneId)) {
        for (const auto& unit : zone->units()) {
            if (unit->isOperational()) {
                ids.push_back(unit->id());
            }
        }
    }
    return ids;
}

std::vector<ZoneSnapshot> SimulationController::zoneSnapshots() const {
    std::vector<ZoneSnapshot> snapshots;
    for (const auto& zone : dataCenter_.zones()) {
        std::size_t active = 0;
        for (const auto& unit : zone->units()) {
            if (unit->isOperational()) {
                ++active;
            }
        }
        snapshots.push_back({zone->id(), toString(zone->state()), zone->observedTemperatureC(),
                             zone->heatLoadKw(), zone->coolingCapacityKw(), active,
                             zone->units().size(), zone->throttledRackCount(), zone->rackCount(),
                             zone->isSensorDegraded()});
    }
    return snapshots;
}

}  // namespace cooling
