#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <memory>
#include <numeric>
#include <vector>

#include "domain/CoolingZone.h"
#include "domain/FailoverStrategy.h"

using namespace cooling;

namespace {

// Three zones in a row. Each has one standard rack (8 kW). Z1 is the failed source; Z2 has 12 kW
// spare and Z3 has 32 kW spare.
struct Layout {
    Layout() {
        add("Z1", 10.0);
        add("Z2", 20.0);
        add("Z3", 40.0);
        for (auto& zone : zones) {
            all.push_back(zone.get());
        }
    }

    void add(const std::string& id, double coolingKw) {
        auto zone = std::make_unique<CoolingZone>(id);
        zone->addRack(std::make_unique<ComputeRack>(id + "-R", std::make_unique<StandardWorkload>(1.0)));
        zone->addCoolingUnit(std::make_unique<LiquidCoolingUnit>(id + "-U", id, coolingKw));
        zones.push_back(std::move(zone));
    }

    static double total(const std::vector<FailoverTransfer>& plan) {
        return std::accumulate(plan.begin(), plan.end(), 0.0,
                               [](double sum, const FailoverTransfer& t) { return sum + t.loadKw; });
    }

    std::vector<std::unique_ptr<CoolingZone>> zones;
    std::vector<CoolingZone*> all;
};

}  // namespace

TEST(FailoverStrategyTest, EveryStrategyMovesTheWholeLoadAndNeverBackToTheSource) {
    Layout layout;
    NearestZoneFailoverStrategy nearest;
    CapacityWeightedFailoverStrategy weighted;
    std::vector<FailoverStrategy*> strategies{&nearest, &weighted};

    for (FailoverStrategy* strategy : strategies) {
        const auto plan = strategy->planRedistribution(*layout.all[0], 15.0, layout.all);
        EXPECT_NEAR(Layout::total(plan), 15.0, 1e-9) << strategy->name();
        for (const FailoverTransfer& transfer : plan) {
            EXPECT_NE(transfer.target, layout.all[0]) << strategy->name();
        }
    }
}

TEST(FailoverStrategyTest, NearestFillsTheClosestZoneFirst) {
    Layout layout;
    NearestZoneFailoverStrategy strategy;

    const auto plan = strategy.planRedistribution(*layout.all[0], 4.0, layout.all);

    ASSERT_EQ(plan.size(), 1u);
    EXPECT_EQ(plan[0].target, layout.all[1]);
}

TEST(FailoverStrategyTest, CapacityWeightedSplitsInProportionToSpareCapacity) {
    Layout layout;
    CapacityWeightedFailoverStrategy strategy;
    const double spare2 = layout.all[1]->spareCapacityKw();
    const double spare3 = layout.all[2]->spareCapacityKw();

    const auto plan = strategy.planRedistribution(*layout.all[0], 8.0, layout.all);

    ASSERT_EQ(plan.size(), 2u);
    EXPECT_NEAR(plan[0].loadKw / plan[1].loadKw, spare2 / spare3, 1e-9);
}

TEST(FailoverStrategyTest, SingleZoneHasNowhereToSendLoad) {
    Layout layout;
    std::vector<CoolingZone*> onlySource{layout.all[0]};
    NearestZoneFailoverStrategy nearest;
    CapacityWeightedFailoverStrategy weighted;

    EXPECT_TRUE(nearest.planRedistribution(*layout.all[0], 5.0, onlySource).empty());
    EXPECT_TRUE(weighted.planRedistribution(*layout.all[0], 5.0, onlySource).empty());
}
