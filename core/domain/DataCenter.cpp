#include "domain/DataCenter.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <stdexcept>
#include <iomanip>
#include <sstream>
#include <utility>

#include "domain/CoolingUnitFactory.h"
#include "domain/PolicyCatalog.h"
#include "domain/WorkloadFactory.h"

namespace cooling {
namespace {

// Extra load moved beyond the bare deficit so the source zone actually cools down.
constexpr double kFailoverHeadroomKw = 1.0;

std::string fixed1(double value) {
    std::ostringstream out;
    out << std::fixed << std::setprecision(1) << value;
    return out.str();
}

}  // namespace

DataCenter::DataCenter(IClock& clock, ITemperatureSensor& sensor,
                       std::unique_ptr<ThrottlingPolicy> policy,
                       std::unique_ptr<FailoverStrategy> failover)
    : clock_(clock),
      sensor_(sensor),
      policy_(std::move(policy)),
      failover_(std::move(failover)),
      recorder_(log_, clock) {}

CoolingZone& DataCenter::addZone(std::unique_ptr<CoolingZone> zone) {
    zone->setThrottlingPolicy(policy_.get());
    zone->attachUnitObserver(&recorder_);
    zones_.push_back(std::move(zone));
    return *zones_.back();
}

void DataCenter::tick(double dtSeconds) {
    const double now = clock_.nowSeconds();

    for (auto& zone : zones_) {
        zone->advanceThermal(dtSeconds);
    }

    for (auto& zone : zones_) {
        for (const IncidentEvent& event : zone->evaluateState(sensor_.read(zone->id()), now)) {
            log_.record(event);
        }
        if (zone->state() == ZoneState::Throttled && zone->failoverPending()) {
            runFailover(*zone, now);
        }
    }
}

bool DataCenter::failUnit(const std::string& zoneId, const std::string& unitId) {
    CoolingZone* zone = mutableZone(zoneId);
    CoolingUnit* unit = zone != nullptr ? zone->findUnit(unitId) : nullptr;
    if (unit == nullptr || !unit->isOperational()) {
        return false;
    }
    unit->fail();
    return true;
}

bool DataCenter::logMaintenanceCompletion(const std::string& zoneId, const std::string& unitId,
                                          const std::string& technician) {
    CoolingZone* zone = mutableZone(zoneId);
    CoolingUnit* unit = zone != nullptr ? zone->findUnit(unitId) : nullptr;
    if (unit == nullptr || unit->status() != UnitStatus::Failed || technician.empty()) {
        return false;
    }
    maintenance_.erase(std::remove_if(maintenance_.begin(), maintenance_.end(),
                                      [&unitId](const MaintenanceRecord& r) { return r.unitId == unitId; }),
                       maintenance_.end());
    maintenance_.push_back({unitId, technician, clock_.nowSeconds()});
    return true;
}

bool DataCenter::hasMaintenanceRecord(const std::string& unitId) const {
    return std::any_of(maintenance_.begin(), maintenance_.end(),
                       [&unitId](const MaintenanceRecord& r) { return r.unitId == unitId; });
}

RepairOutcome DataCenter::repairUnit(const std::string& zoneId, const std::string& unitId) {
    CoolingZone* zone = mutableZone(zoneId);
    CoolingUnit* unit = zone != nullptr ? zone->findUnit(unitId) : nullptr;
    if (unit == nullptr) {
        return RepairOutcome::UnknownUnit;
    }
    if (unit->status() != UnitStatus::Failed) {
        return RepairOutcome::NotFailed;
    }
    auto record = std::find_if(maintenance_.begin(), maintenance_.end(),
                               [&unitId](const MaintenanceRecord& r) { return r.unitId == unitId; });
    if (record == maintenance_.end() || !unit->repair(*record)) {
        return RepairOutcome::NoMaintenanceRecord;
    }
    maintenance_.erase(record);
    if (!zone->hasFailedUnit()) {
        releaseMitigations(*zone, clock_.nowSeconds());
    }
    return RepairOutcome::Repaired;
}

void DataCenter::releaseMitigations(CoolingZone& zone, double now) {
    const std::size_t throttled = zone.throttledRackCount();
    zone.releaseThrottling();

    std::size_t returned = 0;
    for (auto it = transfers_.begin(); it != transfers_.end();) {
        if (it->sourceZoneId != zone.id()) {
            ++it;
            continue;
        }
        if (CoolingZone* target = mutableZone(it->targetZoneId)) {
            target->releaseFailoverLoad(it->loadKw);
        }
        zone.reclaimLoad(it->loadKw);
        ++returned;
        it = transfers_.erase(it);
    }
    if (throttled > 0 || returned > 0) {
        log_.record({IncidentType::MitigationReleased, now, zone.id(),
                     "Released throttling on " + std::to_string(throttled) + " rack(s) and took back " +
                         std::to_string(returned) + " moved load(s) after repair"});
    }
}

DataCenterSnapshot DataCenter::snapshot() const {
    DataCenterSnapshot data;
    data.nowSeconds = clock_.nowSeconds();
    data.throttlingPolicy = policy_->name();
    data.failoverStrategy = failover_->name();
    for (const auto& zone : zones_) {
        ZoneData zoneData{zone->id(), zone->config(), zone->runtimeState(), {}, {}};
        for (const ComputeRack* rack : static_cast<const CoolingZone&>(*zone).racks()) {
            zoneData.racks.push_back({rack->id(), rack->workload().typeName(),
                                      rack->workload().utilization(), rack->throttleFactor()});
        }
        for (const auto& unit : zone->units()) {
            zoneData.units.push_back({unit->id(), unit->typeName(), unit->capacityKw(), unit->status()});
        }
        data.zones.push_back(std::move(zoneData));
    }
    data.transfers = transfers_;
    for (const MaintenanceRecord& record : maintenance_) {
        data.maintenance.push_back({record.unitId, record.technician, record.completedAtSeconds});
    }
    data.incidents = log_.events();
    return data;
}

void DataCenter::restore(const DataCenterSnapshot& data) {
    auto require = [](bool condition, const std::string& message) {
        if (!condition) {
            throw std::invalid_argument(message);
        }
    };
    auto finite = [](double v) { return std::isfinite(v); };

    require(data.version == kSnapshotVersion, "Unsupported save file version " + std::to_string(data.version));
    require(!data.zones.empty(), "The saved data center has no zones");
    require(finite(data.nowSeconds) && data.nowSeconds >= 0.0, "Invalid saved time");

    // Everything is built into locals first, so a bad snapshot leaves this object untouched.
    std::unique_ptr<ThrottlingPolicy> policy = PolicyCatalog::createThrottlingPolicy(data.throttlingPolicy);
    std::unique_ptr<FailoverStrategy> failover = PolicyCatalog::createFailoverStrategy(data.failoverStrategy);

    std::set<std::string> zoneIds;
    std::set<std::string> unitIds;
    std::vector<std::unique_ptr<CoolingZone>> zones;
    for (const ZoneData& zoneData : data.zones) {
        require(!zoneData.id.empty() && zoneIds.insert(zoneData.id).second, "Duplicate or empty zone id");
        require(!zoneData.units.empty(), "Zone " + zoneData.id + " has no cooling unit");
        const ZoneConfig& cfg = zoneData.config;
        require(finite(cfg.warningThresholdC) && finite(cfg.criticalThresholdC) &&
                    cfg.warningThresholdC < cfg.criticalThresholdC,
                "Invalid thresholds in zone " + zoneData.id);
        require(finite(zoneData.runtime.temperatureC) && finite(zoneData.runtime.observedC) &&
                    finite(zoneData.runtime.lastSafeC),
                "Invalid temperature in zone " + zoneData.id);

        auto zone = std::make_unique<CoolingZone>(zoneData.id, cfg);
        for (const RackData& rack : zoneData.racks) {
            require(rack.throttleFactor >= 0.0 && rack.throttleFactor <= 1.0,
                    "Invalid throttle factor on rack " + rack.id);
            auto created = std::make_unique<ComputeRack>(
                rack.id, WorkloadFactory::create(rack.workloadType, rack.utilization));
            created->throttle(rack.throttleFactor);
            zone->addRack(std::move(created));
        }
        for (const UnitData& unit : zoneData.units) {
            require(unitIds.insert(unit.id).second, "Duplicate cooling unit id " + unit.id);
            auto created = CoolingUnitFactory::create(unit.type, unit.id, zoneData.id, unit.capacityKw);
            created->restoreStatus(unit.status);
            zone->addCoolingUnit(std::move(created));
        }
        zone->restoreRuntimeState(zoneData.runtime);
        zones.push_back(std::move(zone));
    }
    for (const TransferData& transfer : data.transfers) {
        require(zoneIds.count(transfer.sourceZoneId) > 0 && zoneIds.count(transfer.targetZoneId) > 0 &&
                    finite(transfer.loadKw),
                "A saved failover refers to an unknown zone");
    }
    for (const MaintenanceData& record : data.maintenance) {
        require(unitIds.count(record.unitId) > 0, "A maintenance record refers to an unknown unit");
    }

    policy_ = std::move(policy);
    failover_ = std::move(failover);
    zones_.clear();
    for (auto& zone : zones) {
        addZone(std::move(zone));
    }
    transfers_ = data.transfers;
    maintenance_.clear();
    for (const MaintenanceData& record : data.maintenance) {
        maintenance_.push_back({record.unitId, record.technician, record.completedAtSeconds});
    }
    log_.replaceAll(data.incidents);
}

void DataCenter::setThrottlingPolicy(std::unique_ptr<ThrottlingPolicy> policy) {
    policy_ = std::move(policy);
    for (auto& zone : zones_) {
        zone->setThrottlingPolicy(policy_.get());
    }
}

void DataCenter::setFailoverStrategy(std::unique_ptr<FailoverStrategy> failover) {
    failover_ = std::move(failover);
}

const CoolingZone* DataCenter::findZone(const std::string& zoneId) const {
    for (const auto& zone : zones_) {
        if (zone->id() == zoneId) {
            return zone.get();
        }
    }
    return nullptr;
}

CoolingZone* DataCenter::mutableZone(const std::string& zoneId) {
    for (auto& zone : zones_) {
        if (zone->id() == zoneId) {
            return zone.get();
        }
    }
    return nullptr;
}

std::optional<double> DataCenter::trueTemperatureC(const std::string& zoneId) const {
    const CoolingZone* zone = findZone(zoneId);
    if (zone == nullptr) {
        return std::nullopt;
    }
    return zone->trueTemperatureC();
}

void DataCenter::runFailover(CoolingZone& source, double now) {
    source.markFailoverHandled();

    const double deficit = source.heatDeficitKw();
    if (deficit <= 0.0) {
        return;  // throttling alone was enough
    }
    const double loadKw = std::min(source.heatLoadKw(), deficit + kFailoverHeadroomKw);

    std::vector<CoolingZone*> allZones;
    for (auto& zone : zones_) {
        allZones.push_back(zone.get());
    }

    const std::vector<FailoverTransfer> plan = failover_->planRedistribution(source, loadKw, allZones);
    if (plan.empty()) {
        log_.record({IncidentType::CascadeEscalation, now, source.id(),
                     "No other zone available to absorb " + fixed1(loadKw) + " kW"});
        return;
    }

    for (const FailoverTransfer& transfer : plan) {
        source.migrateOut(transfer.loadKw);
        transfers_.push_back({source.id(), transfer.target->id(), transfer.loadKw});
        const bool hadRoom = transfer.target->receiveFailoverLoad(transfer.loadKw);
        log_.record({IncidentType::FailoverApplied, now, source.id(),
                     failover_->name() + " moved " + fixed1(transfer.loadKw) + " kW to " +
                         transfer.target->id()});
        if (!hadRoom) {
            log_.record({IncidentType::CascadeEscalation, now, transfer.target->id(),
                         "Received " + fixed1(transfer.loadKw) + " kW beyond spare capacity from " +
                             source.id() + "; zone may escalate"});
        }
    }
}

}  // namespace cooling
