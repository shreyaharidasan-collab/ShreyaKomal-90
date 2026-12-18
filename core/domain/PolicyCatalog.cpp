#include "domain/PolicyCatalog.h"

#include <algorithm>
#include <stdexcept>
#include <utility>

namespace cooling {
namespace {

template <typename Creator>
using Registry = std::vector<std::pair<std::string, Creator>>;

Registry<PolicyCatalog::ThrottlingCreator>& throttlingRegistry() {
    static Registry<PolicyCatalog::ThrottlingCreator> creators = {
        {"Load priority", [] { return std::unique_ptr<ThrottlingPolicy>(std::make_unique<LoadPriorityThrottlingPolicy>()); }},
        {"Even", [] { return std::unique_ptr<ThrottlingPolicy>(std::make_unique<EvenThrottlingPolicy>()); }},
    };
    return creators;
}

Registry<PolicyCatalog::FailoverCreator>& failoverRegistry() {
    static Registry<PolicyCatalog::FailoverCreator> creators = {
        {"Nearest zone", [] { return std::unique_ptr<FailoverStrategy>(std::make_unique<NearestZoneFailoverStrategy>()); }},
        {"Capacity weighted", [] { return std::unique_ptr<FailoverStrategy>(std::make_unique<CapacityWeightedFailoverStrategy>()); }},
    };
    return creators;
}

template <typename Creator>
void addOrReplace(Registry<Creator>& registry, const std::string& name, Creator creator) {
    auto it = std::find_if(registry.begin(), registry.end(),
                           [&name](const auto& entry) { return entry.first == name; });
    if (it != registry.end()) {
        it->second = std::move(creator);
    } else {
        registry.emplace_back(name, std::move(creator));
    }
}

template <typename Creator>
std::vector<std::string> namesOf(const Registry<Creator>& registry) {
    std::vector<std::string> names;
    for (const auto& entry : registry) {
        names.push_back(entry.first);
    }
    return names;
}

}  // namespace

void PolicyCatalog::registerThrottlingPolicy(const std::string& name, ThrottlingCreator creator) {
    addOrReplace(throttlingRegistry(), name, std::move(creator));
}

void PolicyCatalog::registerFailoverStrategy(const std::string& name, FailoverCreator creator) {
    addOrReplace(failoverRegistry(), name, std::move(creator));
}

std::vector<std::string> PolicyCatalog::throttlingPolicyNames() {
    return namesOf(throttlingRegistry());
}

std::vector<std::string> PolicyCatalog::failoverStrategyNames() {
    return namesOf(failoverRegistry());
}

std::unique_ptr<ThrottlingPolicy> PolicyCatalog::createThrottlingPolicy(const std::string& name) {
    for (const auto& entry : throttlingRegistry()) {
        if (entry.first == name) {
            return entry.second();
        }
    }
    throw std::invalid_argument("Unknown throttling policy: " + name);
}

std::unique_ptr<FailoverStrategy> PolicyCatalog::createFailoverStrategy(const std::string& name) {
    for (const auto& entry : failoverRegistry()) {
        if (entry.first == name) {
            return entry.second();
        }
    }
    throw std::invalid_argument("Unknown failover strategy: " + name);
}

}  // namespace cooling
