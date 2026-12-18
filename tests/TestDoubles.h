#pragma once

#include <gmock/gmock.h>

#include <optional>
#include <string>
#include <vector>

#include "domain/CoolingUnit.h"
#include "domain/CoolingZone.h"
#include "domain/FailoverStrategy.h"
#include "domain/IClock.h"
#include "domain/IDataStore.h"
#include "domain/ITemperatureSensor.h"
#include "domain/ThrottlingPolicy.h"

namespace cooling {

// Mocks of the domain's interfaces. Each one replaces a real dependency (a clock, a sensor, a
// file) or a replaceable policy, so a class can be tested alone and its calls can be verified.

class MockClock : public ISimulationClock {
public:
    MOCK_METHOD(double, nowSeconds, (), (const, override));
    MOCK_METHOD(void, advance, (double seconds), (override));
    MOCK_METHOD(void, setNow, (double seconds), (override));
};

class MockTemperatureSensor : public ITemperatureSensor {
public:
    MOCK_METHOD(std::optional<double>, read, (const std::string& zoneId), (override));
};

// The persistence boundary of DP7/DP8.
class MockDataStore : public IDataStore {
public:
    MOCK_METHOD(void, save, (const DataCenterSnapshot& snapshot), (override));
    MOCK_METHOD(DataCenterSnapshot, load, (), (override));
};

class MockThrottlingPolicy : public ThrottlingPolicy {
public:
    MOCK_METHOD(std::vector<ComputeRack*>, selectRacksToThrottle, (CoolingZone & zone), (override));
    MOCK_METHOD(std::string, name, (), (const, override));
};

class MockFailoverStrategy : public FailoverStrategy {
public:
    MOCK_METHOD(std::vector<FailoverTransfer>, planRedistribution,
                (const CoolingZone& source, double loadKw, const std::vector<CoolingZone*>& zones),
                (override));
    MOCK_METHOD(std::string, name, (), (const, override));
};

class MockUnitObserver : public UnitObserver {
public:
    MOCK_METHOD(void, onUnitFailed, (const CoolingUnit& unit), (override));
    MOCK_METHOD(void, onUnitRepaired, (const CoolingUnit& unit), (override));
};

}  // namespace cooling
