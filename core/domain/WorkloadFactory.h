#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "domain/Workload.h"

namespace cooling {

// Factory Method (creational): callers ask for a workload by name and never name a
// concrete subclass. New workload types register a creator instead of editing callers.
class WorkloadFactory {
public:
    using Creator = std::function<std::unique_ptr<Workload>(double utilization)>;

    static void registerType(const std::string& type, Creator creator);

    static std::vector<std::string> registeredTypes();

    // Throws std::invalid_argument for an unregistered type.
    static std::unique_ptr<Workload> create(const std::string& type, double utilization);
};

}  // namespace cooling
