#include "domain/CoolingZone.h"

#include <algorithm>
#include <iomanip>
#include <sstream>
#include <utility>

#include "domain/ThrottlingPolicy.h"
#include "domain/ZoneLifecycle.h"

namespace cooling {
namespace {

// Remembers when a condition first became true, and forgets it as soon as it stops holding.
void track(std::optional<double>& since, bool conditionHolds, double now) {
    if (!conditionHolds) {
        since.reset();
    } else if (!since) {
        since = now;
    }
}

bool sustained(const std::optional<double>& since, double windowSeconds, double now) {
    return since && now - *since >= windowSeconds;
}

std::string fixed1(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    return out.str();
}

}  // namespace

CoolingZone::CoolingZone(std::string id, ZoneConfig config)
    : id_(std::move(id)),
      config_(config),
      temperatureC_(config.setpointC),
      observedC_(config.setpointC),
      lastSafeC_(config.setpointC) {}

void CoolingZone::addRack(std::unique_ptr<ComputeRack> rack) {
    racks_.push_back(std::move(rack));
}

void CoolingZone::addCoolingUnit(std::unique_ptr<CoolingUnit> unit) {
    unit->addObserver(this);
    units_.push_back(std::move(unit));
}

void CoolingZone::setThrottlingPolicy(ThrottlingPolicy* policy) {
    policy_ = policy;
}

void CoolingZone::attachUnitObserver(UnitObserver* observer) {
    for (auto& unit : units_) {
        unit->addObserver(observer);
    }
}

void CoolingZone::advanceThermal(double dtSeconds) {
    const double leakKw = config_.leakKwPerC * (temperatureC_ - config_.setpointC);
    const double netKw = heatLoadKw() - coolingCapacityKw() - leakKw;
    temperatureC_ += netKw * dtSeconds / config_.thermalMassKjPerC;
    temperatureC_ = std::max(temperatureC_, config_.setpointC);
}

std::vector<IncidentEvent> CoolingZone::evaluateState(std::optional<double> reading,
                                                      double nowSeconds) {
    std::vector<IncidentEvent> events;

    double temperature;
    if (reading) {
        temperature = *reading;
        sensorDegraded_ = false;
        if (temperature < config_.warningThresholdC) {
            lastSafeC_ = temperature;
        }
    } else {
        // Never assume a missing reading means "cool": fall back to the last known safe
        // temperature plus a conservative margin.
        temperature = lastSafeC_ + config_.sensorFallbackMarginC;
        if (!sensorDegraded_) {
            sensorDegraded_ = true;
            events.push_back(makeEvent(IncidentType::SensorDegraded, nowSeconds,
                                       "No valid sensor reading; assuming " + fixed1(temperature) + " C"));
        }
    }
    observedC_ = temperature;

    track(warnSince_, temperature > config_.warningThresholdC, nowSeconds);
    track(critSince_, temperature > config_.criticalThresholdC, nowSeconds);
    track(belowWarnSince_, temperature < config_.warningThresholdC, nowSeconds);

    const ZoneSignals inputs{sustained(warnSince_, config_.warningWindowS, nowSeconds),
                              sustained(critSince_, config_.breachWindowS, nowSeconds),
                              sustained(belowWarnSince_, config_.recoveryWindowS, nowSeconds),
                              temperature < config_.criticalThresholdC};

    // The current state decides what the inputs mean (State pattern); the zone only carries
    // out the transitions it asks for.
    struct Step final : ZoneLifecycleContext {
        Step(CoolingZone& z, double t, std::vector<IncidentEvent>& e) : zone(z), now(t), events(e) {}
        void moveTo(ZoneState next) override { zone.transitionTo(next, now, events); }
        void applyThrottling() override { zone.applyThrottling(now, events); }
        CoolingZone& zone;
        double now;
        std::vector<IncidentEvent>& events;
    } step(*this, nowSeconds, events);

    ZoneLifecycleState::of(state_).evaluate(inputs, step);
    return events;
}

bool CoolingZone::receiveFailoverLoad(double loadKw) {
    const double spare = spareCapacityKw();
    migratedInKw_ += loadKw;
    return loadKw <= spare + 1e-9;
}

void CoolingZone::migrateOut(double loadKw) {
    migratedOutKw_ += loadKw;
}

double CoolingZone::heatLoadKw() const {
    double total = migratedInKw_ - migratedOutKw_;
    for (const auto& rack : racks_) {
        total += rack->heatGeneratedKw();
    }
    return std::max(total, 0.0);
}

double CoolingZone::coolingCapacityKw() const {
    double total = 0.0;
    for (const auto& unit : units_) {
        total += unit->currentOutputKw();
    }
    return total;
}

double CoolingZone::spareCapacityKw() const {
    return std::max(coolingCapacityKw() - heatLoadKw(), 0.0);
}

double CoolingZone::heatDeficitKw() const {
    return std::max(heatLoadKw() - coolingCapacityKw(), 0.0);
}

std::vector<ComputeRack*> CoolingZone::racks() {
    std::vector<ComputeRack*> result;
    result.reserve(racks_.size());
    for (auto& rack : racks_) {
        result.push_back(rack.get());
    }
    return result;
}

std::vector<const ComputeRack*> CoolingZone::racks() const {
    std::vector<const ComputeRack*> result;
    result.reserve(racks_.size());
    for (const auto& rack : racks_) {
        result.push_back(rack.get());
    }
    return result;
}

std::size_t CoolingZone::throttledRackCount() const {
    return static_cast<std::size_t>(std::count_if(
        racks_.begin(), racks_.end(), [](const auto& rack) { return rack->isThrottled(); }));
}

CoolingUnit* CoolingZone::findUnit(const std::string& unitId) {
    for (auto& unit : units_) {
        if (unit->id() == unitId) {
            return unit.get();
        }
    }
    return nullptr;
}

bool CoolingZone::hasFailedUnit() const {
    return std::any_of(units_.begin(), units_.end(),
                       [](const auto& unit) { return !unit->isOperational(); });
}

void CoolingZone::releaseThrottling() {
    for (auto& rack : racks_) {
        rack->unthrottle();
    }
}

void CoolingZone::releaseFailoverLoad(double loadKw) {
    migratedInKw_ = std::max(migratedInKw_ - loadKw, 0.0);
}

void CoolingZone::reclaimLoad(double loadKw) {
    migratedOutKw_ = std::max(migratedOutKw_ - loadKw, 0.0);
}

ZoneRuntimeState CoolingZone::runtimeState() const {
    return {state_,        temperatureC_,   observedC_,       lastSafeC_, sensorDegraded_,
            migratedInKw_, migratedOutKw_, failoverPending_, warnSince_, critSince_,
            belowWarnSince_};
}

void CoolingZone::restoreRuntimeState(const ZoneRuntimeState& runtime) {
    state_ = runtime.state;
    temperatureC_ = runtime.temperatureC;
    observedC_ = runtime.observedC;
    lastSafeC_ = runtime.lastSafeC;
    sensorDegraded_ = runtime.sensorDegraded;
    migratedInKw_ = runtime.migratedInKw;
    migratedOutKw_ = runtime.migratedOutKw;
    failoverPending_ = runtime.failoverPending;
    warnSince_ = runtime.warnSince;
    critSince_ = runtime.critSince;
    belowWarnSince_ = runtime.belowWarnSince;
}

void CoolingZone::onUnitFailed(const CoolingUnit&) {
    failoverPending_ = true;
}

void CoolingZone::onUnitRepaired(const CoolingUnit&) {
    failoverPending_ = hasFailedUnit();
}

bool CoolingZone::transitionTo(ZoneState next, double now, std::vector<IncidentEvent>& events) {
    if (!ZoneLifecycleState::of(state_).allowsTransitionTo(next)) {
        return false;
    }
    events.push_back(makeEvent(IncidentType::StateTransition, now,
                               toString(state_) + " -> " + toString(next)));
    state_ = next;
    if (next == ZoneState::Critical) {
        critSince_.reset();  // the breach has been acted on; a new one must be sustained afresh
    }
    return true;
}

void CoolingZone::applyThrottling(double now, std::vector<IncidentEvent>& events) {
    if (policy_ == nullptr) {
        return;
    }
    const double heatBefore = heatLoadKw();
    const std::vector<ComputeRack*> selected = policy_->selectRacksToThrottle(*this);
    if (selected.empty()) {
        return;
    }
    for (ComputeRack* rack : selected) {
        rack->throttle(config_.throttleFactor);
    }
    events.push_back(makeEvent(IncidentType::ThrottlingApplied, now,
                               policy_->name() + " policy throttled " + std::to_string(selected.size()) +
                                   " rack(s), heat " + fixed1(heatBefore) + " -> " +
                                   fixed1(heatLoadKw()) + " kW"));
}

IncidentEvent CoolingZone::makeEvent(IncidentType type, double now, std::string description) const {
    return {type, now, id_, std::move(description)};
}

}  // namespace cooling
