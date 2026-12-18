#pragma once

#include "domain/IClock.h"

namespace cooling {

// Simulated time that only moves when the simulation advances it.
class SimulatedClock final : public ISimulationClock {
public:
    double nowSeconds() const override { return nowSeconds_; }
    void advance(double seconds) override { nowSeconds_ += seconds; }
    void setNow(double seconds) override { nowSeconds_ = seconds; }

private:
    double nowSeconds_ = 0.0;
};

}  // namespace cooling
