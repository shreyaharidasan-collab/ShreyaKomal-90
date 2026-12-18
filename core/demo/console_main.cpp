// Console demo of the core: runs the cooling-unit failure scenario without Qt.

#include <cstddef>
#include <iomanip>
#include <iostream>

#include "app/DemoLayout.h"
#include "app/IncidentQueryService.h"
#include "app/SimulationController.h"
#include "infra/SimulatedClock.h"
#include "infra/SimulatedTemperatureSensor.h"

int main() {
    using namespace cooling;

    SimulatedClock clock;
    SimulatedTemperatureSensor sensor;
    auto dataCenter = buildDemoDataCenter(clock, sensor);
    sensor.setTruthSource([&dataCenter](const std::string& zoneId) { return dataCenter->trueTemperatureC(zoneId); });

    SimulationController controller(*dataCenter, clock);
    IncidentQueryService incidents(*dataCenter);

    constexpr int kTotalTicks = 240;
    constexpr int kFailureTick = 5;
    std::size_t printedEvents = 0;

    std::cout << std::fixed << std::setprecision(1);
    for (int tick = 1; tick <= kTotalTicks; ++tick) {
        if (tick == kFailureTick) {
            controller.triggerFailure("Zone-A", "Zone-A-U1");
        }
        controller.step();

        const auto rows = incidents.history();
        for (; printedEvents < rows.size(); ++printedEvents) {
            const IncidentRow& row = rows[printedEvents];
            std::cout << "[t=" << std::setw(5) << row.timestampSeconds << "s] " << row.zoneId << ": "
                      << row.type << " - " << row.description << "\n";
        }

        if (tick % 20 == 0) {
            std::cout << "--- t=" << controller.elapsedSeconds() << "s";
            for (const ZoneSnapshot& zone : controller.zoneSnapshots()) {
                std::cout << " | " << zone.id << " " << zone.state << " " << zone.temperatureC << "C "
                          << zone.heatKw << "/" << zone.coolingKw << "kW";
            }
            std::cout << "\n";
        }
    }
    return 0;
}
