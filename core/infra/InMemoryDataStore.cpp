#include "infra/InMemoryDataStore.h"

namespace cooling {

void InMemoryDataStore::save(const DataCenterSnapshot& snapshot) {
    snapshot_ = snapshot;
}

DataCenterSnapshot InMemoryDataStore::load() {
    if (!snapshot_) {
        throw StoreError("Nothing has been saved yet");
    }
    return *snapshot_;
}

}  // namespace cooling
