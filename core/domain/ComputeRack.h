#pragma once

#include <memory>
#include <string>

#include "domain/Workload.h"

namespace cooling {

// A rack holds one workload (composition, so the workload can change at runtime)
// and reports the heat it currently generates (FR1).
class ComputeRack {
public:
    static constexpr double kBasePowerKw = 10.0;

    ComputeRack(std::string id, std::unique_ptr<Workload> workload);

    const std::string& id() const { return id_; }
    const Workload& workload() const { return *workload_; }
    void setWorkload(std::unique_ptr<Workload> workload);

    double heatGeneratedKw() const;

    void throttle(double factor);
    void unthrottle() { throttleFactor_ = 1.0; }
    double throttleFactor() const { return throttleFactor_; }
    bool isThrottled() const { return throttleFactor_ < 1.0; }

private:
    std::string id_;
    std::unique_ptr<Workload> workload_;
    double throttleFactor_ = 1.0;
};

}  // namespace cooling
