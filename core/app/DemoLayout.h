#pragma once

#include <memory>
#include <vector>

#include "app/Dto.h"
#include "domain/DataCenter.h"
#include "domain/IClock.h"
#include "domain/ITemperatureSensor.h"

namespace cooling {

// The fixed three-zone layout used at start-up and by "Reset to demo layout" (FR7).
std::vector<ZoneSpecDto> demoLayoutSpec();

std::unique_ptr<DataCenter> buildDemoDataCenter(IClock& clock, ITemperatureSensor& sensor);

}  // namespace cooling
