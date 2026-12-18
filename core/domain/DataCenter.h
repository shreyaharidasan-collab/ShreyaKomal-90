#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domain/CoolingZone.h"
#include "domain/FailoverStrategy.h"
#include "domain/IClock.h"
#include "domain/IncidentLog.h"
#include "domain/Snapshot.h"
#include "domain/ITemperatureSensor.h"
#include "domain/ThrottlingPolicy.h"
#include "domain/UnitIncidentRecorder.h"

namespace cooling {

enum class RepairOutcome { Repaired, UnknownUnit, NotFailed, NoMaintenanceRecord };

// Owns the zones and coordinates each simulation tick. Zones decide their own state;
// the data center only reads the sensor, logs what zones report, and runs failover.
class DataCenter {
public:
    DataCenter(IClock& clock, ITemperatureSensor& sensor, std::unique_ptr<ThrottlingPolicy> policy,
               std::unique_ptr<FailoverStrategy> failover);

    // Zones must be fully assembled (units added) before they are added here, so the
    // incident recorder can observe every unit.
    CoolingZone& addZone(std::unique_ptr<CoolingZone> zone);

    void tick(double dtSeconds);

    // Simulates a hardware failure (FR6). False if the zone/unit is unknown or already failed.
    bool failUnit(const std::string& zoneId, const std::string& unitId);

    // FR9: a technician logs a completed repair, and only then can the unit return to service (BR5).
    // False if the unit is unknown or is not failed.
    bool logMaintenanceCompletion(const std::string& zoneId, const std::string& unitId,
                                  const std::string& technician);
    bool hasMaintenanceRecord(const std::string& unitId) const;
    RepairOutcome repairUnit(const std::string& zoneId, const std::string& unitId);

    // DP8: a plain copy of the whole state, and the way back in. restore() throws
    // std::invalid_argument for a snapshot that is inconsistent and then changes nothing.
    DataCenterSnapshot snapshot() const;
    void restore(const DataCenterSnapshot& snapshot);

    void setThrottlingPolicy(std::unique_ptr<ThrottlingPolicy> policy);
    void setFailoverStrategy(std::unique_ptr<FailoverStrategy> failover);
    const ThrottlingPolicy& throttlingPolicy() const { return *policy_; }
    const FailoverStrategy& failoverStrategy() const { return *failover_; }

    const std::vector<std::unique_ptr<CoolingZone>>& zones() const { return zones_; }
    const CoolingZone* findZone(const std::string& zoneId) const;
    std::optional<double> trueTemperatureC(const std::string& zoneId) const;
    const IncidentLog& incidentLog() const { return log_; }

private:
    CoolingZone* mutableZone(const std::string& zoneId);
    void runFailover(CoolingZone& source, double now);
    void releaseMitigations(CoolingZone& zone, double now);

    IClock& clock_;
    ITemperatureSensor& sensor_;
    std::unique_ptr<ThrottlingPolicy> policy_;
    std::unique_ptr<FailoverStrategy> failover_;
    std::vector<std::unique_ptr<CoolingZone>> zones_;
    std::vector<TransferData> transfers_;
    std::vector<MaintenanceRecord> maintenance_;
    IncidentLog log_;
    UnitIncidentRecorder recorder_;
};

}  // namespace cooling
