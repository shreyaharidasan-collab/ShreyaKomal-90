#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>

#include "Scenario.h"
#include "TestDoubles.h"
#include "app/DemoLayout.h"
#include "app/SimulationController.h"
#include "infra/SimulatedClock.h"
#include "infra/SimulatedTemperatureSensor.h"

using namespace cooling;
using ::testing::_;
using ::testing::AllOf;
using ::testing::AtLeast;
using ::testing::Field;
using ::testing::HasSubstr;
using ::testing::InSequence;
using ::testing::NiceMock;
using ::testing::Return;
using ::testing::SizeIs;
using ::testing::Throw;

// ---- the persistence boundary (DP7) is mocked ---------------------------------------------------------------

TEST(SimulationControllerStoreTest, SaveHandsOneCompleteSnapshotToTheStore) {
    Scenario s;
    MockDataStore store;
    EXPECT_CALL(store, save(AllOf(Field(&DataCenterSnapshot::version, kSnapshotVersion),
                                  Field(&DataCenterSnapshot::zones, SizeIs(3)),
                                  Field(&DataCenterSnapshot::throttlingPolicy, "Load priority"))))
        .Times(1);
    EXPECT_CALL(store, load()).Times(0);

    const OperationResult result = s.controller.saveState(store);

    EXPECT_TRUE(result.ok);
}

TEST(SimulationControllerStoreTest, SaveFailureIsReportedToTheUser) {
    Scenario s;
    MockDataStore store;
    EXPECT_CALL(store, save(_)).Times(1).WillOnce(Throw(StoreError("disk is full")));

    const OperationResult result = s.controller.saveState(store);

    EXPECT_FALSE(result.ok);
    EXPECT_THAT(result.message, HasSubstr("disk is full"));
}

TEST(SimulationControllerStoreTest, CorruptFileIsReportedAndTheCurrentStateIsKept) {
    Scenario s;
    for (int i = 0; i < 5; ++i) {
        s.controller.step();
    }
    const double timeBefore = s.controller.elapsedSeconds();
    const std::size_t incidentsBefore = s.dataCenter->incidentLog().events().size();

    MockDataStore store;
    EXPECT_CALL(store, load()).Times(1).WillOnce(Throw(StoreError("The save file is damaged")));
    EXPECT_CALL(store, save(_)).Times(0);

    const OperationResult result = s.controller.loadState(store);

    EXPECT_FALSE(result.ok);
    EXPECT_THAT(result.message, HasSubstr("damaged"));
    EXPECT_DOUBLE_EQ(s.controller.elapsedSeconds(), timeBefore);
    EXPECT_EQ(s.dataCenter->incidentLog().events().size(), incidentsBefore);
}

TEST(SimulationControllerStoreTest, LoadRestoresTheSavedTime) {
    Scenario source;
    for (int i = 0; i < 12; ++i) {
        source.controller.step();
    }
    MockDataStore store;
    EXPECT_CALL(store, load()).Times(1).WillOnce(Return(source.dataCenter->snapshot()));

    Scenario target;
    const OperationResult result = target.controller.loadState(store);

    EXPECT_TRUE(result.ok);
    EXPECT_DOUBLE_EQ(target.controller.elapsedSeconds(), 12.0);
}

TEST(SimulationControllerStoreTest, InconsistentSnapshotFromTheStoreIsRejected) {
    Scenario target;
    DataCenterSnapshot bad;  // no zones
    MockDataStore store;
    EXPECT_CALL(store, load()).Times(1).WillOnce(Return(bad));

    const OperationResult result = target.controller.loadState(store);

    EXPECT_FALSE(result.ok);
    EXPECT_EQ(target.dataCenter->zones().size(), 3u);
}

// ---- the clock is mocked: order and arguments of the calls --------------------------------------------------------

TEST(SimulationControllerClockTest, StepAdvancesTheClockByTheTickBeforeTheDataCenterReadsIt) {
    NiceMock<MockClock> clock;
    NiceMock<MockTemperatureSensor> sensor;
    ON_CALL(sensor, read(_)).WillByDefault(Return(24.0));
    auto dataCenter = buildDemoDataCenter(clock, sensor);
    SimulationController controller(*dataCenter, clock, 2.5);

    {
        InSequence ordered;
        EXPECT_CALL(clock, advance(2.5)).Times(1);
        EXPECT_CALL(clock, nowSeconds()).Times(AtLeast(1)).WillRepeatedly(Return(2.5));
    }

    controller.step();
}

TEST(SimulationControllerClockTest, EveryStepAdvancesByTheSameTick) {
    NiceMock<MockClock> clock;
    NiceMock<MockTemperatureSensor> sensor;
    ON_CALL(sensor, read(_)).WillByDefault(Return(24.0));
    auto dataCenter = buildDemoDataCenter(clock, sensor);
    SimulationController controller(*dataCenter, clock);  // default tick: 1 s

    EXPECT_CALL(clock, advance(1.0)).Times(3);

    controller.step();
    controller.step();
    controller.step();
}

// ---- policies are chosen by the operator (FR10) --------------------------------------------------------------------

TEST(SimulationControllerPolicyTest, OperatorCanSwitchPoliciesAndTheChoiceIsVisible) {
    Scenario s;
    EXPECT_EQ(s.controller.currentThrottlingPolicy(), "Load priority");

    EXPECT_TRUE(s.controller.selectThrottlingPolicy("Even").ok);
    EXPECT_TRUE(s.controller.selectFailoverStrategy("Capacity weighted").ok);

    EXPECT_EQ(s.controller.currentThrottlingPolicy(), "Even");
    EXPECT_EQ(s.controller.currentFailoverStrategy(), "Capacity weighted");
}

TEST(SimulationControllerPolicyTest, UnknownPolicyNameIsRefusedAndNothingChanges) {
    Scenario s;
    const OperationResult result = s.controller.selectThrottlingPolicy("Random");

    EXPECT_FALSE(result.ok);
    EXPECT_EQ(s.controller.currentThrottlingPolicy(), "Load priority");
}
