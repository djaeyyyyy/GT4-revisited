// The computer drivers' difficulty tiers (sim/ai/tier.h), without a disc: synthetic corners in memory.
//
//  - Exact is the identity: the tier code changes nothing in its Params and the profile holds no rubber-band switch.
//  - The four tiers differ the way their profiles say (braking factor, arcs' speeds, spread by driver, pedal slews, rubber band).
//  - A car entering a fast corner too quick, or already in one, never asks the tires for more than they have, and the pedals
//    move by bounded steps; a steady oval holds its speed without the brake chattering; the throttle comes back gradually.
// The plant is a point mass with a friction circle (host floats are fine here: only the tier's own code, in EE arithmetic, is
// under test). That the Exact driver is bit-identical inside a race needs the discs (gt4r_diff and the lockstep tests).

#include "test_framework.h"

#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/tier.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace gt4r;
using namespace gt4r::sim::ai;
using gt3r::ee::F;

namespace {

constexpr float kDt = 1.0f / 60.0f;
constexpr float kMuG = 1.2f * 9.81f; // the tires' grip, m/s^2 (a road car on good tires)
// The share of that grip the program plans its braking points with (it leaves itself a margin); a brake factor over 1 spends
// it, one under 1 adds to it. An assumption of this model: the real margin is known only from racing the real program.
constexpr float kPlanned = 0.85f;

struct Run {
    int overruns = 0;           // steps the tires were asked for more than they have (the friction circle's > 1.001)
    int brake_onsets = 0;       // steps the pedal went from off (< 0.05) to on
    float worst_rise = 0;       // the largest pedal rise in a step
    float worst_unbudgeted_fall = 0; // the largest pedal fall in a step beyond what the release and the budget explain
    float worst_throttle_rise = 0;
    float first_brake_at = -1;  // distance to the corner when the pedal first passed 0.5 (m)
    float v_end = 0, v_min = 1e9f, v_max = 0;
    float throttle_end = 0;
};

// The program's own decision, as the exact driver makes it: the brake all or nothing about the target speed, the throttle all
// or nothing the other way (what shape() is given to shape).
struct Wish {
    float brake, throttle;
};
Wish wish(float v, float target) { return v > target ? Wish{1.0f, 0.0f} : Wish{0.0f, 1.0f}; }

// One car on a straight of `approach` metres into a corner of radius `radius` (0: no corner), `steps` steps, from `v0`.
// `target` is the arc's speed; `tier` null: the raw all-or-nothing pedals.
Run drive(const TierProfile* tier, float v0, float approach, float radius, float target, int steps, bool start_in_corner = false) {
    Run r;
    PedalState st;
    float v = v0, x = start_in_corner ? 0 : -approach; // x: the metres to the corner's start, negative before it
    float brake_prev = 0, throttle_prev = 0;
    for (int i = 0; i < steps; ++i) {
        const bool in_corner = radius > 0 && x >= 0;
        const float lateral = in_corner ? v * v / radius : 0;
        const float use = lateral / kMuG;
        // The braking point: the distance the car needs from v to the target at the tires' full braking, with the tier's factor.
        float aim = in_corner ? target : 1e9f;
        if (!in_corner && radius > 0) {
            float need = std::max(0.0f, (v * v - target * target) / (2 * kMuG * kPlanned));
            const float kb = tier ? tier->brake_scale.host() : 1.0f;
            need /= kb;
            if (-x < need + 0.5f) aim = target;
        }
        Wish w = wish(v, aim);
        F b(w.brake), t(w.throttle);
        if (tier) shape(*tier, PedalInput{F(v), F(aim > 1e8f ? 100.0f : aim), F(use), F(kDt)}, st, b, t);
        float brake = b.host(), throttle = t.host();
        // The tires: the brake's share of the grip with the cornering's must stay in the circle.
        const float along = brake * kMuG;
        const float usage = std::sqrt(along * along + lateral * lateral) / kMuG;
        if (usage > 1.001f) ++r.overruns;
        if (brake - brake_prev > r.worst_rise) r.worst_rise = brake - brake_prev;
        if (brake_prev < 0.05f && brake >= 0.05f) ++r.brake_onsets;
        if (r.first_brake_at < 0 && brake > 0.5f) r.first_brake_at = -x;
        if (v > 8.0f && throttle - throttle_prev > r.worst_throttle_rise) r.worst_throttle_rise = throttle - throttle_prev;
        if (tier) {
            const float u = std::min(1.0f, use / tier->grip_use.host());
            const float budget_now = std::sqrt(std::max(0.0f, 1 - u * u));
            const float allowed = tier->brake_release.host() * kDt + std::max(0.0f, brake_prev - budget_now);
            r.worst_unbudgeted_fall = std::max(r.worst_unbudgeted_fall, (brake_prev - brake) - allowed);
        }
        brake_prev = brake, throttle_prev = throttle;
        v += (-brake * kMuG + throttle * 0.5f * kMuG) * kDt;
        if (v < 0) v = 0;
        x += v * kDt;
        r.v_min = std::min(r.v_min, v), r.v_max = std::max(r.v_max, v);
    }
    r.v_end = v, r.throttle_end = throttle_prev;
    return r;
}

const AiTier kAll[] = {AiTier::Normal, AiTier::Hard, AiTier::Aggressive, AiTier::Pro};

} // namespace

