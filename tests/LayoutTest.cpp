#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <algorithm>

#include "Scenario.h"

using namespace cooling;
using ::testing::HasSubstr;

namespace {

std::vector<ZoneSpecDto> oneZone() {
    return {{"Lab", {{"standard", 0.5}, {"ai_training", 0.7}}, {{"liquid", 40.0}}}};
}

}  // namespace

TEST(LayoutTest, ValidLayoutReplacesTheDemoAndRestartsTheClock) {
    Scenario s;
    for (int i = 0; i < 10; ++i) {
        s.controller.step();
    }

    const OperationResult result = s.controller.applyLayout(oneZone());

    EXPECT_TRUE(result.ok);
    ASSERT_EQ(s.controller.zoneSnapshots().size(), 1u);
    EXPECT_EQ(s.controller.zoneSnapshots()[0].id, "Lab");
    EXPECT_EQ(s.controller.zoneSnapshots()[0].totalRacks, 2u);
    EXPECT_DOUBLE_EQ(s.controller.elapsedSeconds(), 0.0);
    EXPECT_TRUE(s.dataCenter->incidentLog().events().empty());
}

TEST(LayoutTest, CurrentLayoutRoundTripsThroughApply) {
    Scenario s;
    const std::vector<ZoneSpecDto> before = s.controller.currentLayout();

    ASSERT_TRUE(s.controller.applyLayout(before).ok);

    const std::vector<ZoneSpecDto> after = s.controller.currentLayout();
    ASSERT_EQ(after.size(), before.size());
    for (std::size_t i = 0; i < before.size(); ++i) {
        EXPECT_EQ(after[i].id, before[i].id);
        EXPECT_EQ(after[i].racks.size(), before[i].racks.size());
        EXPECT_EQ(after[i].units.size(), before[i].units.size());
    }
}

// Each case is a layout the operator might type that must be refused, with the old layout kept.
struct BadLayout {
    std::string name;
    std::vector<ZoneSpecDto> layout;
    std::string messagePart;
};

class BadLayoutTest : public ::testing::TestWithParam<BadLayout> {};

TEST_P(BadLayoutTest, IsRefusedWithAReasonAndTheCurrentLayoutIsKept) {
    Scenario s;
    const OperationResult result = s.controller.applyLayout(GetParam().layout);

    EXPECT_FALSE(result.ok);
    EXPECT_THAT(result.message, HasSubstr(GetParam().messagePart));
    EXPECT_EQ(s.controller.zoneSnapshots().size(), 3u);
}

INSTANTIATE_TEST_SUITE_P(
    Rejected, BadLayoutTest,
    ::testing::Values(
        BadLayout{"NoZones", {}, "at least one zone"},
        BadLayout{"UnnamedZone", {{"", {}, {{"air", 10.0}}}}, "name"},
        BadLayout{"ZoneWithoutUnit", {{"Z", {{"standard", 0.5}}, {}}}, "no cooling unit"},
        BadLayout{"UnknownWorkload", {{"Z", {{"quantum", 0.5}}, {{"air", 10.0}}}}, "quantum"},
        BadLayout{"UnknownUnitType", {{"Z", {}, {{"steam", 10.0}}}}, "steam"},
        BadLayout{"UtilizationAboveOne", {{"Z", {{"standard", 1.5}}, {{"air", 10.0}}}}, "between 0 and 1"},
        BadLayout{"ZeroCapacity", {{"Z", {}, {{"air", 0.0}}}}, "more than 0"},
        BadLayout{"DuplicateZone", {{"Z", {}, {{"air", 10.0}}}, {"Z", {}, {{"air", 10.0}}}}, "Duplicate"}),
    [](const ::testing::TestParamInfo<BadLayout>& info) { return info.param.name; });

TEST(LayoutTest, TypeMenusListTheRegisteredKinds) {
    Scenario s;
    EXPECT_THAT(s.controller.workloadTypeNames(), ::testing::Contains("ai_training"));
    EXPECT_THAT(s.controller.coolingUnitTypeNames(), ::testing::Contains("liquid"));
}

TEST(LayoutTest, FailedUnitsListShowsWhetherARecordWasLogged) {
    Scenario s;
    s.controller.triggerFailure("Zone-A", "Zone-A-U1");
    s.controller.triggerFailure("Zone-B", "Zone-B-U2");
    s.controller.logMaintenance("Zone-B", "Zone-B-U2", "Sam");

    const std::vector<FailedUnitRow> rows = s.controller.failedUnits();

    ASSERT_EQ(rows.size(), 2u);
    EXPECT_EQ(rows[0].unitId, "Zone-A-U1");
    EXPECT_FALSE(rows[0].maintenanceLogged);
    EXPECT_EQ(rows[1].unitId, "Zone-B-U2");
    EXPECT_TRUE(rows[1].maintenanceLogged);
}
