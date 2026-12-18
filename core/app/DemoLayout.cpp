#include "app/DemoLayout.h"

#include "domain/DataCenterBuilder.h"

namespace cooling {

std::vector<ZoneSpecDto> demoLayoutSpec() {
    return {
        {"Zone-A",
         {{"ai_training", 0.9}, {"ai_training", 0.9}, {"standard", 0.8}, {"standard", 0.7}},
         {{"liquid", 30.0}, {"air", 20.0}}},
        {"Zone-B",
         {{"standard", 0.6}, {"standard", 0.6}, {"standard", 0.5}},
         {{"air", 25.0}, {"air", 25.0}}},
        {"Zone-C", {{"ai_training", 0.7}, {"standard", 0.6}}, {{"liquid", 30.0}}},
    };
}

std::unique_ptr<DataCenter> buildDemoDataCenter(IClock& clock, ITemperatureSensor& sensor) {
    DataCenterBuilder builder(clock, sensor);
    for (const ZoneSpecDto& zone : demoLayoutSpec()) {
        builder.addZone(zone.id);
        for (const RackSpecDto& rack : zone.racks) {
            builder.addRack(zone.id, rack.workloadType, rack.utilization);
        }
        for (const UnitSpecDto& unit : zone.units) {
            builder.addCoolingUnit(zone.id, unit.unitType, unit.capacityKw);
        }
    }
    return builder.build();
}

}  // namespace cooling
