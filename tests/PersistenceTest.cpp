#include <gmock/gmock.h>
#include <gtest/gtest.h>

#include <functional>
#include <stdexcept>
#include <string>

#include "Scenario.h"
#include "infra/InMemoryDataStore.h"
#include "infra/SnapshotCodec.h"

using namespace cooling;

namespace {

// A running system after a failure: throttled zone, a failover, incidents in the log.
struct SavedWorld {
    SavedWorld() {
        scenario.controller.triggerFailure("Zone-A", "Zone-A-U1");
        for (int i = 0; i < 80; ++i) {
            scenario.controller.step();
        }
        snapshot = scenario.dataCenter->snapshot();
        text = encodeSnapshot(snapshot);
    }

    Scenario scenario;
    DataCenterSnapshot snapshot;
    std::string text;
};

}  // namespace

// ---- the file format ---------------------------------------------------------------------------

TEST(SnapshotCodecTest, RoundTripKeepsEveryPartOfTheState) {
    SavedWorld world;
    const DataCenterSnapshot decoded = decodeSnapshot(world.text);

    EXPECT_EQ(decoded.version, kSnapshotVersion);
    EXPECT_DOUBLE_EQ(decoded.nowSeconds, world.snapshot.nowSeconds);
    EXPECT_EQ(decoded.throttlingPolicy, world.snapshot.throttlingPolicy);
    EXPECT_EQ(decoded.failoverStrategy, world.snapshot.failoverStrategy);
    ASSERT_EQ(decoded.zones.size(), world.snapshot.zones.size());
    EXPECT_EQ(decoded.incidents.size(), world.snapshot.incidents.size());
    EXPECT_EQ(decoded.transfers.size(), world.snapshot.transfers.size());
    EXPECT_EQ(encodeSnapshot(decoded), world.text);  // lossless
}

TEST(SnapshotCodecTest, TextWithSpacesAndSymbolsSurvives) {
    DataCenterSnapshot snapshot = SavedWorld().snapshot;
    snapshot.incidents.push_back({IncidentType::StateTransition, 1.5, "Zone-A", "50% load; a \"quoted\" word"});
    const DataCenterSnapshot decoded = decodeSnapshot(encodeSnapshot(snapshot));
    EXPECT_EQ(decoded.incidents.back().description, "50% load; a \"quoted\" word");
}

TEST(SnapshotCodecTest, WindowsLineEndingsAreAccepted) {
    const SavedWorld world;
    std::string windows;
    for (const char c : world.text) {
        if (c == '\n') {
            windows += '\r';
        }
        windows += c;
    }
    EXPECT_EQ(encodeSnapshot(decodeSnapshot(windows)), world.text);
}

// One parameterized test over the ways a file can be damaged (DP9, failure scenario: corrupt file).
struct DamagedCase {
    std::string name;
    std::function<std::string(const std::string&)> damage;
};

class DamagedFileTest : public ::testing::TestWithParam<DamagedCase> {};

TEST_P(DamagedFileTest, IsRejectedWithAnExplanation) {
    const SavedWorld world;
    const std::string damaged = GetParam().damage(world.text);
    try {
        decodeSnapshot(damaged);
        FAIL() << "a damaged file was accepted";
    } catch (const StoreError& error) {
        EXPECT_THAT(std::string(error.what()), ::testing::Not(::testing::IsEmpty()));
    }
}

INSTANTIATE_TEST_SUITE_P(
    Damage, DamagedFileTest,
    ::testing::Values(
        DamagedCase{"Empty", [](const std::string&) { return std::string(); }},
        DamagedCase{"NotOurFormat", [](const std::string&) { return std::string("hello world\n"); }},
        DamagedCase{"CutInHalf", [](const std::string& t) { return t.substr(0, t.size() / 2); }},
        DamagedCase{"EndMarkerMissing", [](const std::string& t) { return t.substr(0, t.rfind("END")); }},
        DamagedCase{"WrongVersion",
                    [](const std::string& t) {
                        std::string copy = t;
                        copy.replace(copy.find(" 1\n"), 3, " 9\n");
                        return copy;
                    }},
        DamagedCase{"NumberReplacedByText",
                    [](const std::string& t) {
                        std::string copy = t;
                        copy.replace(copy.find("clock ") + 6, 1, "x");
                        return copy;
                    }},
        DamagedCase{"UnknownIncidentType",
                    [](const std::string& t) {
                        std::string copy = t;
                        copy.replace(copy.find("\nincident ") + 10, 1, "9");  // valid types are 0 to 7
                        return copy;
                    }},
        DamagedCase{"OneDigitChangedToAnotherDigit",  // still a valid number, so only the checksum can notice
                    [](const std::string& t) {
                        std::string copy = t;
                        char& digit = copy[copy.find("clock ") + 6];
                        digit = digit == '9' ? '8' : static_cast<char>(digit + 1);
                        return copy;
                    }},
        DamagedCase{"ChecksumLineRemoved",
                    [](const std::string& t) {
                        std::string copy = t;
                        const std::size_t start = copy.find("CHECKSUM ");
                        copy.erase(start, copy.find('\n', start) + 1 - start);
                        return copy;
                    }},
        DamagedCase{"ExtraDataAfterEnd", [](const std::string& t) { return t + "more\n"; }}),
    [](const ::testing::TestParamInfo<DamagedCase>& info) { return info.param.name; });

