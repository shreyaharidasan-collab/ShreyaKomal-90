#pragma once

#include <memory>
#include <optional>
#include <string>
#include <vector>

#include "domain/ComputeRack.h"
#include "domain/CoolingUnit.h"
#include "domain/IncidentEvent.h"
#include "domain/Types.h"
#include "domain/ZoneLifecycle.h"

namespace cooling {

class ThrottlingPolicy;

struct ZoneConfig {
    double warningThresholdC = 30.0;
    double criticalThresholdC = 35.0;
    double setpointC = 22.0;
    double warningWindowS = 3.0;   // how long above warning before Normal -> Warning
    double breachWindowS = 8.0;    // how long above critical before escalating (BR1)
    double recoveryWindowS = 10.0; // how long below warning before returning to Normal (BR4)
    double thermalMassKjPerC = 60.0;
    double leakKwPerC = 0.5;
    double throttleFactor = 0.6;   // a throttled rack produces 60% of its normal heat
    double sensorFallbackMarginC = 9.0;
};

// Everything about a zone that changes while the simulation runs; used to save and restore it.
struct ZoneRuntimeState {
    ZoneState state = ZoneState::Normal;
    double temperatureC = 0.0;
    double observedC = 0.0;
    double lastSafeC = 0.0;
    bool sensorDegraded = false;
    double migratedInKw = 0.0;
    double migratedOutKw = 0.0;
    bool failoverPending = false;
    std::optional<double> warnSince;
    std::optional<double> critSince;
    std::optional<double> belowWarnSince;
};

// A cooling zone owns its racks and cooling units, tracks its temperature, and is the only
// thing that can change its own lifecycle state (DP3). State changes happen exclusively
// inside evaluateState(), through guarded transitions. Critical lasts one evaluation: the
// breach is confirmed, then the next evaluation applies throttling and moves to Throttled.
class CoolingZone final : public UnitObserver {
public:
    explicit CoolingZone(std::string id, ZoneConfig config = {});

    const std::string& id() const { return id_; }
    ZoneState state() const { return state_; }
    const ZoneConfig& config() const { return config_; }
    double throttleFactor() const { return config_.throttleFactor; }

    void addRack(std::unique_ptr<ComputeRack> rack);
    void addCoolingUnit(std::unique_ptr<CoolingUnit> unit);
    void setThrottlingPolicy(ThrottlingPolicy* policy);
    void attachUnitObserver(UnitObserver* observer);

    // Physics: moves the true temperature by one step of dtSeconds.
    void advanceThermal(double dtSeconds);

    // Lifecycle: consumes one sensor reading (empty = no valid reading) and returns every
    // incident that occurred, in order, for the caller to log.
    std::vector<IncidentEvent> evaluateState(std::optional<double> reading, double nowSeconds);

    // Failover bookkeeping. Returns true if the zone had spare capacity for the load (BR2).
    bool receiveFailoverLoad(double loadKw);
    void migrateOut(double loadKw);

    double trueTemperatureC() const { return temperatureC_; }
    double observedTemperatureC() const { return observedC_; }
    bool isSensorDegraded() const { return sensorDegraded_; }

    double heatLoadKw() const;
    double coolingCapacityKw() const;
    double spareCapacityKw() const;
    double heatDeficitKw() const;

    std::vector<ComputeRack*> racks();
    std::vector<const ComputeRack*> racks() const;
    std::size_t rackCount() const { return racks_.size(); }
    std::size_t throttledRackCount() const;
    const std::vector<std::unique_ptr<CoolingUnit>>& units() const { return units_; }
    CoolingUnit* findUnit(const std::string& unitId);
    bool hasFailedUnit() const;

    bool failoverPending() const { return failoverPending_; }
    void markFailoverHandled() { failoverPending_ = false; }

    // Undoes the mitigations of a failure once every unit in the zone is back in service.
    void releaseThrottling();
    void releaseFailoverLoad(double loadKw);  // load this zone had absorbed for another zone
    void reclaimLoad(double loadKw);          // load this zone had sent to another zone

    // Persistence: a plain copy of the runtime state, and the way back in.
    ZoneRuntimeState runtimeState() const;
    void restoreRuntimeState(const ZoneRuntimeState& runtime);

    // UnitObserver
    void onUnitFailed(const CoolingUnit& unit) override;
    void onUnitRepaired(const CoolingUnit& unit) override;

private:
    bool transitionTo(ZoneState next, double now, std::vector<IncidentEvent>& events);
    void applyThrottling(double now, std::vector<IncidentEvent>& events);
    IncidentEvent makeEvent(IncidentType type, double now, std::string description) const;

    std::string id_;
    ZoneConfig config_;
    ZoneState state_ = ZoneState::Normal;

    std::vector<std::unique_ptr<ComputeRack>> racks_;
    std::vector<std::unique_ptr<CoolingUnit>> units_;
    ThrottlingPolicy* policy_ = nullptr;

    double temperatureC_;
    double observedC_;
    double lastSafeC_;
    bool sensorDegraded_ = false;

    double migratedInKw_ = 0.0;
    double migratedOutKw_ = 0.0;
    bool failoverPending_ = false;

    std::optional<double> warnSince_;
    std::optional<double> critSince_;
    std::optional<double> belowWarnSince_;
};

}  // namespace cooling
