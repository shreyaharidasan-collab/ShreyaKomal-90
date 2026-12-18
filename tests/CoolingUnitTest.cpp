#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <string>

#include "TestDoubles.h"
#include "domain/CoolingUnit.h"
#include "domain/CoolingUnitFactory.h"

using namespace cooling;
using ::testing::NiceMock;
using ::testing::Property;

namespace {

// Observer behaviour (DP6): the unit announces changes and knows nothing about who listens.
struct UnitFixture {
    UnitFixture() : unit("U1", "Z", 20.0) { unit.addObserver(&observer); }

    NiceMock<MockUnitObserver> observer;
    LiquidCoolingUnit unit;
};

}  // namespace

TEST(CoolingUnitMockTest, FailureIsAnnouncedExactlyOnce) {
    UnitFixture f;
    EXPECT_CALL(f.observer, onUnitFailed(Property(&CoolingUnit::id, "U1"))).Times(1);
    EXPECT_CALL(f.observer, onUnitRepaired(::testing::_)).Times(0);

    f.unit.fail();
    f.unit.fail();  // already failed: no second announcement
}

TEST(CoolingUnitMockTest, RepairWithRecordForAnotherUnitIsRefusedAndNotAnnounced) {
    UnitFixture f;
    f.unit.fail();
    EXPECT_CALL(f.observer, onUnitRepaired(::testing::_)).Times(0);

    EXPECT_FALSE(f.unit.repair({"OTHER", "Sam", 5.0}));
    EXPECT_EQ(f.unit.status(), UnitStatus::Failed);
}

TEST(CoolingUnitMockTest, RepairWithItsOwnRecordIsAnnouncedOnce) {
    UnitFixture f;
    f.unit.fail();
    EXPECT_CALL(f.observer, onUnitRepaired(Property(&CoolingUnit::id, "U1"))).Times(1);

    EXPECT_TRUE(f.unit.repair({"U1", "Sam", 5.0}));
    EXPECT_FALSE(f.unit.repair({"U1", "Sam", 6.0}));  // no longer failed
    EXPECT_EQ(f.unit.status(), UnitStatus::Repaired);
}

TEST(CoolingUnitTest, ActiveUnitCannotBeRepaired) {
    LiquidCoolingUnit unit("U1", "Z", 20.0);
    EXPECT_FALSE(unit.repair({"U1", "Sam", 1.0}));
    EXPECT_EQ(unit.status(), UnitStatus::Active);
}

TEST(CoolingUnitTest, FailedUnitRemovesNoHeat) {
    LiquidCoolingUnit unit("U1", "Z", 20.0);
    EXPECT_DOUBLE_EQ(unit.currentOutputKw(), 20.0);
    unit.fail();
    EXPECT_DOUBLE_EQ(unit.currentOutputKw(), 0.0);
}

TEST(CoolingUnitTest, NegativeCapacityIsClampedToZero) {
    AirCoolingUnit unit("U1", "Z", -5.0);
    EXPECT_DOUBLE_EQ(unit.capacityKw(), 0.0);
}

// One parameterized test over the unit types registered with the factory (Factory Method).
struct UnitTypeCase {
    std::string type;
    double expectedOutputKw;  // for a 10 kW unit
};

class CoolingUnitTypeTest : public ::testing::TestWithParam<UnitTypeCase> {};

TEST_P(CoolingUnitTypeTest, FactoryBuildsTheRightKindWithItsOwnEfficiency) {
    const UnitTypeCase& c = GetParam();
    const auto unit = CoolingUnitFactory::create(c.type, "U", "Z", 10.0);
    EXPECT_EQ(unit->typeName(), c.type);
    EXPECT_NEAR(unit->currentOutputKw(), c.expectedOutputKw, 1e-9);
}

INSTANTIATE_TEST_SUITE_P(RegisteredTypes, CoolingUnitTypeTest,
                         ::testing::Values(UnitTypeCase{"liquid", 10.0}, UnitTypeCase{"air", 8.5}),
                         [](const ::testing::TestParamInfo<UnitTypeCase>& info) { return info.param.type; });

TEST(CoolingUnitFactoryTest, UnknownTypeIsRejected) {
    EXPECT_THROW(CoolingUnitFactory::create("steam", "U", "Z", 10.0), std::invalid_argument);
}
