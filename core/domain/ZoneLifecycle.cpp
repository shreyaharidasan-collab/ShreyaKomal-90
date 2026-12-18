#include "domain/ZoneLifecycle.h"

namespace cooling {
namespace {

class NormalState final : public ZoneLifecycleState {
public:
    ZoneState id() const override { return ZoneState::Normal; }
    bool allowsTransitionTo(ZoneState next) const override { return next == ZoneState::Warning; }
    void evaluate(const ZoneSignals& inputs, ZoneLifecycleContext& zone) const override {
        if (inputs.warningSustained) {
            zone.moveTo(ZoneState::Warning);
        }
    }
};

class WarningState final : public ZoneLifecycleState {
public:
    ZoneState id() const override { return ZoneState::Warning; }
    bool allowsTransitionTo(ZoneState next) const override {
        return next == ZoneState::Normal || next == ZoneState::Critical;
    }
    void evaluate(const ZoneSignals& inputs, ZoneLifecycleContext& zone) const override {
        if (inputs.breachSustained) {
            zone.moveTo(ZoneState::Critical);
        } else if (inputs.recoverySustained) {
            zone.moveTo(ZoneState::Normal);
        }
    }
};

// The breach is confirmed: mitigate, then move on. Visible for exactly one evaluation.
class CriticalState final : public ZoneLifecycleState {
public:
    ZoneState id() const override { return ZoneState::Critical; }
    bool allowsTransitionTo(ZoneState next) const override { return next == ZoneState::Throttled; }
    void evaluate(const ZoneSignals&, ZoneLifecycleContext& zone) const override {
        zone.applyThrottling();
        zone.moveTo(ZoneState::Throttled);
    }
};

class ThrottledState final : public ZoneLifecycleState {
public:
    ZoneState id() const override { return ZoneState::Throttled; }
    bool allowsTransitionTo(ZoneState next) const override { return next == ZoneState::Recovering; }
    void evaluate(const ZoneSignals& inputs, ZoneLifecycleContext& zone) const override {
        if (inputs.belowCritical) {
            zone.moveTo(ZoneState::Recovering);
        }
    }
};

class RecoveringState final : public ZoneLifecycleState {
public:
    ZoneState id() const override { return ZoneState::Recovering; }
    bool allowsTransitionTo(ZoneState next) const override {
        return next == ZoneState::Normal || next == ZoneState::Critical;
    }
    void evaluate(const ZoneSignals& inputs, ZoneLifecycleContext& zone) const override {
        if (inputs.breachSustained) {
            zone.moveTo(ZoneState::Critical);
        } else if (inputs.recoverySustained) {
            zone.moveTo(ZoneState::Normal);
        }
    }
};

}  // namespace

const ZoneLifecycleState& ZoneLifecycleState::of(ZoneState state) {
    static const NormalState normal;
    static const WarningState warning;
    static const CriticalState critical;
    static const ThrottledState throttled;
    static const RecoveringState recovering;
    switch (state) {
        case ZoneState::Normal:
            return normal;
        case ZoneState::Warning:
            return warning;
        case ZoneState::Critical:
            return critical;
        case ZoneState::Throttled:
            return throttled;
        case ZoneState::Recovering:
            return recovering;
    }
    return normal;
}

}  // namespace cooling
