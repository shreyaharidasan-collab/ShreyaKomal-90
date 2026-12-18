#include "infra/FileDataStore.h"

#include <filesystem>
#include <fstream>
#include <sstream>
#include <utility>

#include "infra/SnapshotCodec.h"

namespace cooling {

FileDataStore::FileDataStore(std::string path) : path_(std::move(path)) {}

void FileDataStore::save(const DataCenterSnapshot& snapshot) {
    namespace fs = std::filesystem;
    const std::string temporary = path_ + ".tmp";
    {
        std::ofstream out(temporary, std::ios::trunc);
        if (!out) {
            throw StoreError("Cannot write to " + path_);
        }
        out << encodeSnapshot(snapshot);
        out.flush();
        if (!out) {
            throw StoreError("Writing " + path_ + " failed");
        }
    }
    // Replace the old file only after the new one is completely written.
    std::error_code error;
    fs::rename(temporary, path_, error);
    if (error) {
        fs::remove(temporary, error);
        throw StoreError("Cannot replace " + path_);
    }
}

DataCenterSnapshot FileDataStore::load() {
    std::ifstream in(path_);
    if (!in) {
        throw StoreError("Cannot open " + path_ + ". Check that the file exists.");
    }
    std::ostringstream text;
    text << in.rdbuf();
    return decodeSnapshot(text.str());
}

}  // namespace cooling
