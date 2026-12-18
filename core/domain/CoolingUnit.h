#pragma once

#include <string>
#include <vector>

#include "domain/Types.h"

namespace cooling {

class CoolingUnit;

// Written by a technician when a repair is finished; required before a unit
// returns to service (BR5 / FR9).
struct MaintenanceRecord {
    std::string unitId;
    std::string technician;
    double completedAtSeconds;
};

// Observer (behavioural): a unit announces status changes without knowing who listens (DP6).
class UnitObserver {
public:
    virtual ~UnitObserver() = default;
    virtual void onUnitFailed(const CoolingUnit& unit) = 0;
    virtual void onUnitRepaired(const CoolingUnit& unit) = 0;
};

class CoolingUnit {
public:
    CoolingUnit(std::string id, std::string zoneId, double capacityKw);
    virtual ~CoolingUnit() = default;

    const std::string& id() const { return id_; }
    const std::string& zoneId() const { return zoneId_; }
    double capacityKw() const { return capacityKw_; }
    UnitStatus status() const { return status_; }
    bool isOperational() const { return status_ != UnitStatus::Failed; }

    virtual double currentOutputKw() const = 0;
    virtual std::string typeName() const = 0;

    void addObserver(UnitObserver* observer);

    void fail();

    // Returns false (and changes nothing) unless the unit is failed and the record is for this unit.
    bool repair(const MaintenanceRecord& record);
    // Persistence only: puts a loaded unit back in its saved status without notifying observers.
    void restoreStatus(UnitStatus status) { status_ = status; }

protected:
    double outputAtEfficiency(double efficiency) const;

private:
    std::string id_;
    std::string zoneId_;
    double capacityKw_;
    UnitStatus status_ = UnitStatus::Active;
    std::vector<UnitObserver*> observers_;
};

// Liquid cooling removes its full rated capacity.
class LiquidCoolingUnit final : public CoolingUnit {
public:
    using CoolingUnit::CoolingUnit;
    double currentOutputKw() const override { return outputAtEfficiency(1.0); }
    std::string typeName() const override { return "liquid"; }
};

// Air cooling delivers less than its rated capacity at high load.
class AirCoolingUnit final : public CoolingUnit {
public:
    using CoolingUnit::CoolingUnit;
    double currentOutputKw() const override { return outputAtEfficiency(0.85); }
    std::string typeName() const override { return "air"; }
};

}  // namespace cooling
