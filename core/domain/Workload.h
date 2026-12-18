#pragma once

#include <string>

namespace cooling {

// A unit of compute running on a rack. Subclasses differ only in how much heat they
// produce and whether they can be paused and resumed safely (BR3).
class Workload {
public:
    explicit Workload(double utilization);
    virtual ~Workload() = default;

    double utilization() const { return utilization_; }
    void setUtilization(double utilization);

    virtual double heatFactor() const = 0;
    virtual bool isCheckpointable() const = 0;
    virtual std::string typeName() const = 0;

private:
    double utilization_;
};

class AITrainingWorkload final : public Workload {
public:
    using Workload::Workload;
    double heatFactor() const override { return 1.5; }
    bool isCheckpointable() const override { return true; }
    std::string typeName() const override { return "ai_training"; }
};

class StandardWorkload final : public Workload {
public:
    using Workload::Workload;
    double heatFactor() const override { return 0.8; }
    bool isCheckpointable() const override { return false; }
    std::string typeName() const override { return "standard"; }
};

}  // namespace cooling
