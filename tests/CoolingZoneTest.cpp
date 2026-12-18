#include <gtest/gtest.h>

#include <algorithm>
#include <memory>

#include "domain/CoolingZone.h"
#include "domain/ThrottlingPolicy.h"

using namespace cooling;

namespace {

// One AI rack (13.5 kW) + one standard rack (6.4 kW) cooled by a single 15 kW unit.
struct ZoneFixture {
    ZoneFixture() : zone("Z") {
        zone.addRack(std::make_unique<ComputeRack>("R1", std::make_unique<AITrainingWorkload>(0.9)));
        zone.addRack(std::make_unique<ComputeRack>("R2", std::make_unique<StandardWorkload>(0.8)));
        zone.addCoolingUnit(std::make_unique<LiquidCoolingUnit>("U1", "Z", 15.0));
        zone.setThrottlingPolicy(&policy);
    }

    bool hasEvent(const std::vector<IncidentEvent>& events, IncidentType type) const {
        return std::any_of(events.begin(), events.end(),
                           [type](const IncidentEvent& e) { return e.type == type; });
    }

    CoolingZone zone;
    LoadPriorityThrottlingPolicy policy;
};

}  // namespace

TEST(CoolingZoneTest, RackHeatComesFromWorkloadAndUtilization) {
    ComputeRack rack("R", std::make_unique<AITrainingWorkload>(0.5));
    EXPECT_NEAR(rack.heatGeneratedKw(), 10.0 * 1.5 * 0.5, 1e-9);
}

TEST(CoolingZoneTest, SingleHotReadingDoesNotEscalate) {
    ZoneFixture f;
    f.zone.evaluateState(22.0, 0.0);
    f.zone.evaluateState(50.0, 1.0);
    EXPECT_EQ(f.zone.state(), ZoneState::Normal);
}

TEST(CoolingZoneTest, SustainedHeatMovesNormalToWarning) {
    ZoneFixture f;
    for (double t = 0.0; t <= 4.0; t += 1.0) {
        f.zone.evaluateState(32.0, t);
    }
    EXPECT_EQ(f.zone.state(), ZoneState::Warning);
}

TEST(CoolingZoneTest, SustainedBreachEscalatesAndThrottles) {
    ZoneFixture f;
    std::vector<IncidentEvent> all;
    for (double t = 0.0; t <= 20.0; t += 1.0) {
        auto events = f.zone.evaluateState(40.0, t);
        all.insert(all.end(), events.begin(), events.end());
    }
    EXPECT_EQ(f.zone.state(), ZoneState::Throttled);
    EXPECT_TRUE(f.hasEvent(all, IncidentType::ThrottlingApplied));
    EXPECT_GT(f.zone.throttledRackCount(), 0u);
}

TEST(CoolingZoneTest, MissingReadingFallsBackToConservativeValue) {
    ZoneFixture f;
    auto events = f.zone.evaluateState(std::nullopt, 0.0);
    EXPECT_TRUE(f.hasEvent(events, IncidentType::SensorDegraded));
    EXPECT_GT(f.zone.observedTemperatureC(), f.zone.config().setpointC);
}

TEST(CoolingZoneTest, ZoneCannotJumpBackToNormalWithoutRecoveryWindow) {
    ZoneFixture f;
    for (double t = 0.0; t <= 20.0; t += 1.0) {
        f.zone.evaluateState(40.0, t);
    }
    ASSERT_EQ(f.zone.state(), ZoneState::Throttled);

    f.zone.evaluateState(25.0, 21.0);
    EXPECT_EQ(f.zone.state(), ZoneState::Recovering);
    f.zone.evaluateState(25.0, 22.0);
    EXPECT_EQ(f.zone.state(), ZoneState::Recovering);
}

TEST(ThrottlingPolicyTest, LoadPriorityThrottlesCheckpointableWorkloadsFirst) {
    ZoneFixture f;
    f.zone.addCoolingUnit(std::make_unique<LiquidCoolingUnit>("U2", "Z", 0.0));
    // Deficit is 19.9 - 15 = 4.9 kW; throttling the AI rack alone saves 5.4 kW.
    auto selected = f.policy.selectRacksToThrottle(f.zone);
    ASSERT_EQ(selected.size(), 1u);
    EXPECT_TRUE(selected.front()->workload().isCheckpointable());
}

TEST(ThrottlingPolicyTest, EvenPolicyThrottlesEveryRack) {
    ZoneFixture f;
    EvenThrottlingPolicy even;
    EXPECT_EQ(even.selectRacksToThrottle(f.zone).size(), 2u);
}

TEST(CoolingUnitTest, RepairNeedsMatchingMaintenanceRecord) {
    LiquidCoolingUnit unit("U1", "Z", 10.0);
    unit.fail();
    EXPECT_FALSE(unit.repair({"OTHER", "tech", 1.0}));
    EXPECT_EQ(unit.status(), UnitStatus::Failed);
    EXPECT_TRUE(unit.repair({"U1", "tech", 1.0}));
    EXPECT_TRUE(unit.isOperational());
}
