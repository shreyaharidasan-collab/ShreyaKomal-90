#include "domain/WorkloadFactory.h"

#include <map>
#include <stdexcept>
#include <utility>

namespace cooling {
namespace {

std::map<std::string, WorkloadFactory::Creator>& registry() {
    static std::map<std::string, WorkloadFactory::Creator> creators = {
        {"ai_training",
         [](double u) { return std::unique_ptr<Workload>(std::make_unique<AITrainingWorkload>(u)); }},
        {"standard",
         [](double u) { return std::unique_ptr<Workload>(std::make_unique<StandardWorkload>(u)); }},
    };
    return creators;
}

}  // namespace

void WorkloadFactory::registerType(const std::string& type, Creator creator) {
    registry()[type] = std::move(creator);
}

std::vector<std::string> WorkloadFactory::registeredTypes() {
    std::vector<std::string> types;
    for (const auto& entry : registry()) {
        types.push_back(entry.first);
    }
    return types;
}

std::unique_ptr<Workload> WorkloadFactory::create(const std::string& type, double utilization) {
    auto it = registry().find(type);
    if (it == registry().end()) {
        throw std::invalid_argument("Unknown workload type: " + type);
    }
    return it->second(utilization);
}

}  // namespace cooling