TEST(ai_tier_names_and_default) {
    CHECK(parse_tier("exact") == AiTier::Exact);
    CHECK(parse_tier("Normal") == AiTier::Normal);
    CHECK(parse_tier("HARD") == AiTier::Hard);
    CHECK(parse_tier("aggressive") == AiTier::Aggressive);
    CHECK(parse_tier("Pro") == AiTier::Pro);
    CHECK(parse_tier("") == AiTier::Exact);
    CHECK(parse_tier("pro ") == AiTier::Exact);
    CHECK(parse_tier("expert") == AiTier::Exact);
    for (AiTier t : kAll) CHECK(parse_tier(tier_name(t)) == t);
    CHECK(Pace{}.tier == AiTier::Exact); // a race built the old way is the program's drivers
}

// Exact changes nothing: tune() leaves a driver's Params as they were, bit for bit, whatever the grid index.
TEST(ai_tier_exact_leaves_params_alone) {
    Params base;
    base.brake = F(1.37f), base.corner_scale = F(0.93f), base.corner_offset = F(-0.4f), base.yaw_gain = F(2.2f);
    base.steer_rate = F(1.2f), base.look_min = F(11.0f), base.look_max = F(52.0f), base.sat_brake = F(0.7f);
    for (int index = 0; index < 64; ++index) {
        Params p = base;
        tune(p, AiTier::Exact, index);
        CHECK(p.brake.bits == base.brake.bits);
        CHECK(p.corner_scale.bits == base.corner_scale.bits);
        CHECK(p.corner_offset.bits == base.corner_offset.bits);
        CHECK(p.yaw_gain.bits == base.yaw_gain.bits);
        CHECK(p.steer_rate.bits == base.steer_rate.bits);
        CHECK(p.look_min.bits == base.look_min.bits && p.look_max.bits == base.look_max.bits);
        CHECK(p.sat_brake.bits == base.sat_brake.bits);
    }
    CHECK(!profile(AiTier::Exact).no_rubber_band);
    for (AiTier t : kAll) CHECK(!(t != AiTier::Pro && profile(t).no_rubber_band));
    CHECK(profile(AiTier::Pro).no_rubber_band);
}

// The tiers' profiles in the order they promise, over a field of 24 drivers.
TEST(ai_tier_profiles_differ_as_described) {
    float mean_brake[kAiTiers] = {}, mean_corner[kAiTiers] = {}, span_brake[kAiTiers] = {};
    for (AiTier t : kAll) {
        float lo = 1e9f, hi = -1e9f;
        for (int index = 0; index < 24; ++index) {
            Params p;
            tune(p, t, index);
            Params again;
            tune(again, t, index);
            CHECK(again.brake.bits == p.brake.bits && again.corner_scale.bits == p.corner_scale.bits); // the same driver every race
            mean_brake[int(t)] += p.brake.host() / 24, mean_corner[int(t)] += p.corner_scale.host() / 24;
            lo = std::min(lo, p.brake.host()), hi = std::max(hi, p.brake.host());
        }
        span_brake[int(t)] = hi - lo;
    }
    const int N = int(AiTier::Normal), H = int(AiTier::Hard), A = int(AiTier::Aggressive), P = int(AiTier::Pro);
    // Late braking and a faster arc rise from Normal to Aggressive.
    CHECK(mean_brake[N] < mean_brake[H] && mean_brake[H] < mean_brake[A]);
    CHECK(mean_corner[N] < mean_corner[H] && mean_corner[H] < mean_corner[A]);
    CHECK(mean_brake[N] < 1.0f && mean_brake[A] > 1.0f); // Normal brakes sooner than the program, Aggressive later
    // Pro is the most consistent of the four; Normal and Aggressive vary more.
    CHECK(span_brake[P] < span_brake[H] && span_brake[H] < span_brake[N] && span_brake[N] <= span_brake[A]);
    CHECK(span_brake[P] < 0.03f);
    // Pro's pedal falls slowest (the longest trail); Aggressive's rises fastest.
    CHECK(profile(AiTier::Pro).brake_release.host() < profile(AiTier::Hard).brake_release.host());
    CHECK(profile(AiTier::Aggressive).brake_attack.host() > profile(AiTier::Pro).brake_attack.host());
    CHECK(profile(AiTier::Normal).brake_attack.host() < profile(AiTier::Hard).brake_attack.host());
    // Grip willingly used: Normal the least, Pro the most.
    CHECK(profile(AiTier::Normal).grip_use.host() < profile(AiTier::Hard).grip_use.host());
    CHECK(profile(AiTier::Hard).grip_use.host() < profile(AiTier::Aggressive).grip_use.host());
    CHECK(profile(AiTier::Aggressive).grip_use.host() < profile(AiTier::Pro).grip_use.host());
    // Normal eases the throttle out slowest.
    CHECK(profile(AiTier::Normal).throttle_rise.host() < profile(AiTier::Hard).throttle_rise.host());
    // Only Pro goes without the rubber band.
    for (AiTier t : kAll) CHECK(profile(t).no_rubber_band == (t == AiTier::Pro));
}

