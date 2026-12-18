#pragma once

#include <optional>

#include "domain/IDataStore.h"

namespace cooling {

// Simulated persistence boundary (DP7): keeps the snapshot in memory. Used by the tests and
// whenever no file is wanted.
class InMemoryDataStore final : public IDataStore {
public:
    void save(const DataCenterSnapshot& snapshot) override;
    DataCenterSnapshot load() override;

    bool hasData() const { return snapshot_.has_value(); }

private:
    std::optional<DataCenterSnapshot> snapshot_;
};

}  // namespace cooling
