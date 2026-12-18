#pragma once

#include "domain/Types.h"

namespace cooling {

// What a lifecycle state is told about the zone on each evaluation. The zone does the timing
// (how long a condition has held); the state only decides what that means.
struct ZoneSignals {
    bool warningSustained;   // above the warning threshold for the warning window
    bool breachSustained;    // above the critical threshold for the breach window (BR1)
    bool recoverySustained;  // below the warning threshold for the recovery window (BR4)
    bool belowCritical;      // currently below the critical threshold
};

// The only things a state may ask of the zone. Keeps the states free of zone internals.
class ZoneLifecycleContext {
public:
    virtual ~ZoneLifecycleContext() = default;
    virtual void moveTo(ZoneState next) = 0;
    virtual void applyThrottling() = 0;
};

// State pattern (DP3): one object per lifecycle state, each owning its own rules.
// States hold no data, so one shared instance per state is enough.
class ZoneLifecycleState {
public:
    virtual ~ZoneLifecycleState() = default;

    virtual ZoneState id() const = 0;
    virtual bool allowsTransitionTo(ZoneState next) const = 0;
    virtual void evaluate(const ZoneSignals& inputs, ZoneLifecycleContext& zone) const = 0;

    // The shared instance for a state.
    static const ZoneLifecycleState& of(ZoneState state);
};

}  // namespace cooling
