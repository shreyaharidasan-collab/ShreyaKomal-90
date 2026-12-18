#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "Scenario.h"

using namespace cooling;

namespace {

void runFor(Scenario& s, int seconds) {
    for (int i = 0; i < seconds; ++i) {
        s.controller.step();
    }
}

}  // namespace

// ---- FR9 and BR5: a unit returns to service only after a maintenance record ---------------------------------

TEST(MaintenanceTest, RepairIsRefusedWithoutAMaintenanceRecord) {
    Scenario s;
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));

    EXPECT_EQ(s.dataCenter->repairUnit("Zone-A", "Zone-A-U1"), RepairOutcome::NoMaintenanceRecord);
    EXPECT_TRUE(s.dataCenter->findZone("Zone-A")->hasFailedUnit());
}

TEST(MaintenanceTest, RepairSucceedsOnceAfterTheRecordIsLogged) {
    Scenario s;
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
    ASSERT_TRUE(s.dataCenter->logMaintenanceCompletion("Zone-A", "Zone-A-U1", "Sam"));

    EXPECT_EQ(s.dataCenter->repairUnit("Zone-A", "Zone-A-U1"), RepairOutcome::Repaired);
    EXPECT_EQ(s.dataCenter->repairUnit("Zone-A", "Zone-A-U1"), RepairOutcome::NotFailed);
    EXPECT_EQ(s.countEvents(IncidentType::UnitRepaired), 1);
}

TEST(MaintenanceTest, RecordCannotBeLoggedForAWorkingOrUnknownUnitOrWithoutATechnician) {
    Scenario s;
    EXPECT_FALSE(s.dataCenter->logMaintenanceCompletion("Zone-A", "Zone-A-U1", "Sam"));  // not failed
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
    EXPECT_FALSE(s.dataCenter->logMaintenanceCompletion("Zone-A", "nope", "Sam"));
    EXPECT_FALSE(s.dataCenter->logMaintenanceCompletion("Zone-Q", "Zone-A-U1", "Sam"));
    EXPECT_FALSE(s.dataCenter->logMaintenanceCompletion("Zone-A", "Zone-A-U1", ""));
}

TEST(MaintenanceTest, RecordIsUsedUpByTheRepair) {
    Scenario s;
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
    ASSERT_TRUE(s.dataCenter->logMaintenanceCompletion("Zone-A", "Zone-A-U1", "Sam"));
    ASSERT_EQ(s.dataCenter->repairUnit("Zone-A", "Zone-A-U1"), RepairOutcome::Repaired);

    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));  // fails again later
    EXPECT_EQ(s.dataCenter->repairUnit("Zone-A", "Zone-A-U1"), RepairOutcome::NoMaintenanceRecord);
}

TEST(MaintenanceTest, RepairingTheLastFailedUnitReleasesThrottlingAndMovedLoad) {
    Scenario s;
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));
    runFor(s, 80);
    ASSERT_GT(s.dataCenter->findZone("Zone-A")->throttledRackCount(), 0u);
    ASSERT_FALSE(s.dataCenter->snapshot().transfers.empty());

    ASSERT_TRUE(s.controller.logMaintenance("Zone-A", "Zone-A-U1", "Sam").ok);
    ASSERT_TRUE(s.controller.resolveIncident("Zone-A", "Zone-A-U1").ok);

    EXPECT_EQ(s.dataCenter->findZone("Zone-A")->throttledRackCount(), 0u);
    EXPECT_TRUE(s.dataCenter->snapshot().transfers.empty());
    EXPECT_EQ(s.countEvents(IncidentType::MitigationReleased), 1);

    runFor(s, 120);
    EXPECT_EQ(s.dataCenter->findZone("Zone-A")->state(), ZoneState::Normal);
}

TEST(MaintenanceTest, ControllerExplainsWhyAnIncidentCannotBeResolved) {
    Scenario s;
    s.controller.triggerFailure("Zone-A", "Zone-A-U1");

    const OperationResult result = s.controller.resolveIncident("Zone-A", "Zone-A-U1");

    EXPECT_FALSE(result.ok);
    EXPECT_THAT(result.message, ::testing::HasSubstr("maintenance record"));
}

// ---- failure scenarios of DP9 ----------------------------------------------------------------------------------

TEST(FailureScenarioTest, EveryCoolingUnitFailingAtOnceDegradesGracefully) {
    Scenario s;
    for (const char* unit : {"Zone-A-U1", "Zone-A-U2", "Zone-B-U1", "Zone-B-U2", "Zone-C-U1"}) {
        const std::string id = unit;
        ASSERT_TRUE(s.controller.triggerFailure(id.substr(0, 6), id)) << id;
    }

    EXPECT_NO_THROW(runFor(s, 150));

    for (const ZoneSnapshot& zone : s.controller.zoneSnapshots()) {
        EXPECT_NE(zone.state, "Normal") << zone.id;
    }
    EXPECT_GE(s.countEvents(IncidentType::CascadeEscalation), 1);
}

TEST(FailureScenarioTest, FaultySensorNeverMakesAZoneLookSafe) {
    Scenario s;
    s.sensor.setFaulty("Zone-A", true);
    ASSERT_TRUE(s.controller.triggerFailure("Zone-A", "Zone-A-U1"));

    runFor(s, 60);

    const ZoneSnapshot zoneA = s.controller.zoneSnapshots().front();
    EXPECT_TRUE(zoneA.sensorDegraded);
    EXPECT_GE(zoneA.temperatureC, 30.0);  // the fallback is conservative, never a falsely low value
}
