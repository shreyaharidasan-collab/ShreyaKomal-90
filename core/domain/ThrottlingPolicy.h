#pragma once

#include <string>
#include <vector>

namespace cooling {

class ComputeRack;
class CoolingZone;

// Strategy (behavioural): decides which racks to throttle when a zone goes Critical (FR3).
class ThrottlingPolicy {
public:
    virtual ~ThrottlingPolicy() = default;
    virtual std::vector<ComputeRack*> selectRacksToThrottle(CoolingZone& zone) = 0;
    virtual std::string name() const = 0;
};

// Throttles checkpointable AI training racks before standard ones (BR3), hottest first,
// and stops as soon as the projected savings cover the zone's heat deficit.
class LoadPriorityThrottlingPolicy final : public ThrottlingPolicy {
public:
    std::vector<ComputeRack*> selectRacksToThrottle(CoolingZone& zone) override;
    std::string name() const override { return "Load priority"; }
};

// Throttles every rack that is not already throttled, ignoring workload type.
class EvenThrottlingPolicy final : public ThrottlingPolicy {
public:
    std::vector<ComputeRack*> selectRacksToThrottle(CoolingZone& zone) override;
    std::string name() const override { return "Even"; }
};

}  // namespace cooling
