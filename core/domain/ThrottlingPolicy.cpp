#include "domain/ThrottlingPolicy.h"

#include <algorithm>

#include "domain/ComputeRack.h"
#include "domain/CoolingZone.h"

namespace cooling {
namespace {

std::vector<ComputeRack*> unthrottledRacks(CoolingZone& zone) {
    std::vector<ComputeRack*> racks = zone.racks();
    racks.erase(std::remove_if(racks.begin(), racks.end(),
                               [](const ComputeRack* r) { return r->isThrottled(); }),
                racks.end());
    return racks;
}

}  // namespace

std::vector<ComputeRack*> LoadPriorityThrottlingPolicy::selectRacksToThrottle(CoolingZone& zone) {
    std::vector<ComputeRack*> candidates = unthrottledRacks(zone);

    std::stable_sort(candidates.begin(), candidates.end(),
                     [](const ComputeRack* a, const ComputeRack* b) {
                         const bool aSafe = a->workload().isCheckpointable();
                         const bool bSafe = b->workload().isCheckpointable();
                         if (aSafe != bSafe) {
                             return aSafe;
                         }
                         return a->heatGeneratedKw() > b->heatGeneratedKw();
                     });

    const double needed = zone.heatDeficitKw();
    const double savedPerKw = 1.0 - zone.throttleFactor();

    std::vector<ComputeRack*> selected;
    double saved = 0.0;
    for (ComputeRack* rack : candidates) {
        if (saved >= needed) {
            break;
        }
        selected.push_back(rack);
        saved += rack->heatGeneratedKw() * savedPerKw;
    }
    return selected;
}

std::vector<ComputeRack*> EvenThrottlingPolicy::selectRacksToThrottle(CoolingZone& zone) {
    if (zone.heatDeficitKw() <= 0.0) {
        return {};
    }
    return unthrottledRacks(zone);
}

}  // namespace cooling
