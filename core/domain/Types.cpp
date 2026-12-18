#include "domain/Types.h"

namespace cooling {

std::string toString(ZoneState state) {
    switch (state) {
        case ZoneState::Normal: return "Normal";
        case ZoneState::Warning: return "Warning";
        case ZoneState::Critical: return "Critical";
        case ZoneState::Throttled: return "Throttled";
        case ZoneState::Recovering: return "Recovering";
    }
    return "Unknown";
}

std::string toString(UnitStatus status) {
    switch (status) {
        case UnitStatus::Active: return "Active";
        case UnitStatus::Failed: return "Failed";
        case UnitStatus::Repaired: return "Repaired";
    }
    return "Unknown";
}

std::string toString(IncidentType type) {
    switch (type) {
        case IncidentType::UnitFailed: return "Unit failed";
        case IncidentType::UnitRepaired: return "Unit repaired";
        case IncidentType::StateTransition: return "State change";
        case IncidentType::ThrottlingApplied: return "Throttling applied";
        case IncidentType::FailoverApplied: return "Failover applied";
        case IncidentType::CascadeEscalation: return "Cascade escalation";
        case IncidentType::SensorDegraded: return "Sensor degraded";
        case IncidentType::MitigationReleased: return "Mitigation released";
    }
    return "Unknown";
}

}  // namespace cooling
