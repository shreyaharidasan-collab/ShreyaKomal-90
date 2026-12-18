#pragma once

#include <string>
#include <vector>

#include "domain/IncidentEvent.h"

namespace cooling {

// Append-only, queryable history of everything that happened (FR5).
class IncidentLog {
public:
    void record(IncidentEvent event);
    const std::vector<IncidentEvent>& events() const;
    // Persistence only: replaces the whole history with a loaded one.
    void replaceAll(std::vector<IncidentEvent> events);
    std::vector<IncidentEvent> historyForZone(const std::string& zoneId) const;

private:
    std::vector<IncidentEvent> events_;
};

}  // namespace cooling
