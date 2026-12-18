#pragma once

#include <string>

#include "domain/IDataStore.h"

namespace cooling {

// Real persistence boundary (DP7/DP8). Writes a versioned, line-based text file; the format is
// private to this class. A missing, truncated or damaged file is reported with a StoreError that
// says what is wrong, and nothing is partly loaded.
class FileDataStore final : public IDataStore {
public:
    explicit FileDataStore(std::string path);

    void save(const DataCenterSnapshot& snapshot) override;
    DataCenterSnapshot load() override;

private:
    std::string path_;
};

}  // namespace cooling
