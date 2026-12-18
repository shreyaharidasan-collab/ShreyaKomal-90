#pragma once

#include <string>
#include <vector>

#include "app/Dto.h"
#include "domain/DataCenter.h"

namespace cooling {

// Read-only view of the incident history for the UI (FR5).
class IncidentQueryService {
public:
    explicit IncidentQueryService(const DataCenter& dataCenter);

    // An empty zoneId returns the whole history.
    std::vector<IncidentRow> history(const std::string& zoneId = "") const;
    std::vector<std::string> zoneIds() const;

private:
    const DataCenter& dataCenter_;
};

}  // namespace cooling
