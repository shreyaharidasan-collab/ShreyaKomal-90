#pragma once

namespace cooling {

// External boundary (DP7): the domain only ever asks "what time is it?".
class IClock {
public:
    virtual ~IClock() = default;
    virtual double nowSeconds() const = 0;
};

// A clock the simulation can drive manually, which keeps runs deterministic.
class ISimulationClock : public IClock {
public:
    virtual void advance(double seconds) = 0;
    // Used when a saved simulation is loaded, so time resumes where it stopped.
    virtual void setNow(double seconds) = 0;
};

}  // namespace cooling