// A fast corner (R = 120 m, 37.6 m/s the limit) taken at 70 m/s: the all-or-nothing brake asks too much of the tires the
// moment the car is in the corner and still over its arc speed; every tier stays inside the friction circle, with bounded
// pedal steps, and gets down to the arc.
TEST(ai_tier_no_lock_in_a_fast_corner) {
    const float radius = 120.0f, limit = std::sqrt(kMuG * radius), arc = limit * 0.90f;
    // The raw pedals from 97% of the limit, already in the corner, the arc 90%: the tires are over-asked (so the check bites).
    const Run raw = drive(nullptr, limit * 0.97f, 0, radius, arc, 360, true);
    CHECK(raw.overruns > 0);
    std::printf("    raw        in-corner: v_end %.1f, overruns %d\n", raw.v_end, raw.overruns);
    for (AiTier t : kAll) {
        const TierProfile& p = profile(t);
        // (a) Already in the corner at 97% of the limit, the arc 90%.
        const Run in = drive(&p, limit * 0.97f, 0, radius, arc, 360, true);
        // (b) Arriving at 70 m/s from a 400 m straight, the braking point from the tier's brake factor.
        const Run entry = drive(&p, 70.0f, 400.0f, radius, arc, 900);
        for (const Run& r : {in, entry}) {
            CHECK(r.overruns == 0);
            CHECK(r.worst_rise <= p.brake_attack.host() * kDt + 1e-4f);
            CHECK(r.worst_unbudgeted_fall <= 1e-4f);
        }
        CHECK(in.v_end <= arc + 1.0f);                                       // it does slow to the arc
        CHECK(entry.v_end >= arc * 0.92f && entry.v_end <= arc + 1.0f);      // and it neither overshoots nor crawls
        std::printf("    %-10s in-corner: v_end %.1f, overruns %d | entry: first brake %.0f m before, v_end %.1f, overruns %d\n", tier_name(t),
                    in.v_end, in.overruns, entry.first_brake_at, entry.v_end, entry.overruns);
    }
    // Late braking: Aggressive's pedal comes later than Normal's on the same straight.
    const Run normal = drive(&profile(AiTier::Normal), 70.0f, 400.0f, radius, arc, 900);
    const Run aggressive = drive(&profile(AiTier::Aggressive), 70.0f, 400.0f, radius, arc, 900);
    CHECK(normal.first_brake_at > aggressive.first_brake_at);
}

// An oval's steady corner (a target a little under the limit): the pedal does not chatter.
TEST(ai_tier_oval_holds_its_speed) {
    const float radius = 200.0f, limit = std::sqrt(kMuG * radius), arc = limit * 0.98f;
    const Run raw = drive(nullptr, arc, 0, radius, arc, 1200, true);
    for (AiTier t : kAll) {
        const Run r = drive(&profile(t), arc, 0, radius, arc, 1200, true);
        CHECK(r.overruns == 0);
        CHECK(r.brake_onsets <= raw.brake_onsets); // never more brake taps than the all-or-nothing pedal
        CHECK(r.v_max - r.v_min <= raw.v_max - raw.v_min + 0.01f);
        CHECK(r.v_min >= arc * 0.97f);             // no mid-corner speed drop
        std::printf("    %-10s oval: brake taps %d (raw %d), speed band %.2f m/s (raw %.2f)\n", tier_name(t), r.brake_onsets, raw.brake_onsets,
                    r.v_max - r.v_min, raw.v_max - raw.v_min);
    }
}

// Out of a corner onto a straight: the throttle comes back by bounded steps and reaches full.
TEST(ai_tier_throttle_comes_back_gradually) {
    for (AiTier t : kAll) {
        const TierProfile& p = profile(t);
        PedalState st;
        float prev = 0, worst = 0;
        float use = 0.9f; // loaded sideways, then the car unwinds
        int full_at = -1;
        for (int i = 0; i < 360; ++i) {
            use = std::max(0.0f, use - 0.006f);
            F b, th(1.0f);
            shape(p, PedalInput{F(40.0f), F(60.0f), F(use), F(kDt)}, st, b, th);
            worst = std::max(worst, th.host() - prev);
            prev = th.host();
            if (full_at < 0 && prev >= 0.999f) full_at = i;
            CHECK(b.host() == 0.0f);
        }
        CHECK(worst <= p.throttle_rise.host() * kDt + 1e-4f);
        CHECK(full_at > 5 && full_at < 360); // not a snap, and it gets there
    }
    // A launch (under 8 m/s) is the program's own: no limit.
    PedalState st;
    F b, th(1.0f);
    shape(profile(AiTier::Normal), PedalInput{F(2.0f), F(60.0f), F(0.0f), F(kDt)}, st, b, th);
    CHECK(th.host() == 1.0f);
}
