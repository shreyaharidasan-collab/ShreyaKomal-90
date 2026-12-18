#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>
#include <vector>

#include "TestDoubles.h"
#include "domain/CoolingZone.h"
#include "domain/ThrottlingPolicy.h"

using namespace cooling;
using ::testing::NiceMock;
using ::testing::Return;

namespace {

// One AI rack (13.5 kW) cooled by one 15 kW unit; thresholds are the ZoneConfig defaults.
struct ZoneRig {
    ZoneRig() : zone("Z") {
        zone.addRack(std::make_unique<ComputeRack>("R1", std::make_unique<AITrainingWorkload>(0.9)));
        zone.addCoolingUnit(std::make_unique<LiquidCoolingUnit>("U1", "Z", 15.0));
    }

    // Feeds the same reading once per second and returns the zone state after each one.
    std::vector<ZoneState> run(std::optional<double> reading, int seconds, double startAt = 0.0) {
        std::vector<ZoneState> states;
        for (int i = 0; i < seconds; ++i) {
            zone.evaluateState(reading, startAt + i);
            states.push_back(zone.state());
        }
        return states;
    }

    CoolingZone zone;
};

// The legal moves of the DP3 life cycle, written out independently of the production code.
bool isLegal(ZoneState from, ZoneState to) {
    if (from == to) {
        return true;
    }
    switch (from) {
        case ZoneState::Normal: return to == ZoneState::Warning;
        case ZoneState::Warning: return to == ZoneState::Normal || to == ZoneState::Critical;
        case ZoneState::Critical: return to == ZoneState::Throttled;
        case ZoneState::Throttled: return to == ZoneState::Recovering;
        case ZoneState::Recovering: return to == ZoneState::Normal || to == ZoneState::Critical;
    }
    return false;
}

}  // namespace

// ---- illegal transitions (DP3) ---------------------------------------------------------------

class ZoneNeverSkipsAStateTest : public ::testing::TestWithParam<double> {};

TEST_P(ZoneNeverSkipsAStateTest, EveryObservedStepIsALegalTransition) {
    ZoneRig rig;
    const std::vector<ZoneState> hot = rig.run(GetParam(), 40);
    const std::vector<ZoneState> cool = rig.run(24.0, 40, 40.0);

    ZoneState previous = ZoneState::Normal;
    for (const ZoneState state : hot) {
        EXPECT_TRUE(isLegal(previous, state)) << toString(previous) << " -> " << toString(state);
        previous = state;
    }
    for (const ZoneState state : cool) {
        EXPECT_TRUE(isLegal(previous, state)) << toString(previous) << " -> " << toString(state);
        previous = state;
    }
}

INSTANTIATE_TEST_SUITE_P(Readings, ZoneNeverSkipsAStateTest,
                         ::testing::Values(25.0, 29.9, 30.1, 34.9, 35.1, 60.0, 500.0));

TEST(CoolingZoneLifecycleTest, ExtremeHeatStillPassesThroughWarningFirst) {
    ZoneRig rig;
    const std::vector<ZoneState> states = rig.run(500.0, 30);
    const auto firstChange = std::find_if(states.begin(), states.end(),
                                          [](ZoneState s) { return s != ZoneState::Normal; });
    ASSERT_NE(firstChange, states.end());
    EXPECT_EQ(*firstChange, ZoneState::Warning);
}

TEST(CoolingZoneLifecycleTest, ThrottledZoneCannotReturnStraightToNormal) {
    ZoneRig rig;
    rig.run(45.0, 20);
    ASSERT_EQ(rig.zone.state(), ZoneState::Throttled);

    rig.zone.evaluateState(20.0, 20.0);  // far below every threshold
    EXPECT_EQ(rig.zone.state(), ZoneState::Recovering);
}

TEST(CoolingZoneLifecycleTest, RecoveringZoneNeedsAFullQuietWindowBeforeNormal) {
    ZoneRig rig;
    rig.run(45.0, 20);
    const std::vector<ZoneState> cool = rig.run(20.0, 9, 20.0);  // recovery window is 10 s

    EXPECT_EQ(cool.back(), ZoneState::Recovering);
    rig.run(20.0, 5, 29.0);
    EXPECT_EQ(rig.zone.state(), ZoneState::Normal);
}

TEST(CoolingZoneLifecycleTest, ShortSpikeDoesNotLeaveNormal) {
    ZoneRig rig;
    rig.run(50.0, 2);  // shorter than the 3 s warning window
    rig.run(25.0, 10, 2.0);
    EXPECT_EQ(rig.zone.state(), ZoneState::Normal);
}

TEST(CoolingZoneLifecycleTest, CriticalIsVisibleForExactlyOneTickBeforeThrottled) {
    ZoneRig rig;
    const std::vector<ZoneState> states = rig.run(50.0, 40);

    const auto critical = std::find(states.begin(), states.end(), ZoneState::Critical);
    ASSERT_NE(critical, states.end());
    EXPECT_EQ(std::count(states.begin(), states.end(), ZoneState::Critical), 1);
    EXPECT_EQ(*(critical - 1), ZoneState::Warning);
    EXPECT_EQ(*(critical + 1), ZoneState::Throttled);
}

TEST(CoolingZoneLifecycleTest, ThrottlingIsAppliedWhenCriticalMovesOnNotBefore) {
    ZoneRig rig;
    rig.zone.addRack(std::make_unique<ComputeRack>("R2", std::make_unique<StandardWorkload>(0.8)));  // heat now exceeds cooling
    LoadPriorityThrottlingPolicy policy;
    rig.zone.setThrottlingPolicy(&policy);

    double now = 0.0;
    while (rig.zone.state() != ZoneState::Critical && now < 40.0) {
        rig.zone.evaluateState(50.0, now);
        now += 1.0;
    }
    ASSERT_EQ(rig.zone.state(), ZoneState::Critical);
    EXPECT_EQ(rig.zone.throttledRackCount(), 0u);  // breach confirmed, nothing throttled yet

    rig.zone.evaluateState(50.0, now);

    EXPECT_EQ(rig.zone.state(), ZoneState::Throttled);
    EXPECT_GT(rig.zone.throttledRackCount(), 0u);
}

// ---- mocked policy (Strategy) --------------------------------------------------------------------

TEST(CoolingZoneMockTest, PolicyIsNotConsultedWhileTheZoneStaysBelowCritical) {
    ZoneRig rig;
    NiceMock<MockThrottlingPolicy> policy;
    rig.zone.setThrottlingPolicy(&policy);
    EXPECT_CALL(policy, selectRacksToThrottle(::testing::_)).Times(0);

    rig.run(32.0, 30);  // Warning, but never critical
}

TEST(CoolingZoneMockTest, PolicyIsAskedOnceWhenBreachIsSustainedAndItsChoiceIsApplied) {
    ZoneRig rig;
    NiceMock<MockThrottlingPolicy> policy;
    rig.zone.setThrottlingPolicy(&policy);
    ON_CALL(policy, name()).WillByDefault(Return("Mock"));
    std::vector<ComputeRack*> racks = rig.zone.racks();
    EXPECT_CALL(policy, selectRacksToThrottle(::testing::Ref(rig.zone))).Times(1).WillOnce(Return(racks));

    rig.run(45.0, 30);

    EXPECT_EQ(rig.zone.throttledRackCount(), 1u);
    EXPECT_EQ(rig.zone.state(), ZoneState::Throttled);
}
