#include <algorithm>
#include <vector>
#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include "domain/ZoneLifecycle.h"

using namespace cooling;
using ::testing::InSequence;
using ::testing::StrictMock;

namespace {

class MockContext : public ZoneLifecycleContext {
public:
    MOCK_METHOD(void, moveTo, (ZoneState), (override));
    MOCK_METHOD(void, applyThrottling, (), (override));
};

ZoneSignals none() { return {false, false, false, false}; }

}  // namespace

TEST(ZoneLifecycleStateTest, EachStateReportsItsOwnId) {
    for (ZoneState s : {ZoneState::Normal, ZoneState::Warning, ZoneState::Critical, ZoneState::Throttled,
                        ZoneState::Recovering}) {
        EXPECT_EQ(ZoneLifecycleState::of(s).id(), s);
    }
}

TEST(ZoneLifecycleStateTest, NormalMovesToWarningOnlyWhenWarningIsSustained) {
    StrictMock<MockContext> zone;
    ZoneSignals inputs = none();
    ZoneLifecycleState::of(ZoneState::Normal).evaluate(inputs, zone);  // nothing expected

    inputs.warningSustained = true;
    EXPECT_CALL(zone, moveTo(ZoneState::Warning));
    ZoneLifecycleState::of(ZoneState::Normal).evaluate(inputs, zone);
}

TEST(ZoneLifecycleStateTest, WarningPrefersEscalationOverRecovery) {
    StrictMock<MockContext> zone;
    ZoneSignals inputs = none();
    inputs.breachSustained = true;
    inputs.recoverySustained = true;
    EXPECT_CALL(zone, moveTo(ZoneState::Critical));
    ZoneLifecycleState::of(ZoneState::Warning).evaluate(inputs, zone);
}

TEST(ZoneLifecycleStateTest, WarningReturnsToNormalWhenRecoverySustained) {
    StrictMock<MockContext> zone;
    ZoneSignals inputs = none();
    inputs.recoverySustained = true;
    EXPECT_CALL(zone, moveTo(ZoneState::Normal));
    ZoneLifecycleState::of(ZoneState::Warning).evaluate(inputs, zone);
}

TEST(ZoneLifecycleStateTest, CriticalAlwaysThrottlesThenMovesToThrottled) {
    StrictMock<MockContext> zone;
    InSequence order;
    EXPECT_CALL(zone, applyThrottling());
    EXPECT_CALL(zone, moveTo(ZoneState::Throttled));
    ZoneLifecycleState::of(ZoneState::Critical).evaluate(none(), zone);
}

TEST(ZoneLifecycleStateTest, ThrottledWaitsUntilBelowCritical) {
    StrictMock<MockContext> zone;
    ZoneLifecycleState::of(ZoneState::Throttled).evaluate(none(), zone);  // nothing expected

    ZoneSignals inputs = none();
    inputs.belowCritical = true;
    EXPECT_CALL(zone, moveTo(ZoneState::Recovering));
    ZoneLifecycleState::of(ZoneState::Throttled).evaluate(inputs, zone);
}

TEST(ZoneLifecycleStateTest, RecoveringCanRelapseOrFinish) {
    StrictMock<MockContext> zone;
    ZoneSignals relapse = none();
    relapse.breachSustained = true;
    EXPECT_CALL(zone, moveTo(ZoneState::Critical));
    ZoneLifecycleState::of(ZoneState::Recovering).evaluate(relapse, zone);

    ZoneSignals done = none();
    done.recoverySustained = true;
    EXPECT_CALL(zone, moveTo(ZoneState::Normal));
    ZoneLifecycleState::of(ZoneState::Recovering).evaluate(done, zone);
}

// The legal transition table, one row per state.
struct Row {
    ZoneState from;
    std::vector<ZoneState> allowed;
};

TEST(ZoneLifecycleStateTest, TransitionTableMatchesTheLifecycle) {
    const std::vector<Row> table = {
        {ZoneState::Normal, {ZoneState::Warning}},
        {ZoneState::Warning, {ZoneState::Normal, ZoneState::Critical}},
        {ZoneState::Critical, {ZoneState::Throttled}},
        {ZoneState::Throttled, {ZoneState::Recovering}},
        {ZoneState::Recovering, {ZoneState::Normal, ZoneState::Critical}},
    };
    for (const Row& row : table) {
        for (ZoneState to : {ZoneState::Normal, ZoneState::Warning, ZoneState::Critical, ZoneState::Throttled,
                             ZoneState::Recovering}) {
            const bool expected = std::find(row.allowed.begin(), row.allowed.end(), to) != row.allowed.end();
            EXPECT_EQ(ZoneLifecycleState::of(row.from).allowsTransitionTo(to), expected)
                << toString(row.from) << " -> " << toString(to);
        }
    }
}
