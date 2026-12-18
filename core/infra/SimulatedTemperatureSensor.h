#pragma once

#include <functional>
#include <optional>
#include <random>
#include <set>
#include <string>

#include "domain/ITemperatureSensor.h"

namespace cooling {

// Simulated sensor: reports the "true" temperature supplied by a truth source, plus optional
// noise, and can be told to fail for a zone so degraded-sensor handling can be exercised.
class SimulatedTemperatureSensor final : public ITemperatureSensor {
public:
    using TruthSource = std::function<std::optional<double>(const std::string& zoneId)>;

    explicit SimulatedTemperatureSensor(unsigned seed = 1);

    void setTruthSource(TruthSource source);
    void setNoiseAmplitudeC(double amplitude);
    void setFaulty(const std::string& zoneId, bool faulty);

    std::optional<double> read(const std::string& zoneId) override;

private:
    TruthSource truthSource_;
    double noiseAmplitudeC_ = 0.0;
    std::set<std::string> faultyZones_;
    std::mt19937 random_;
};

}  // namespace cooling
