#include "domain/ComputeRack.h"

#include <algorithm>
#include <utility>

namespace cooling {

ComputeRack::ComputeRack(std::string id, std::unique_ptr<Workload> workload)
    : id_(std::move(id)), workload_(std::move(workload)) {}

void ComputeRack::setWorkload(std::unique_ptr<Workload> workload) {
    workload_ = std::move(workload);
}

double ComputeRack::heatGeneratedKw() const {
    return kBasePowerKw * workload_->heatFactor() * workload_->utilization() * throttleFactor_;
}

void ComputeRack::throttle(double factor) {
    throttleFactor_ = std::clamp(factor, 0.0, 1.0);
}

}  // namespace cooling