// ---- the in-memory store ---------------------------------------------------------------------------

TEST(InMemoryDataStoreTest, LoadBeforeAnySaveIsAnError) {
    InMemoryDataStore store;
    EXPECT_FALSE(store.hasData());
    EXPECT_THROW(store.load(), StoreError);
}

TEST(InMemoryDataStoreTest, ReturnsWhatWasSaved) {
    SavedWorld world;
    InMemoryDataStore store;
    store.save(world.snapshot);
    EXPECT_EQ(encodeSnapshot(store.load()), world.text);
}

// ---- restoring into the domain (DP8) -------------------------------------------------------------------

TEST(DataCenterRestoreTest, RestoredSystemContinuesExactlyLikeTheOriginal) {
    SavedWorld world;
    Scenario copy;
    InMemoryDataStore store;
    store.save(world.snapshot);
    ASSERT_TRUE(copy.controller.loadState(store).ok);

    for (int i = 0; i < 40; ++i) {
        world.scenario.controller.step();
        copy.controller.step();
    }
    EXPECT_DOUBLE_EQ(copy.clock.nowSeconds(), world.scenario.clock.nowSeconds());
    EXPECT_EQ(encodeSnapshot(copy.dataCenter->snapshot()), encodeSnapshot(world.scenario.dataCenter->snapshot()));
}

TEST(DataCenterRestoreTest, SavedFailuresAndThrottlingComeBack) {
    SavedWorld world;
    Scenario copy;
    InMemoryDataStore store;
    store.save(world.snapshot);
    copy.controller.loadState(store);

    const CoolingZone* zone = copy.dataCenter->findZone("Zone-A");
    ASSERT_NE(zone, nullptr);
    EXPECT_EQ(zone->state(), world.scenario.dataCenter->findZone("Zone-A")->state());
    EXPECT_EQ(zone->throttledRackCount(), world.scenario.dataCenter->findZone("Zone-A")->throttledRackCount());
    EXPECT_TRUE(zone->hasFailedUnit());
}

// Each case makes a snapshot that cannot describe a valid data center.
struct InconsistentCase {
    std::string name;
    std::function<void(DataCenterSnapshot&)> spoil;
};

class InconsistentSnapshotTest : public ::testing::TestWithParam<InconsistentCase> {};

TEST_P(InconsistentSnapshotTest, IsRejectedAndTheRunningSystemIsLeftAlone) {
    SavedWorld world;
    Scenario target;
    for (int i = 0; i < 5; ++i) {
        target.controller.step();
    }
    const std::string before = encodeSnapshot(target.dataCenter->snapshot());

    DataCenterSnapshot spoiled = world.snapshot;
    GetParam().spoil(spoiled);

    EXPECT_THROW(target.dataCenter->restore(spoiled), std::invalid_argument);
    EXPECT_EQ(encodeSnapshot(target.dataCenter->snapshot()), before);
}

INSTANTIATE_TEST_SUITE_P(
    Spoiled, InconsistentSnapshotTest,
    ::testing::Values(
        InconsistentCase{"NoZones", [](DataCenterSnapshot& s) { s.zones.clear(); }},
        InconsistentCase{"UnknownWorkloadType", [](DataCenterSnapshot& s) { s.zones[0].racks[0].workloadType = "quantum"; }},
        InconsistentCase{"UnknownUnitType", [](DataCenterSnapshot& s) { s.zones[0].units[0].type = "steam"; }},
        InconsistentCase{"DuplicateUnitId", [](DataCenterSnapshot& s) { s.zones[1].units[0].id = s.zones[0].units[0].id; }},
        InconsistentCase{"DuplicateZoneId", [](DataCenterSnapshot& s) { s.zones[1].id = s.zones[0].id; }},
        InconsistentCase{"ThrottleOutOfRange", [](DataCenterSnapshot& s) { s.zones[0].racks[0].throttleFactor = 2.0; }},
        InconsistentCase{"UnknownPolicy", [](DataCenterSnapshot& s) { s.throttlingPolicy = "Nonexistent"; }},
        InconsistentCase{"TransferToMissingZone", [](DataCenterSnapshot& s) { s.transfers.push_back({"Zone-A", "Zone-Z", 5.0}); }},
        InconsistentCase{"ZoneWithoutCoolingUnit", [](DataCenterSnapshot& s) { s.zones[0].units.clear(); }},
        InconsistentCase{"UnsupportedVersion", [](DataCenterSnapshot& s) { s.version = 42; }}),
    [](const ::testing::TestParamInfo<InconsistentCase>& info) { return info.param.name; });
