#include "app/IncidentQueryService.h"

namespace cooling {

IncidentQueryService::IncidentQueryService(const DataCenter& dataCenter) : dataCenter_(dataCenter) {}

std::vector<IncidentRow> IncidentQueryService::history(const std::string& zoneId) const {
    const IncidentLog& log = dataCenter_.incidentLog();
    const std::vector<IncidentEvent> events = zoneId.empty() ? log.events() : log.historyForZone(zoneId);

    std::vector<IncidentRow> rows;
    rows.reserve(events.size());
    for (const IncidentEvent& event : events) {
        rows.push_back({event.timestampSeconds, toString(event.type), event.zoneId, event.description});
    }
    return rows;
}

std::vector<std::string> IncidentQueryService::zoneIds() const {
    std::vector<std::string> ids;
    for (const auto& zone : dataCenter_.zones()) {
        ids.push_back(zone->id());
    }
    return ids;
}

}  // namespace cooling
