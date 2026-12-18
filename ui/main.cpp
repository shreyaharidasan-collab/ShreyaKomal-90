// Composition root: the only place that wires concrete infrastructure into the core.

#include <QApplication>

#include <memory>
#include <string>

#include "MainWindow.h"
#include "app/DemoLayout.h"
#include "app/IncidentQueryService.h"
#include "app/SimulationController.h"
#include "infra/FileDataStore.h"
#include "infra/SimulatedClock.h"
#include "infra/SimulatedTemperatureSensor.h"

int main(int argc, char* argv[]) {
    QApplication application(argc, argv);

    cooling::SimulatedClock clock;
    cooling::SimulatedTemperatureSensor sensor;
    auto dataCenter = cooling::buildDemoDataCenter(clock, sensor);
    sensor.setTruthSource([&dataCenter](const std::string& zoneId) { return dataCenter->trueTemperatureC(zoneId); });

    cooling::SimulationController controller(*dataCenter, clock);
    cooling::IncidentQueryService incidents(*dataCenter);

    MainWindow window(controller, incidents, [](const std::string& path) -> std::unique_ptr<cooling::IDataStore> {
        return std::make_unique<cooling::FileDataStore>(path);
    });
    window.show();
    return application.exec();
}
