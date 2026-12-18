#pragma once

#include <string>
#include <vector>

namespace cooling {

class CoolingZone;

struct FailoverTransfer {
    CoolingZone* target;
    double loadKw;
};

// Strategy (behavioural): plans how a zone's excess heat load is spread over other zones (FR4).
// It only plans; DataCenter applies the plan and logs it, so strategies stay free of side effects.
class FailoverStrategy {
public:
    virtual ~FailoverStrategy() = default;
    virtual std::vector<FailoverTransfer> planRedistribution(
        const CoolingZone& source, double loadKw, const std::vector<CoolingZone*>& zones) = 0;
    virtual std::string name() const = 0;
};

// Fills the closest zones (by layout order) first. Any load that no zone has room for
// is pushed onto the closest zone, which will then escalate (BR2).
class NearestZoneFailoverStrategy final : public FailoverStrategy {
public:
    std::vector<FailoverTransfer> planRedistribution(
        const CoolingZone& source, double loadKw, const std::vector<CoolingZone*>& zones) override;
    std::string name() const override { return "Nearest zone"; }
};

// Splits the load across zones in proportion to their spare capacity. Any overflow goes
// to the zone with the most spare capacity.
class CapacityWeightedFailoverStrategy final : public FailoverStrategy {
public:
    std::vector<FailoverTransfer> planRedistribution(
        const CoolingZone& source, double loadKw, const std::vector<CoolingZone*>& zones) override;
    std::string name() const override { return "Capacity weighted"; }
};

}  // namespace cooling
