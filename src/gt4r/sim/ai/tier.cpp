#include "gt4r/sim/ai/tier.h"

#include "gt4r/sim/ai/drivers.h"

namespace gt4r::sim::ai {

using gt3r::ee::F;

namespace {

bool same_name(std::string_view a, std::string_view lower) {
    if (a.size() != lower.size()) return false;
    for (size_t i = 0; i < a.size(); ++i) {
        char c = a[i];
        if (c >= 'A' && c <= 'Z') c = char(c - 'A' + 'a');
        if (c != lower[i]) return false;
    }
    return true;
}

// A fixed number in [-1, 1) for a grid index and a salt (an integer hash: the same on every CPU).
F spread_unit(int index, u32 salt) {
    u32 x = u32(index + 1) * 2654435761u ^ salt;
    x ^= x >> 15, x *= 2246822519u, x ^= x >> 13, x *= 3266489917u, x ^= x >> 16;
    return gt3r::ee::int_to_f(gt3r::s32(x & 0xFFFF) - 32768) / F::raw(0x47000000);
}

// A per-driver factor from scale x (1 +- spread), the upper end held at 1: a factor above 1 brakes later or corners
// faster than the program's own driver, which is where the tiers ran wide. The range is squeezed, not clipped, so the
// drivers stay different from each other.
F spread_factor(F scale, F spread, F unit) {
    const F one(1.0f), half(0.5f);
    F hi = scale * (one + spread);
    if (one < hi) hi = one;
    const F lo = scale * (one - spread);
    return lo + (hi - lo) * ((unit + one) * half);
}

// The speed (m/s) at which Params::downforce is read to class a car (downforce x v^2 is the share of the car's weight
// added by the air), squared: 70 m/s.
const F kAeroSpeed2(4900.0f);

// Below this speed (m/s) the throttle is not limited: a start from the grid or a pit exit is the program's.
const F kLaunchSpeed = F::raw(0x41000000); // 8
// A pedal this light is the program's rolling brake, not a braking: left as it is.
const F kLightBrake = F::raw(0x3DCCCCCD); // 0.1
// The brake pedal's share above which the throttle is lifted (no overlap).
const F kBrakeOverlap = F::raw(0x3D4CCCCD); // 0.05
// A car at the limit of its tires and still well over its target keeps this much brake (ramped in from 2 to 10 m/s over).
const F kMinBrake = F::raw(0x3E4CCCCD); // 0.2
// The pedal rise limit of an urgent braking (1/s): the full pedal in one 60 Hz step, as the program's planner assumes.
const F kUrgentAttack = F::raw(0x42700000); // 60
// Above this speed (m/s) the brake's proportional range narrows: the same m/s over the target is more metres lost.
const F kRangeSpeed = F::raw(0x41F00000); // 30

} // namespace

AiTier parse_tier(std::string_view name) {
    static constexpr std::string_view names[kAiTiers] = {"exact", "normal", "hard", "aggressive", "pro"};
    for (int i = 0; i < kAiTiers; ++i)
        if (same_name(name, names[i])) return AiTier(i);
    return AiTier::Exact;
}

const char* tier_name(AiTier t) {
    switch (t) {
    case AiTier::Normal: return "normal";
    case AiTier::Hard: return "hard";
    case AiTier::Aggressive: return "aggressive";
    case AiTier::Pro: return "pro";
    default: return "exact";
    }
}

const TierProfile& profile(AiTier t) {
    // Exact's row is the identity (what a caller reading it for a check sees); tune and shape are never called for it.
    //                 brake  corner  b.spr  c.spr  grip   attack release floor  range  rise  rubber
    static const TierProfile table[kAiTiers] = {
        {F(1.00f), F(1.00f), F(0.00f), F(0.00f), F(1.00f), F(1e6f), F(1e6f), F(1.00f), F(1.0f), F(1e6f), false},
        // Normal: earlier braking, clear corner margin, progressive yet safe pedals.
        {F(0.90f), F(0.92f), F(0.04f), F(0.025f), F(0.86f), F(10.0f), F(8.0f), F(0.60f), F(5.0f), F(1.4f), false},
        // Hard: balanced pace, firm braking bite, clean exit.
        {F(0.96f), F(0.97f), F(0.02f), F(0.015f), F(0.92f), F(14.0f), F(7.0f), F(0.65f), F(4.0f), F(2.0f), false},
        // Aggressive: slightly later brake without overshooting GT4 racing line limits.
        {F(1.00f), F(1.00f), F(0.025f), F(0.02f), F(0.94f), F(18.0f), F(9.0f), F(0.70f), F(3.5f), F(2.8f), false},
        // Pro: near the limit, controlled trail into the apex, smallest spread, no rubber band.
        {F(1.00f), F(1.00f), F(0.01f), F(0.005f), F(0.96f), F(17.0f), F(5.5f), F(0.60f), F(3.0f), F(2.3f), true},
    };
    const int i = int(t);
    return table[i >= 0 && i < kAiTiers ? i : 0];
}

CarClass classify(F downforce, bool loose_course) {
    if (loose_course) return CarClass::Loose;
    const F share = downforce * kAeroSpeed2;
    // (to be checked against the game's cars: log Params::downforce for a prototype, a GT car and a road car)
    if (!(share < F(0.50f))) return CarClass::Downforce;
    if (!(share < F(0.15f))) return CarClass::Gt;
    return CarClass::Road;
}

const ClassProfile& class_profile(CarClass c) {
    //                  brake    corner   attack   release  rise     grip     gap      decel
    static const ClassProfile table[4] = {
        {F(0.97f), F(0.98f), F(0.85f), F(0.90f), F(0.85f), F(0.97f), F(1.00f), F(7.0f)},  // Road
        {F(1.00f), F(1.00f), F(1.00f), F(1.00f), F(1.00f), F(1.00f), F(1.00f), F(8.0f)},  // Gt
        {F(1.00f), F(0.99f), F(1.30f), F(1.15f), F(1.15f), F(1.02f), F(1.30f), F(10.0f)}, // Downforce
        {F(0.95f), F(0.97f), F(0.80f), F(0.78f), F(0.75f), F(0.94f), F(1.15f), F(5.0f)},  // Loose
    };
    const int i = int(c);
    return table[i >= 0 && i < 4 ? i : 1];
}

TierProfile profile(AiTier t, CarClass c) {
    TierProfile out = profile(t);
    if (t == AiTier::Exact) return out;
    const ClassProfile& k = class_profile(c);
    out.brake_scale = out.brake_scale * k.brake_scale;
    out.corner_scale = out.corner_scale * k.corner_scale;
    out.brake_attack = out.brake_attack * k.attack_scale;
    out.brake_release = out.brake_release * k.release_scale;
    out.throttle_rise = out.throttle_rise * k.rise_scale;
    F g = out.grip_use * k.grip_scale;
    const F g_max(0.98f);
    if (g_max < g) g = g_max;
    out.grip_use = g;
    return out;
}

void tune(Params& p, AiTier t, int grid_index, CarClass c) {
    if (t == AiTier::Exact) return;
    const TierProfile pr = profile(t, c);
    p.brake = p.brake * spread_factor(pr.brake_scale, pr.brake_spread, spread_unit(grid_index, 0x9E37u));
    p.corner_scale = p.corner_scale * spread_factor(pr.corner_scale, pr.corner_spread, spread_unit(grid_index, 0x85EBu));
}

LapRhythm lap_rhythm(AiTier t, int grid_index, int lap, bool cold_tires) {
    const F one(1.0f);
    if (t == AiTier::Exact) return {one, one};
    // Per-tier deterministic lap-to-lap pace jitter amplitude & cold-tire opening-lap caution.
    //                               Exact     Normal     Hard       Aggressive Pro
    static const F kJitter[kAiTiers] = {F(0.0f), F(0.020f), F(0.012f), F(0.015f), F(0.005f)};
    static const F kColdBrk[kAiTiers] = {F(1.0f), F(0.950f), F(0.965f), F(0.975f), F(0.980f)};
    static const F kColdCrn[kAiTiers] = {F(1.0f), F(0.965f), F(0.975f), F(0.982f), F(0.988f)};
    const int ti = int(t) >= 0 && int(t) < kAiTiers ? int(t) : 0;
    const int key = grid_index * 31 + (lap > 0 ? lap : 0) * 131;
    const F jb = spread_unit(key, 0x51F1u) * kJitter[ti];
    const F jc = spread_unit(key, 0xC2B2u) * kJitter[ti];
    F b = one + jb;
    F c = one + jc;
    if (cold_tires) {
        b = b * kColdBrk[ti];
        c = c * kColdCrn[ti];
    }
    return {b, c};
}

F hazard_speed(F hazard_v, F gap, F decel) {
    F room = gap - F(10.0f);
    if (room < F()) room = F();
    return gt3r::ee::sqrt(hazard_v * hazard_v + (decel + decel) * room);
}

void shape(const TierProfile& p, const PedalInput& in, PedalState& st, F& brake, F& throttle) {
    const F zero, one(1.0f), half(0.5f);

    // The friction circle: what the cornering leaves of the tires' grip for the brake, sqrt(1 - lat^2). The tier's comfort
    // (grip_use) is not taken off the brake: tune() already slows its arcs, and taking both left a car in its own planned
    // corner with almost no brake.
    F lat = in.lateral_use < zero ? -in.lateral_use : in.lateral_use;
    if (one < lat) lat = one;
    F u = lat / p.grip_use;
    if (one < u) u = one;
    const F real = gt3r::ee::sqrt(one - lat * lat);
    const F excess = in.speed - in.target;
    F urgent = (excess - F(2.0f)) / F(8.0f);
    if (urgent < zero) urgent = zero;
    else if (one < urgent) urgent = one;
    const F least = kMinBrake * urgent;
    const F budget = real < least ? least : real;

    // The brake: proportional to the speed over the target (it fades into the apex), within the budget. The proportion is
    // centred on the target (half its range above it): the program plans its braking point for the full pedal, and a pedal
    // that has already faded by the time the car is at the target would arrive over it.
    F want = brake;
    if (kLightBrake < brake) {
        F range = p.brake_range;
        if (kRangeSpeed < in.speed) {
            F k = kRangeSpeed / in.speed;
            if (k < half) k = half;
            range = range * k;
        }
        F ramp = (excess + range * half) / range;
        if (ramp < zero) ramp = zero;
        else if (one < ramp) ramp = one;
        want = brake * (p.brake_floor + (one - p.brake_floor) * ramp);
    }
    // The pedal's slew (the fall is the trail), then the budget at once: a lock is never waited out.
    // The rise limit opens with the overspeed: progressive near the target, immediate at a braking point.
    F hurry = excess / p.brake_range;
    if (hurry < zero) hurry = zero;
    else if (one < hurry) hurry = one;
    const F attack = p.brake_attack + (kUrgentAttack - p.brake_attack) * hurry;
    F out = want;
    const F lo = st.brake - p.brake_release * in.dt, hi = st.brake + attack * in.dt;
    if (out < lo) out = lo;
    if (hi < out) out = hi;
    if (budget < out) out = budget;
    if (out < zero) out = zero;
    st.brake = brake = out;

    // The throttle: off while on the brake, then no faster than the rise (slower while loaded sideways).
    if (kBrakeOverlap < out) throttle = zero;
    if (in.speed < kLaunchSpeed) {
        st.throttle = throttle;
        return;
    }
    const F rise = p.throttle_rise * (one - half * u);
    const F cap = st.throttle + rise * in.dt;
    if (cap < throttle) throttle = cap;
    st.throttle = throttle;
}

} // namespace gt4r::sim::ai
