// Gran Turismo 4's routines in a session's step (rules_step.h).

#include "gt4r/sim/rules_step.h"

#include "gt4r/sim/convert.h"


namespace gt4r::sim::rules {

Tables tables(const Program& program, const ex::Statics&) {
    Tables t;
    u8 b[8] = {};
    for (u32 i = 0; i < 8; ++i) b[i] = program.b(kSlipBytes + i);
    t.slip = slip_bytes(b);
    // The rolling resistance's curve (0x35F808): the static block's +0x0B points, speeds 2 x the bytes at
    // +0x0C km/h, values the bytes at +0x14 x 0.001.
    t.road.rolling_curve = {};
    t.road.rolling_curve.n = program.b(Program::kStatic + 0x0B);
    for (u32 k = 0; k < u32(t.road.rolling_curve.n) && k < 8; ++k) {
        t.road.rolling_curve.x[k] = gt3r::ee::int_to_f(s32(program.b(Program::kStatic + 0x0C + k)) * 2) * F::raw(0x3E8E38E3);
        t.road.rolling_curve.y[k] = gt3r::ee::int_to_f(program.b(Program::kStatic + 0x14 + k)) * F::raw(0x3A83126E);
    }
    // Each surface's factor: the static block's s16 at +0x34 + 2 s, x 0.01.
    for (u32 s = 0; s < 24; ++s)
        t.road.rolling_mu[s] = gt3r::ee::int_to_f(gt3r::s16(program.h(Program::kStatic + 0x34 + 2 * s))) * F::raw(0x3C23D70A);
    // The mean slip angle's switch as a race's set-up leaves it (1 after the program's own set-up in tools/gt4diff;
    // the image holds 0: ❓ the routine that sets it); the steering mode below (0x3F7BE0).
    t.globals.steer_mode = 1;
    t.globals.camber_ref = F::raw(program.w(kCamberRef)), t.globals.camber_gain = F::raw(program.w(kCamberGain));
    t.globals.mean_on = 1;
    t.globals.online_test = program.known() && program.release() == Release::OnlineTest;
    t.drive = drive_tables(program);
    t.body = body_globals(program);
    t.aids = aid_tables(program);
    t.steer = steer_tables(program);
    t.aero = aero_globals(program);
    t.pad = pad_tables(program);
    t.slide = slide_tables(program);
    t.feel = feel_tables(program);
    t.force = force_tables(program);
    {
        const ConditionTable L = condition_table(program);
        for (size_t i = 0; i < 9; ++i) t.condition[i] = L.l[i];
        t.condition_japan = L.japan;
    }
    t.globals.steer_mode = t.steer.mode; // (0x3F7BE0 writes it at the race's start)
    // The brake heat's constants (0x3F3808): 1 / (b0 x 9800), 1 / (b1 x 0.1 x 100), b2 km/h in m/s, b3 x 0.01, of the
    // static block's bytes +0xAC .. +0xAF (the first two 1 when 0).
    {
        auto byte = [&](u32 o, bool least) { const u8 v = program.b(Program::kStatic + o); return least && v == 0 ? u8(1) : v; };
        const F one = F::raw(0x3F800000);
        t.brake_heat.c0 = one / (gt3r::ee::int_to_f(byte(0xAC, true)) * F::raw(0x46191FFF));
        t.brake_heat.c1 = one / ((gt3r::ee::int_to_f(byte(0xAD, true)) * F::raw(0x3DCCCCCC)) * F::raw(0x42C80000));
        t.brake_heat.c2 = gt3r::ee::int_to_f(byte(0xAE, false)) * F::raw(0x3E8E38E3);
        t.brake_heat.c3 = gt3r::ee::int_to_f(byte(0xAF, false)) * F::raw(0x3C23D70A);
    }
    return t;
}

void step_params(const Spec& s, Record& r) {
    InputExtra& in = r.x.input;
    in.lock_pad = r.car.p.steer_b, in.lock_wheel = r.car.p.steer_c, in.lock_loose = r.car.p.steer_a; // (P +0x58, +0x94, +0xD0 as the mirror holds them)
    in.wheel_ratio = s.b(0x210) >= 150 ? 1 : 0;
    speed_part_params(r.x.near, s);
}

void prep_tires(ex::Car& c, Extra& x, const WheelLayout& l, const Tables& t, const std::array<F, 3>* grip) {
    engine_torques(c, x.drive, t.condition, t.condition_japan);
    // F +0x5BC (0x357700): the resistances against the weight's part along the ground's slope (the online public test's,
    // 0x21A2D8: each wheel's load against its own ground's slope along the body's forward axis)
    if (t.body.online_test) {
        F slope = F();
        for (int w = 0; w < l.count && w < 4; ++w) {
            const ex::Vec3& n = c.g[size_t(w)].normal;
            const F along = ((c.fwd.x * (n.y * n.x)) + (c.fwd.y * (n.y * -n.z))) + (c.fwd.z * ((n.y * n.y) + F::raw(0xBF800000)));
            x.aids.wheel_slope[size_t(w)] = along;
            slope = slope + along * c.w[size_t(w)].load;
        }
        x.aids.road_load = -((c.rolling + c.drag) + slope);
    } else
        x.aids.road_load = -((c.rolling + c.drag) + (-(((c.ground_fwd.z * c.p.mass) * F::raw(0x411CCCCC)))));
    const bool wear = wear_grip(c, x.wear, x.tires, l, t.wear);
    peak_force(c, x.tires, l, wear, grip);
    slip_angles(c, l);
}

std::array<s8, 4> single_race_class_grip(std::array<s8, 4> event) {
    for (s8& g : event)
        if (g == 0) g = 20;
    return event;
}

namespace {
// The online public test's standstill hold (0x215FF0, after the tire forces): a car under 3 km/h either way holds
// against its slope on its braked wheels whose rims turn under 1 km/h either way and that have grip. Each such wheel's
// braking force and its reaction lose its slope term x its peak force x every wheel's peak force over the held ones'.
void standstill_hold(ex::Car& c, const AidExtra& x, const WheelLayout& l) {
    const F three = F::raw(0x3F555554), one = F::raw(0x3E8E38E3);
    if (!(-three < c.speed && c.speed < three)) return;
    F all = F(), held = F();
    std::array<bool, 4> on{};
    int n = 0;
    for (int w = 0; w < l.count && w < 4; ++w) {
        const ex::Wheel& wh = c.w[size_t(w)];
        all = all + wh.peak_force;
        if (one < wh.rim_speed || wh.rim_speed < -one) continue;
        if (c.t[size_t(w)].brake_torque == F() || wh.peak_force == F()) continue;
        held = held + wh.peak_force;
        on[size_t(w)] = true, ++n;
    }
    if (n == 0) return;
    const F share = all / held;
    for (int w = 0; w < l.count && w < 4; ++w) {
        if (!on[size_t(w)]) continue;
        ex::Wheel& wh = c.w[size_t(w)];
        const F d = (x.wheel_slope[size_t(w)] * share) * wh.peak_force;
        wh.fx_brake = wh.fx_brake - d;
        c.t[size_t(w)].react_brake = c.t[size_t(w)].react_brake - d;
    }
}
} // namespace

void dynamics(ex::Car& c, Extra& x, const WheelLayout& l, const Tables& t, const std::array<F, 3>* grip) {
    brakes_and_clutch(c, x.drive, l);
    rolling_resistance(c, l, t.road);
    tire_curves(c, x.tires, l);
    // A car a computer drives (control source 1 or 2, or a driver kind): its drive class's grip (the rule block's byte by
    // P +0x31) x 0.01 + 1 on each wheel's slip fade and friction circle.
    if (c.control == 1 || c.control == 2 || c.driver_kind != 0) {
        const s8 pct = t.class_grip[size_t(c.p.drive_class) & 3];
        if (pct != 0) {
            const F k = (gt3r::ee::int_to_f(pct) * F::raw(0x3C23D70A)) + F::raw(0x3F800000);
            for (int w = 0; w < l.count && w < 4; ++w) {
                ex::Wheel& wh = c.w[size_t(w)];
                wh.slip_fade = wh.slip_fade * k;
                wh.circle = wh.circle * k;
            }
        }
    }
    tire_long_force(c, l, t.slip);
    tire_slip_force(c, x.tires, l, t.globals);
    if (t.body.online_test) standstill_hold(c, x.aids, l);
    forward_step(c, x.chassis, x.tires, l);
    wheel_torques(c, x.drive, l);
    if (x.drive.d.layout == 7) front_motors(c, x.drive, x.tires, l, t.drive.motors); // (0x356418, in 0x36D2F8)
    vectoring(c, x.drive, l);
    axle_step(c, x.drive, l, t.drive);
    wheel_speeds(c, x.drive, l);
    if (x.drive.d.kind == 3) // (0x3694D0: a hybrid one-speed box's engine keeps the speed its box gave it, 0x368628, and stands at 0 rpm)
        c.rpm = s16(gt3r::ee::to_int((c.omega * gt3r::ee::F::raw(0x42700000)) / gt3r::ee::F::raw(0x40C90FDA)));
    else engine_speed(c, x.drive, l, &t.drive);
    c.p.special = x.wear.category; // (P +0x32: the gear's rules of categories 2 and 4)
    gear_step(c, x.drive, l, x.tires, t.drive);
    const bool air = airborne(c, l);
    lateral_yaw(c, x.chassis, x.tires, l, air, t.globals, grip);
    stop_hold(c, l, air);
}

} // namespace gt4r::sim::rules
