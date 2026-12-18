#include "infra/SimulatedTemperatureSensor.h"

#include <utility>

namespace cooling {

SimulatedTemperatureSensor::SimulatedTemperatureSensor(unsigned seed) : random_(seed) {}

void SimulatedTemperatureSensor::setTruthSource(TruthSource source) {
    truthSource_ = std::move(source);
}

void SimulatedTemperatureSensor::setNoiseAmplitudeC(double amplitude) {
    noiseAmplitudeC_ = amplitude;
}

void SimulatedTemperatureSensor::setFaulty(const std::string& zoneId, bool faulty) {
    if (faulty) {
        faultyZones_.insert(zoneId);
    } else {
        faultyZones_.erase(zoneId);
    }
}

std::optional<double> SimulatedTemperatureSensor::read(const std::string& zoneId) {
    if (!truthSource_ || faultyZones_.count(zoneId) > 0) {
        return std::nullopt;
    }
    std::optional<double> truth = truthSource_(zoneId);
    if (!truth) {
        return std::nullopt;
    }
    if (noiseAmplitudeC_ > 0.0) {
        std::uniform_real_distribution<double> noise(-noiseAmplitudeC_, noiseAmplitudeC_);
        return *truth + noise(random_);
    }
    return truth;
}

}  // namespace cooling
