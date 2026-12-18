#pragma once

#include <string>
#include <vector>

#include "app/Dto.h"
#include "domain/DataCenter.h"
#include "domain/IClock.h"
#include "domain/IDataStore.h"

namespace cooling {

// Thin orchestration: advances time, injects failures, and exposes plain snapshots.
// It computes nothing itself; every rule lives in the domain.
class SimulationController {
public:
    SimulationController(DataCenter& dataCenter, ISimulationClock& clock, double tickSeconds = 1.0);

    void step();
    double elapsedSeconds() const;

    // FR6: operator-triggered failure. False if the unit is unknown or already failed.
    bool triggerFailure(const std::string& zoneId, const std::string& unitId);

    // FR10: the operator picks the policy and strategy by name (see PolicyCatalog).
    std::vector<std::string> throttlingPolicyNames() const;
    std::vector<std::string> failoverStrategyNames() const;
    std::string currentThrottlingPolicy() const;
    std::string currentFailoverStrategy() const;
    OperationResult selectThrottlingPolicy(const std::string& name);
    OperationResult selectFailoverStrategy(const std::string& name);

    // FR9: a technician logs the repair, then the incident is resolved.
    std::vector<std::string> failedUnitIds(const std::string& zoneId) const;
    OperationResult logMaintenance(const std::string& zoneId, const std::string& unitId,
                                   const std::string& technician);
    OperationResult resolveIncident(const std::string& zoneId, const std::string& unitId);

    // FR7: the operator edits the layout. Applying it starts a fresh simulation at time 0.
    std::vector<ZoneSpecDto> currentLayout() const;
    std::vector<std::string> workloadTypeNames() const;
    std::vector<std::string> coolingUnitTypeNames() const;
    OperationResult applyLayout(const std::vector<ZoneSpecDto>& layout);

    std::vector<FailedUnitRow> failedUnits() const;

    // FR8: the store is passed in, so the controller never knows where the data goes.
    OperationResult saveState(IDataStore& store) const;
    OperationResult loadState(IDataStore& store);

    std::vector<std::string> activeUnitIds(const std::string& zoneId) const;
    std::vector<ZoneSnapshot> zoneSnapshots() const;

private:
    DataCenter& dataCenter_;
    ISimulationClock& clock_;
    double tickSeconds_;
};

}  // namespace cooling
