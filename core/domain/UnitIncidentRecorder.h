#pragma once

#include <sstream>

#include "domain/CoolingUnit.h"
#include "domain/IClock.h"
#include "domain/IncidentLog.h"

namespace cooling {

// Observer participant that turns unit status changes into timestamped log entries (FR5).
class UnitIncidentRecorder final : public UnitObserver {
public:
    UnitIncidentRecorder(IncidentLog& log, const IClock& clock) : log_(log), clock_(clock) {}

    void onUnitFailed(const CoolingUnit& unit) override {
        record(IncidentType::UnitFailed, unit, "failed");
    }

    void onUnitRepaired(const CoolingUnit& unit) override {
        record(IncidentType::UnitRepaired, unit, "returned to service after maintenance");
    }

private:
    void record(IncidentType type, const CoolingUnit& unit, const char* what) {
        std::ostringstream text;
        text << unit.typeName() << " cooling unit " << unit.id() << " (" << unit.capacityKw()
             << " kW rated) " << what;
        log_.record({type, clock_.nowSeconds(), unit.zoneId(), text.str()});
    }

    IncidentLog& log_;
    const IClock& clock_;
};

}  // namespace cooling
