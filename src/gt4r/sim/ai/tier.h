#pragma once

// Opt-in AI difficulty tiers (Phase 1: pace, braking and throttle shaping).
//
// AiTier::Exact (the default) is the program's own driver, bit for bit: nothing here runs. The other tiers only
//  - change a computer driver's Params once, when the driver is set up (tune), by tier and by the car's class, and
//  - shape the driver's finished pedal outputs each step (shape), after the program's decision and before the car reads them.
// Both work in the engine's EE arithmetic (gt3r::ee::F), so a tier races the same on every CPU (x86 or ARM64: no host
// float operation is involved), and neither allocates: a tier's whole state is a PedalState per driver.
//
// The traffic safety layer a tier may switch on (Pace::tier_safety, drivers.cpp) is not in this file: its speed cap is
// (hazard_speed, EE arithmetic), but its geometry queries use host floats as AiMode::Enhanced's do.

#include "base/ee_float.h"
#include "gt4r/base/types.h"

#include <string_view>

namespace gt4r::sim::ai {

struct Params;

enum class AiTier : u8 { Exact = 0, Normal, Hard, Aggressive, Pro };

constexpr int kAiTiers = 5;

// "exact", "normal", "hard", "aggressive", "pro" (case-insensitive); anything else: Exact.
AiTier parse_tier(std::string_view name);
const char* tier_name(AiTier t);

// What makes a tier. Constants only (built once, read each step).
struct TierProfile {
    using F = gt3r::ee::F;
    F brake_scale;      // x Params::brake (above 1 brakes later; below 1 lifts early and brakes sooner)
    F corner_scale;     // x Params::corner_scale (the arcs' speeds)
    F brake_spread;     // +- share of brake_scale, fixed per driver (grid index)
    F corner_spread;    // +- share of corner_scale, fixed per driver
    F grip_use;         // the lateral share of the grip past which the throttle is eased (0..1)
    F brake_attack;     // pedal rise limit, 1/s
    F brake_release;    // pedal fall limit, 1/s (a low one is a long trail)
    F brake_floor;      // the pedal's share while over the target speed, however little
    F brake_range;      // m/s over the target for the full pedal
    F throttle_rise;    // throttle rise limit, 1/s
    bool no_rubber_band; // the race's rubber band does not act on the field
};

const TierProfile& profile(AiTier t);

// The car's class as far as its physics tell it: the aerodynamic load (Params::downforce) and the course's surface. There
// is no rally or prototype flag in the data; a rally car on a paved course is classed by its aerodynamics like any other.
enum class CarClass : u8 { Road = 0, Gt, Downforce, Loose };

// What a class changes in a tier. Every scale of brake and corner is 1 at most (a class only adds margin). Gt is the
// identity, with the hazard values AiMode::Enhanced has used.
struct ClassProfile {
    using F = gt3r::ee::F;
    F brake_scale;   // x TierProfile::brake_scale
    F corner_scale;  // x TierProfile::corner_scale
    F attack_scale;  // x TierProfile::brake_attack
    F release_scale; // x TierProfile::brake_release (trail-brake fade per class)
    F rise_scale;    // x TierProfile::throttle_rise
    F grip_scale;    // x TierProfile::grip_use (lateral confidence per class)
    F gap_scale;     // x the distance at which a driver moves round a slow car
    F hazard_decel;  // m/s^2 planned when slowing for a slow car
};

CarClass classify(gt3r::ee::F downforce, bool loose_course);
const ClassProfile& class_profile(CarClass c);

// The tier's row with the class's pedal shaping in it (by value: no allocation).
TierProfile profile(AiTier t, CarClass c);

// A driver's Params for the tier and class, once at set-up. Per-driver spread by grid index (the same race every time);
// brake and corner never above the program's own value (factor 1).
void tune(Params& p, AiTier t, int grid_index, CarClass c = CarClass::Gt);

// Phase 2: deterministic per-lap rhythm & opening-lap cold-tire caution (EE arithmetic, zero allocation).
struct LapRhythm {
    gt3r::ee::F brake;
    gt3r::ee::F corner;
};
LapRhythm lap_rhythm(AiTier t, int grid_index, int lap, bool cold_tires);

// The speed (m/s) from which `decel` reaches a car at `hazard_v` 10 m short of it, `gap` m ahead.
gt3r::ee::F hazard_speed(gt3r::ee::F hazard_v, gt3r::ee::F gap, gt3r::ee::F decel);

// One driver's pedals as last output (the slew limits' memory).
struct PedalState {
    gt3r::ee::F brake, throttle;
};

struct PedalInput {
    using F = gt3r::ee::F;
    F speed;       // m/s, the car's
    F target;      // m/s, the speed the driver aims at (the arc's, or the next braking point's)
    F lateral_use; // the lateral share of the grip with downforce, 0..1 and above (0: straight)
    F dt;          // s
};

// The program's wanted brake and throttle (`brake`, `throttle`, in and out) shaped by the tier:
//  - grip: the brake is capped to what the friction circle leaves after the cornering (sqrt(1 - lat^2), lat the lateral
//    use), with a small minimum while well over the target;
//  - trail: the pedal is proportional to how far the car is over its target speed, so it fades into the apex, and it
//    falls no faster than brake_release (the cap above still acts at once);
//  - exit: the throttle rises no faster than throttle_rise, slower while the car is loaded sideways.
void shape(const TierProfile& p, const PedalInput& in, PedalState& st, gt3r::ee::F& brake, gt3r::ee::F& throttle);

} // namespace gt4r::sim::ai
