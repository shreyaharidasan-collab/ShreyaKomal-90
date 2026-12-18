#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <stdexcept>

#include "app/DemoLayout.h"
#include "app/SimulationController.h"
#include "domain/DataCenterBuilder.h"
#include "infra/SimulatedClock.h"
#include "infra/SimulatedTemperatureSensor.h"
#include "Scenario.h"

using namespace cooling;


TEST(DataCenterTest, HealthyLayoutStaysNormal) {
    Scenario s;
    for (int i = 0; i < 60; ++i) {
        s.controller.step();
    }
    for (const auto& zone : s.controller.zoneSnapshots()) {
        EXPECT_EQ(zone.state, "Normal");
    }
    EXPECT_TRUE(s.dataCenter->incidentLog().events().empty());
}

TEST(DataCenterTest, UnitFailureTriggersThrottlingAndFailover) {
    Scenario s;
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
    for (int i = 0; i < 120; ++i) {
        s.controller.step();
    }
    EXPECT_EQ(s.countEvents(IncidentType::UnitFailed), 1);
    EXPECT_EQ(s.countEvents(IncidentType::ThrottlingApplied), 1);
    EXPECT_EQ(s.countEvents(IncidentType::FailoverApplied), 1);
    EXPECT_EQ(s.countEvents(IncidentType::CascadeEscalation), 0);
}

TEST(DataCenterTest, FailingUnknownOrAlreadyFailedUnitIsRejected) {
    Scenario s;
    EXPECT_FALSE(s.controller.triggerFailure("Zone-A", "nope"));
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
    EXPECT_FALSE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
}

TEST(DataCenterTest, NoSpareCapacityAnywhereLogsCascadeEscalation) {
    SimulatedClock clock;
    SimulatedTemperatureSensor sensor;
    DataCenterBuilder builder(clock, sensor);
    builder.addZone("A").addRack("A", "ai_training", 1.0).addRack("A", "ai_training", 1.0)
        .addCoolingUnit("A", "liquid", 20.0).addCoolingUnit("A", "liquid", 10.0);
    builder.addZone("B").addRack("B", "ai_training", 1.0).addRack("B", "ai_training", 1.0)
        .addCoolingUnit("B", "liquid", 31.0);
    auto dataCenter = builder.build();
    sensor.setTruthSource([&dataCenter](const std::string& id) { return dataCenter->trueTemperatureC(id); });
    SimulationController controller(*dataCenter, clock);

    ASSERT_TRUE(controller.triggerFailure("A", "A-U1"));
    for (int i = 0; i < 120; ++i) {
        controller.step();
    }
    const auto& events = dataCenter->incidentLog().events();
    EXPECT_TRUE(std::any_of(events.begin(), events.end(), [](const IncidentEvent& e) {
        return e.type == IncidentType::CascadeEscalation;
    }));
}

TEST(DataCenterTest, SensorFaultIsLoggedAsDegraded) {
    Scenario s;
    s.sensor.setFaulty("Zone-B", true);
    s.controller.step();
    EXPECT_EQ(s.countEvents(IncidentType::SensorDegraded), 1);
}

TEST(DataCenterBuilderTest, RejectsZoneWithoutCoolingUnit) {
    SimulatedClock clock;
    SimulatedTemperatureSensor sensor;
    DataCenterBuilder builder(clock, sensor);
    builder.addZone("A").addRack("A", "standard", 0.5);
    EXPECT_THROW(builder.build(), std::invalid_argument);
}

TEST(DataCenterBuilderTest, RejectsUnknownUnitType) {
    SimulatedClock clock;
    SimulatedTemperatureSensor sensor;
    DataCenterBuilder builder(clock, sensor);
    builder.addZone("A").addCoolingUnit("A", "steam", 10.0);
    EXPECT_THROW(builder.build(), std::invalid_argument);
}
