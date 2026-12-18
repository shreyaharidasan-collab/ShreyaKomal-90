#include "domain/CoolingUnit.h"

#include <algorithm>
#include <utility>

namespace cooling {

CoolingUnit::CoolingUnit(std::string id, std::string zoneId, double capacityKw)
    : id_(std::move(id)), zoneId_(std::move(zoneId)), capacityKw_(std::max(0.0, capacityKw)) {}

void CoolingUnit::addObserver(UnitObserver* observer) {
    if (observer != nullptr) {
        observers_.push_back(observer);
    }
}

void CoolingUnit::fail() {
    if (status_ == UnitStatus::Failed) {
        return;
    }
    status_ = UnitStatus::Failed;
    for (UnitObserver* observer : observers_) {
        observer->onUnitFailed(*this);
    }
}

bool CoolingUnit::repair(const MaintenanceRecord& record) {
    if (status_ != UnitStatus::Failed || record.unitId != id_) {
        return false;
    }
    status_ = UnitStatus::Repaired;
    for (UnitObserver* observer : observers_) {
        observer->onUnitRepaired(*this);
    }
    return true;
}

double CoolingUnit::outputAtEfficiency(double efficiency) const {
    return isOperational() ? capacityKw_ * efficiency : 0.0;
}

}  // namespace cooling
