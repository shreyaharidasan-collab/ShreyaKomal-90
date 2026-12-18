#pragma once

#include <algorithm>
#include <memory>
#include <string>

#include "app/DemoLayout.h"
#include "app/SimulationController.h"
#include "infra/SimulatedClock.h"
#include "infra/SimulatedTemperatureSensor.h"

namespace cooling {

// The demo data center wired to a simulated clock and sensor, with a controller on top.
// Shared by the tests that need a whole running system rather than one class.
struct Scenario {
    Scenario() : dataCenter(buildDemoDataCenter(clock, sensor)), controller(*dataCenter, clock) {
        sensor.setTruthSource([this](const std::string& id) { return dataCenter->trueTemperatureC(id); });
    }

    int countEvents(IncidentType type) const {
        const auto& events = dataCenter->incidentLog().events();
        return static_cast<int>(std::count_if(events.begin(), events.end(),
                                              [type](const IncidentEvent& e) { return e.type == type; }));
    }

    SimulatedClock clock;
    SimulatedTemperatureSensor sensor;
    std::unique_ptr<DataCenter> dataCenter;
    SimulationController controller;
};


}  // namespace cooling
