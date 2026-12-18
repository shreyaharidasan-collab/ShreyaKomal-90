#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>
#include <memory>

#include "TestDoubles.h"
#include "domain/DataCenter.h"

using namespace cooling;
using ::testing::_;
using ::testing::Gt;
using ::testing::Invoke;
using ::testing::NiceMock;
using ::testing::Property;
using ::testing::Return;
using ::testing::SizeIs;

namespace {

int countOf(const DataCenter& dc, IncidentType type) {
    const auto& events = dc.incidentLog().events();
    return static_cast<int>(std::count_if(events.begin(), events.end(),
                                          [type](const IncidentEvent& e) { return e.type == type; }));
}

// Two zones, each with one AI rack (13.5 kW) and one 15 kW unit. The clock, the sensor and
// both policies are mocks, so the test decides what the data center sees and checks what it does.
struct MockedWorld {
    MockedWorld() {
        auto policyOwner = std::make_unique<NiceMock<MockThrottlingPolicy>>();
        auto failoverOwner = std::make_unique<NiceMock<MockFailoverStrategy>>();
        policy = policyOwner.get();
        failover = failoverOwner.get();
        ON_CALL(*policy, name()).WillByDefault(Return("MockPolicy"));
        ON_CALL(*failover, name()).WillByDefault(Return("MockFailover"));
        ON_CALL(clock, nowSeconds()).WillByDefault(Invoke([this] { return now; }));

        dataCenter = std::make_unique<DataCenter>(clock, sensor, std::move(policyOwner), std::move(failoverOwner));
        for (const char* id : {"Z1", "Z2"}) {
            auto zone = std::make_unique<CoolingZone>(id);
            zone->addRack(std::make_unique<ComputeRack>(std::string(id) + "-R", std::make_unique<AITrainingWorkload>(0.9)));
            zone->addCoolingUnit(std::make_unique<LiquidCoolingUnit>(std::string(id) + "-U", id, 15.0));
            dataCenter->addZone(std::move(zone));
        }
    }

    void tick(int seconds) {
        for (int i = 0; i < seconds; ++i) {
            now += 1.0;
            dataCenter->tick(1.0);
        }
    }

    double now = 0.0;
    NiceMock<MockClock> clock;
    NiceMock<MockTemperatureSensor> sensor;
    NiceMock<MockThrottlingPolicy>* policy = nullptr;
    NiceMock<MockFailoverStrategy>* failover = nullptr;
    std::unique_ptr<DataCenter> dataCenter;
};

}  // namespace

TEST(DataCenterMockTest, EachTickReadsTheSensorOncePerZone) {
    MockedWorld w;
    EXPECT_CALL(w.sensor, read("Z1")).Times(3).WillRepeatedly(Return(24.0));
    EXPECT_CALL(w.sensor, read("Z2")).Times(3).WillRepeatedly(Return(24.0));

    w.tick(3);
}

TEST(DataCenterMockTest, MissingReadingIsLoggedOnceWithTheTimeFromTheClock) {
    MockedWorld w;
    ON_CALL(w.sensor, read("Z1")).WillByDefault(Return(std::nullopt));
    ON_CALL(w.sensor, read("Z2")).WillByDefault(Return(24.0));

    w.tick(4);

    ASSERT_EQ(countOf(*w.dataCenter, IncidentType::SensorDegraded), 1);
    const auto& events = w.dataCenter->incidentLog().events();
    const auto degraded = std::find_if(events.begin(), events.end(), [](const IncidentEvent& e) {
        return e.type == IncidentType::SensorDegraded;
    });
    EXPECT_EQ(degraded->zoneId, "Z1");
    EXPECT_DOUBLE_EQ(degraded->timestampSeconds, 1.0);
}

TEST(DataCenterMockTest, FailureTimestampComesFromTheInjectedClock) {
    MockedWorld w;
    w.now = 123.0;

    ASSERT_TRUE(w.dataCenter->failUnit("Z1", "Z1-U"));

    const auto& events = w.dataCenter->incidentLog().events();
    ASSERT_EQ(events.size(), 1u);
    EXPECT_EQ(events[0].type, IncidentType::UnitFailed);
    EXPECT_DOUBLE_EQ(events[0].timestampSeconds, 123.0);
}

TEST(DataCenterMockTest, FailoverStrategyIsAskedOnceWithTheSourceZoneAnAllZones) {
    MockedWorld w;
    ON_CALL(w.sensor, read(_)).WillByDefault(Return(45.0));  // sustained breach in every zone
    ON_CALL(*w.policy, selectRacksToThrottle(_)).WillByDefault(Return(std::vector<ComputeRack*>{}));
    ASSERT_TRUE(w.dataCenter->failUnit("Z1", "Z1-U"));  // Z1 can no longer remove any heat

    EXPECT_CALL(*w.failover, planRedistribution(Property(&CoolingZone::id, "Z1"), Gt(0.0), SizeIs(2)))
        .Times(1)
        .WillOnce(Return(std::vector<FailoverTransfer>{}));

    w.tick(30);

    EXPECT_EQ(countOf(*w.dataCenter, IncidentType::CascadeEscalation), 1);  // an empty plan means nowhere to go
}

TEST(DataCenterMockTest, PlanReturnedByTheStrategyIsAppliedAndLogged) {
    MockedWorld w;
    ON_CALL(w.sensor, read("Z1")).WillByDefault(Return(45.0));
    ON_CALL(w.sensor, read("Z2")).WillByDefault(Return(24.0));
    ON_CALL(*w.policy, selectRacksToThrottle(_)).WillByDefault(Return(std::vector<ComputeRack*>{}));
    CoolingZone* z2 = const_cast<CoolingZone*>(w.dataCenter->findZone("Z2"));
    ASSERT_TRUE(w.dataCenter->failUnit("Z1", "Z1-U"));

    EXPECT_CALL(*w.failover, planRedistribution(_, _, _))
        .Times(1)
        .WillOnce(Return(std::vector<FailoverTransfer>{{z2, 2.0}}));

    w.tick(30);

    EXPECT_EQ(countOf(*w.dataCenter, IncidentType::FailoverApplied), 1);
    EXPECT_EQ(w.dataCenter->snapshot().transfers.size(), 1u);
}

TEST(DataCenterMockTest, ThrottlingPolicyIsNotConsultedWhileEveryZoneIsCool) {
    MockedWorld w;
    ON_CALL(w.sensor, read(_)).WillByDefault(Return(24.0));
    EXPECT_CALL(*w.policy, selectRacksToThrottle(_)).Times(0);
    EXPECT_CALL(*w.failover, planRedistribution(_, _, _)).Times(0);

    w.tick(30);
}
