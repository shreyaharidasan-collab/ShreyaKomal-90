#pragma once

#include <functional>
#include <memory>
#include <string>
#include <vector>

#include "domain/FailoverStrategy.h"
#include "domain/ThrottlingPolicy.h"

namespace cooling {

// Factory Method (creational): the operator, the save file and the tests name a policy or
// strategy as data ("Even", "Capacity weighted") and never construct a concrete class. A new
// policy registers one creator here and then appears in the UI list and in saved files.
class PolicyCatalog {
public:
    using ThrottlingCreator = std::function<std::unique_ptr<ThrottlingPolicy>()>;
    using FailoverCreator = std::function<std::unique_ptr<FailoverStrategy>()>;

    static void registerThrottlingPolicy(const std::string& name, ThrottlingCreator creator);
    static void registerFailoverStrategy(const std::string& name, FailoverCreator creator);

    // Names in registration order, for menus.
    static std::vector<std::string> throttlingPolicyNames();
    static std::vector<std::string> failoverStrategyNames();

    // Both throw std::invalid_argument for an unregistered name.
    static std::unique_ptr<ThrottlingPolicy> createThrottlingPolicy(const std::string& name);
    static std::unique_ptr<FailoverStrategy> createFailoverStrategy(const std::string& name);
};

}  // namespace cooling
