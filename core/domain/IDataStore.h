#pragma once

#include <stdexcept>

#include "domain/Snapshot.h"

namespace cooling {

// Raised by a store when it cannot save, or when what it reads is missing, unreadable or corrupt.
class StoreError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

// External boundary (DP7/DP8). The domain hands over a snapshot and gets one back; where it is
// kept and in what format is the store's business. Implementations: FileDataStore (real) and
// InMemoryDataStore (simulated, also used by the tests).
class IDataStore {
public:
    virtual ~IDataStore() = default;

    // Throws StoreError if the snapshot cannot be written.
    virtual void save(const DataCenterSnapshot& snapshot) = 0;

    // Throws StoreError if nothing is stored or the stored data is damaged.
    virtual DataCenterSnapshot load() = 0;
};

}  // namespace cooling
