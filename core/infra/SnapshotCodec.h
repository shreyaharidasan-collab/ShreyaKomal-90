#pragma once

#include <string>

#include "domain/IDataStore.h"

namespace cooling {

// The save-file format (DP8): a versioned, line-based text form of a DataCenterSnapshot. Kept apart
// from file handling so the format can be tested entirely in memory.
std::string encodeSnapshot(const DataCenterSnapshot& snapshot);

// Throws StoreError, with a message that says what is wrong, if the text is truncated, damaged or
// from an unsupported version. Never returns a partly read snapshot.
DataCenterSnapshot decodeSnapshot(const std::string& text);

}  // namespace cooling
