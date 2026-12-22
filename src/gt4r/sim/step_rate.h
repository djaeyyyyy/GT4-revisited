#pragma once

// The race's steps a second. Every race of ours runs at 60. Europe's program steps 50 times a second, and its recordings (the Replay
// Theater's `Rdemo<n>p`, the license tests' `uk*`) hold 50 records a second: those alone are played at its own step, with its
// own step length and step counts (docs/specs/physics.md "The releases").
//
// The rate is taken once, where a race is set up: a StepRate::Scope stands over the set-up, and the session, its drivers, its
// pit stops and the race flow keep the rate they were made under. The session puts it back over its own steps, for the routines that
// have the rate as constants in the program.

#include "base/ee_math.h"

namespace gt4r::sim {

struct StepRate {
    int hz = 60;

    bool fifty() const { return hz == 50; }
    // A step count as each program has it (Europe's are v1.01's x 5/6, rounded one way or the other).
    template <class T> T steps(T at_60, T at_50) const { return fifty() ? at_50 : at_60; }
    gt3r::ee::F seconds() const { return gt3r::ee::F::raw(fifty() ? 0x3CA3D70A : 0x3C888888); }      // a step's length (a unit low)
    gt3r::ee::F a_second() const { return gt3r::ee::F::raw(fifty() ? 0x42480000 : 0x42700000); }     // 50, 60
    gt3r::ee::F half_second() const { return gt3r::ee::F::raw(fifty() ? 0x3D23D70A : 0x3D088888); }  // 1 / 25, 1 / 30: a share of half a second
    float length() const { return fifty() ? 1.0f / 50 : 1.0f / 60; } // a step, seconds (what is ours, and what is only shown)
    int clock_units() const { return fifty() ? 60 : 50; }                                            // of the race clock's 3000 a second

    static StepRate current() { return current_; }

    class Scope;

private:
    static thread_local StepRate current_;
};

class StepRate::Scope {
public:
    explicit Scope(StepRate r) : was_(current_) { current_ = r; }
    ~Scope() { current_ = was_; }
    Scope(const Scope&) = delete;
    Scope& operator=(const Scope&) = delete;

private:
    StepRate was_;
};

} // namespace gt4r::sim
