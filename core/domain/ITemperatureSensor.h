#pragma once

#include <optional>
#include <string>

namespace cooling {

// External boundary (DP7). An empty optional means the sensor gave no valid reading.
class ITemperatureSensor {
public:
    virtual ~ITemperatureSensor() = default;
    virtual std::optional<double> read(const std::string& zoneId) = 0;
};

}  // namespace cooling
