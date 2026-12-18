#pragma once

#include <string>

#include "domain/Types.h"

namespace cooling {

struct IncidentEvent {
    IncidentType type;
    double timestampSeconds;
    std::string zoneId;
    std::string description;
};

}  // namespace cooling
