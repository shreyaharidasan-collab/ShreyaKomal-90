#pragma once

#include <string>

namespace cooling {

enum class ZoneState { Normal, Warning, Critical, Throttled, Recovering };

enum class UnitStatus { Active, Failed, Repaired };

enum class IncidentType {
    UnitFailed,
    UnitRepaired,
    StateTransition,
    ThrottlingApplied,
    FailoverApplied,
    CascadeEscalation,
    SensorDegraded,
    MitigationReleased
};

std::string toString(ZoneState state);
std::string toString(UnitStatus status);
std::string toString(IncidentType type);

}  // namespace cooling
