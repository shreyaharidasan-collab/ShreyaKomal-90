#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <stdexcept>
#include <string>

#include "domain/PolicyCatalog.h"

using namespace cooling;
using ::testing::Contains;

TEST(PolicyCatalogTest, BuiltInPoliciesAreListedForTheMenu) {
    EXPECT_THAT(PolicyCatalog::throttlingPolicyNames(), Contains("Load priority"));
    EXPECT_THAT(PolicyCatalog::throttlingPolicyNames(), Contains("Even"));
    EXPECT_THAT(PolicyCatalog::failoverStrategyNames(), Contains("Nearest zone"));
    EXPECT_THAT(PolicyCatalog::failoverStrategyNames(), Contains("Capacity weighted"));
}

// Every listed name must build a policy that reports that same name.
class ThrottlingNameTest : public ::testing::TestWithParam<std::string> {};

TEST_P(ThrottlingNameTest, CreatedPolicyReportsItsRegisteredName) {
    EXPECT_EQ(PolicyCatalog::createThrottlingPolicy(GetParam())->name(), GetParam());
}

INSTANTIATE_TEST_SUITE_P(BuiltIn, ThrottlingNameTest, ::testing::Values("Load priority", "Even"));

class FailoverNameTest : public ::testing::TestWithParam<std::string> {};

TEST_P(FailoverNameTest, CreatedStrategyReportsItsRegisteredName) {
    EXPECT_EQ(PolicyCatalog::createFailoverStrategy(GetParam())->name(), GetParam());
}

INSTANTIATE_TEST_SUITE_P(BuiltIn, FailoverNameTest, ::testing::Values("Nearest zone", "Capacity weighted"));

TEST(PolicyCatalogTest, UnknownNamesAreRejected) {
    EXPECT_THROW(PolicyCatalog::createThrottlingPolicy("Random"), std::invalid_argument);
    EXPECT_THROW(PolicyCatalog::createFailoverStrategy("Random"), std::invalid_argument);
}

TEST(PolicyCatalogTest, NewPolicyAppearsAfterOneRegistrationWithNoOtherEdits) {
    PolicyCatalog::registerThrottlingPolicy("Test policy", [] { return std::make_unique<EvenThrottlingPolicy>(); });

    EXPECT_THAT(PolicyCatalog::throttlingPolicyNames(), Contains("Test policy"));
    EXPECT_NE(PolicyCatalog::createThrottlingPolicy("Test policy"), nullptr);
}
