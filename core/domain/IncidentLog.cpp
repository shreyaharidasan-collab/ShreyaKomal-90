#include "domain/IncidentLog.h"

#include <algorithm>
#include <iterator>
#include <utility>

namespace cooling {

void IncidentLog::record(IncidentEvent event) {
    events_.push_back(std::move(event));
}

const std::vector<IncidentEvent>& IncidentLog::events() const {
    return events_;
}

void IncidentLog::replaceAll(std::vector<IncidentEvent> events) {
    events_ = std::move(events);
}

std::vector<IncidentEvent> IncidentLog::historyForZone(const std::string& zoneId) const {
    std::vector<IncidentEvent> result;
    std::copy_if(events_.begin(), events_.end(), std::back_inserter(result),
                 [&zoneId](const IncidentEvent& e) { return e.zoneId == zoneId; });
    return result;
}

}  // namespace cooling
