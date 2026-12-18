#include "domain/FailoverStrategy.h"

#include <algorithm>
#include <cstddef>
#include <utility>

#include "domain/CoolingZone.h"

namespace cooling {
namespace {

constexpr double kEpsilonKw = 1e-9;

void addTransfer(std::vector<FailoverTransfer>& plan, CoolingZone* target, double loadKw) {
    for (FailoverTransfer& existing : plan) {
        if (existing.target == target) {
            existing.loadKw += loadKw;
            return;
        }
    }
    plan.push_back({target, loadKw});
}

}  // namespace

std::vector<FailoverTransfer> NearestZoneFailoverStrategy::planRedistribution(
    const CoolingZone& source, double loadKw, const std::vector<CoolingZone*>& zones) {
    std::size_t sourceIndex = 0;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (zones[i] == &source) {
            sourceIndex = i;
        }
    }

    std::vector<std::pair<std::size_t, CoolingZone*>> others;
    for (std::size_t i = 0; i < zones.size(); ++i) {
        if (zones[i] != &source) {
            const std::size_t distance = i > sourceIndex ? i - sourceIndex : sourceIndex - i;
            others.emplace_back(distance, zones[i]);
        }
    }
    std::stable_sort(others.begin(), others.end(),
                     [](const auto& a, const auto& b) { return a.first < b.first; });

    std::vector<FailoverTransfer> plan;
    double remaining = loadKw;
    for (const auto& entry : others) {
        if (remaining <= kEpsilonKw) {
            break;
        }
        const double spare = entry.second->spareCapacityKw();
        if (spare > 0.0) {
            const double give = std::min(spare, remaining);
            addTransfer(plan, entry.second, give);
            remaining -= give;
        }
    }
    if (remaining > kEpsilonKw && !others.empty()) {
        addTransfer(plan, others.front().second, remaining);
    }
    return plan;
}

std::vector<FailoverTransfer> CapacityWeightedFailoverStrategy::planRedistribution(
    const CoolingZone& source, double loadKw, const std::vector<CoolingZone*>& zones) {
    std::vector<CoolingZone*> others;
    for (CoolingZone* zone : zones) {
        if (zone != &source) {
            others.push_back(zone);
        }
    }
    if (others.empty()) {
        return {};
    }

    double totalSpare = 0.0;
    for (const CoolingZone* zone : others) {
        totalSpare += zone->spareCapacityKw();
    }

    CoolingZone* roomiest = *std::max_element(
        others.begin(), others.end(), [](const CoolingZone* a, const CoolingZone* b) {
            return a->spareCapacityKw() < b->spareCapacityKw();
        });

    std::vector<FailoverTransfer> plan;
    if (totalSpare <= kEpsilonKw) {
        addTransfer(plan, roomiest, loadKw);
        return plan;
    }

    const double placeable = std::min(loadKw, totalSpare);
    for (CoolingZone* zone : others) {
        const double spare = zone->spareCapacityKw();
        if (spare > 0.0) {
            addTransfer(plan, zone, placeable * spare / totalSpare);
        }
    }
    if (loadKw - placeable > kEpsilonKw) {
        addTransfer(plan, roomiest, loadKw - placeable);
    }
    return plan;
}

}  // namespace cooling
