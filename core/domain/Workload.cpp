#include "domain/Workload.h"

#include <algorithm>

namespace cooling {

Workload::Workload(double utilization) : utilization_(std::clamp(utilization, 0.0, 1.0)) {}

void Workload::setUtilization(double utilization) {
    utilization_ = std::clamp(utilization, 0.0, 1.0);
}

}  // namespace cooling
