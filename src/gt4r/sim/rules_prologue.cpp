// Gran Turismo 4 Prologue's own race step (rules_prologue.h).

#include "gt4r/sim/rules_prologue.h"

#include "base/ee_math.h"
#include "sim/exact/start.h"
#include "sim/exact/build_math.h"
#include "sim/exact/car_fields.h"
#include "sim/exact/course_ground.h"
#include "gt4r/formats/db/car_parts.h"

#include <cstdlib>
#include "gt4r/sim/program.h"
#include "gt4r/sim/program_prologue.h"
#include "gt4r/sim/rules_body.h"
#include "gt4r/sim/rules_hybrid.h"
#include "gt4r/sim/ground.h"
#include "gt4r/sim/rules_input.h"
#include "gt4r/sim/rules_near.h"

namespace gt4r::sim::prologue {

namespace {
const F kOne = F::raw(0x3F800000), kMinusOne = F::raw(0xBF800000);
const F kKmh = F::raw(0x3E8E38E3);                                // 1 / 3.6
const F kHalfPi = F::raw(0x3FC90FD9);

F speed_of(u8 kmh) { return gt3r::ee::int_to_f(kmh ? kmh : 50) * kKmh; }
F f_of(u32 v) { return gt3r::ee::int_to_f(s32(v)); }
// 0x3DDC40: the steering command's percentage of 15 degrees, within +-100 (truncated).
s32 steer_pct_of(F cmd) {
    F x = cmd * F::raw(0x43BEFC68);
    if (F::raw(0x42C80000) < x) x = F::raw(0x42C80000);
    else if (x < F::raw(0xC2C80000)) x = F::raw(0xC2C80000);
    return gt3r::ee::to_int(x);
}
} // namespace

void pad_hud(ex::Car& c, const ex::PadFrame& f) {
    rules::PadFrame g;
    g.flags = f.flags, g.steer = f.steer, g.throttle = f.throttle;
    rules::pad_hud(c, g);
}

void ai_steer_pct(ex::Car& c) { c.steer_pct = gt3r::s8((s32(c.steer_pct) + 2 * steer_pct_of(c.steer_cmd)) / 3); }

void clear_hit(ex::Car& c) {
    if (gt3r::s8(c.hit_kind) != 2) c.feedback = 0;
}

Controls controls(const u8* c) {
    Controls k;
    const F deg = F::raw(0x3C8EFA34), hundred = F::raw(0x42C80000), sixty = F::raw(0x42700000);
    auto step = [&](u8 b) {
        const F v = hundred / (f_of(b) * sixty);
        return kOne < v ? kOne : v;
    };
    k.throttle_up = step(c[0x14]), k.throttle_down = step(c[0x15]), k.brake_up = step(c[0x16]), k.brake_down = step(c[0x17]);
    k.third_up = step(c[0x18]), k.third_down = step(c[0x19]);
    k.analog_jump = f_of(c[0x04]) * F::raw(0x3C23D70A);
    SteerFollow& s = k.follow;
    for (u32 r = 0; r < 2; ++r) {
        s.centering[r] = f_of(c[0x1E + r]);
        s.gain[r] = f_of(c[0x1C + r]);
        s.toward[r] = c[0x10] ? f_of(c[0x20 + r]) : F();
        s.damping[r] = f_of(c[0x24 + r]) * F::raw(0x3DCCCCCC);
        for (u32 m = 0; m < 2; ++m) {
            const u32 i = 2 * r + m;
            s.rate[i] = f_of(c[0x34 + i]) * deg, s.rate_back[i] = f_of(c[0x38 + i]) * deg, s.rate_toward[i] = f_of(c[0x3C + i]) * deg;
            s.fast[i] = f_of(c[0x44 + i]) * deg, s.fast_back[i] = f_of(c[0x48 + i]) * deg, s.fast_toward[i] = f_of(c[0x4C + i]) * deg;
        }
        s.by_speed[r] = c[0x2E + r] < c[0x30 + r] ? 1 : 0;
        s.speed_lo[r] = f_of(c[0x2E + r]) * kKmh, s.speed_hi[r] = f_of(c[0x30 + r]) * kKmh;
    }
    k.wheel_slew = f_of(c[0x54]) * deg;
    k.wheel_lock[0] = f_of(c[0x55]) * deg, k.wheel_lock[1] = f_of(c[0x56]) * deg;
    for (u32 j = 0; j < 2; ++j) {
        const u32 o = 0x144 + 4 * j; // (0x504A94 / 0x504A98: the set-up leaves them)
        k.wheel_lock[2 + j] = F::raw(u32(c[o]) | u32(c[o + 1]) << 8 | u32(c[o + 2]) << 16 | u32(c[o + 3]) << 24);
        const u8 b = c[0x59 + j];
        k.jog_scale[j] = b ? F::raw(0x44610000) / (f_of(60u * b) * F::raw(0x45800000)) : F::raw(0x39800000);
    }
    for (u32 s2 = 0; s2 < k.surface_class.size(); ++s2) k.surface_class[s2] = c[0x170 + s2];
    for (u32 r = 0; r < 3; ++r) k.prefilter_mode[r] = c[0x82 + 0x20 * r], k.prefilter_gain[r] = c[0x83 + 0x20 * r];
    k.wheel_throttle = rules::pedal_curve_of(c[0x64], c[0x65]), k.wheel_brake = rules::pedal_curve_of(c[0x68], c[0x69]);
    return k;
}

Tables tables(const Program& program) {
    Tables t;
    const PrologueProgram p = PrologueProgram::locate(program);
    if (!p.recognized()) return t;
    t.found = true;
    const u32 s = PrologueProgram::kStatic;
    u8 b[8];
    for (u32 k = 0; k < 8; ++k) b[k] = program.b(s + 0x84 + k);
    t.slip = rules::slip_bytes(b);
    for (u32 k = 0; k < 3; ++k) t.direct_speed[k] = program.b(s + 0xE4 + k);
    t.globals.camber_ref = F::raw(program.w(PrologueProgram::kCamberRef));
    t.globals.camber_gain = F::raw(program.w(PrologueProgram::kCamberGain));
    // (the image has 0; the race's set-up leaves it 1, ❓ its writer: a block 0x506610 the computer drivers' routines read)
    t.globals.mean_on = 1;
    {
        rules::SteerTables& g = t.steer;
        g.mode = program.b(s + 0xB9), g.scale = program.b(s + 0xBA);
        for (u32 k = 0; k < 2; ++k) {
            const u8 lim = program.b(s + 0xBB + k);
            if (lim == 0) g.mode = 0;
            g.limit[k] = gt3r::ee::int_to_f(lim) * F::raw(0x3AE4C385);
            g.spring[k] = gt3r::ee::int_to_f(program.b(s + 0xBD + k)) * F::raw(0x41200000);
            g.damping[k] = gt3r::ee::int_to_f(program.b(s + 0xBF + k));
        }
        for (u32 f = 0; f < 24; ++f) g.fixed_aim[f] = f < 16 ? program.b(PrologueProgram::kFixedAim + f) : 0;
        t.globals.steer_mode = g.mode;
    }
    {
        std::array<u8, kControlBytes> c{};
        for (u32 k = 0; k < kControlBytes; ++k) c[k] = program.b(PrologueProgram::kController + k);
        t.controls = controls(c.data());
        t.pedal_ramps = c[0x11] != 0;
        t.gears = {c[8], c[9], c[0xA], c[0xB]};
    }
    { // 0x3B14A8
        const auto b = [&](u32 k) { return gt3r::ee::int_to_f(s32(program.b(PrologueProgram::kKind7Tire + k))); };
        const F milli = F::raw(0x3A83126E), kmh = F::raw(0x3E8E38E3), hundred = F::raw(0x42C80000);
        t.ride.on = program.b(PrologueProgram::kKind7Tire) != 0;
        t.ride.travel = b(1) * milli, t.ride.lift = b(2) / hundred;
        for (u32 a = 0; a < 2; ++a) t.ride.share[a] = b(3 + a) / hundred;
        t.ride.drop = b(5) * milli, t.ride.v0 = b(6) * kmh, t.ride.v1 = b(7) * kmh;
    }
    for (u32 r = 0; r < 3; ++r) t.lean_gain[r] = F::raw(program.w(PrologueProgram::kSpecialBodies + 0x78 * r + 0x30));
    t.hybrid = rules::hybrid_tables(program, 0x504560, 0x5045B0, 0x504638, 0x504648);
    t.pedal_ramps = program.b(PrologueProgram::kController + 0x11) != 0;
    t.pitch_radius = program.b(s + 0xD9), t.normal_mode = program.b(s + 0xE0);
    {
        const u8 heat = program.b(s + 0x7C) ? program.b(s + 0x7C) : 1, cool = program.b(s + 0x7D) ? program.b(s + 0x7D) : 1;
        t.brake_heat.c0 = kOne / (f_of(heat) * F::raw(0x46191FFF));
        t.brake_heat.c1 = kOne / ((f_of(cool) * F::raw(0x3DCCCCCC)) * F::raw(0x42C80000));
        t.brake_heat.c2 = f_of(program.b(s + 0x7E)) * F::raw(0x3E8E38E3);
        t.brake_heat.c3 = f_of(program.b(s + 0x7F)) * F::raw(0x3C23D70A);
    }
    t.awd3.negative_full = program.b(PrologueProgram::kAwd3 + 2);
    t.awd3.fade_start = f_of(program.b(PrologueProgram::kAwd3 + 8)) / F::raw(0x42C80000), t.awd3.fade_floor = f_of(program.b(PrologueProgram::kAwd3 + 0x10)) / F::raw(0x42C80000);
    {
        const auto rate = [&](u32 o) { return f_of(program.b(PrologueProgram::kStepless + o)) * F::raw(0x3C23D70A); };
        t.stepless.full = rate(0), t.stepless.none = rate(1), t.stepless.down = rate(0xC), t.stepless.up = rate(0xD);
    }
    for (u32 k = 0; k < 16; ++k) {
        t.bumps.amp[k] = f_of(program.b(s + 0x1C + k)) * F::raw(0x3A83126E);
        t.bumps.freq[k] = F::raw(0x40C90FDA) / (f_of(program.b(s + 0x4C + k)) * F::raw(0x3DCCCCCC));
        t.bumps.scaled[k] = gt3r::s8(program.b(s + 0x5C + k)), t.bumps.mode[k] = gt3r::s8(program.b(s + 0x6C + k));
        t.bumps.soft[k] = program.w(0x503E28 + 4 * k); // (0x3B4738: the soft materials)
    }
    for (u32 k = 0; k < 6; ++k) t.in_line[k] = F::raw(program.w(PrologueProgram::kInLine + 4 * k));
    for (u32 r = 0; r < t.wheel_layouts.size(); ++r)
        for (u32 k = 0; k < rules::kWheelLayoutSize; ++k) t.wheel_layouts[r][k] = program.b(PrologueProgram::kWheelLayouts + rules::kWheelLayoutSize * r + k);
    t.convert = convert_data(program);
    t.asm_keep = program.b(PrologueProgram::kAsmKeep);
    { // 0x3B8720
        const u32 e = PrologueProgram::kEffects + 0x1E0;
        const F hundred = F::raw(0x42C80000), ten = F::raw(0x41200000);
        for (u32 k = 0; k < 3; ++k) t.sound_scales[k] = f_of(program.b(e + 0x1C + k)) / hundred;
        t.sound_scales[3] = f_of(program.b(e + 0x1F)) / ten;
    }
    t.wear_slip_cap = program.b(s + 0x8E);
    t.drive.awd = t.awd3, t.drive.stepless = t.stepless, t.drive.gears = t.gears, t.drive.hybrid = t.hybrid;
    { // 0x504428 with 0x5043E8 / 0x504408, then 0x3C5BC0
        ex::Table<8>& r = t.road.rolling_curve;
        r.n = gt3r::s16(program.b(s + 0x0B));
        for (u32 k = 0; k < 8 && k < u32(r.n); ++k) {
            r.x[k] = f_of(u32(program.b(s + 0x0C + k)) << 1) * F::raw(0x3E8E38E3);
            r.y[k] = f_of(program.b(s + 0x14 + k)) * F::raw(0x3A83126E);
        }
        for (u32 k = 0; k < 16; ++k)
            t.road.rolling_mu[k] = gt3r::ee::int_to_f(s32(gt3r::s16(program.h(s + 0x2C + 2 * k)))) * F::raw(0x3C23D70A);
    }
    return t;
}

void stop_hold(ex::Car& c, const rules::WheelLayout& l, bool air) {
    if (c.hold != 0) {
        c.vel.y = F(), c.drive_sum = F(), c.yaw_rate = F(), c.vel.x = F();
        return;
    }
    if (air) return;
    auto stops = [&] {
        if (c.race_hold != 0 || c.driver_kind == 8) return true;
        if (!(F::raw(0xBE8E38E3) < c.speed && c.speed < F::raw(0x3E8E38E3))) return false;
        bool braked = false;
        for (int i = 0; i < l.count && i < 4; ++i) {
            const ex::Wheel& w = c.w[size_t(i)];
            if (w.flags & 2) braked = true;
            if (!(w.slip_fade == F())) return false;
        }
        return braked;
    };
    if (stops()) {
        c.lat_speed = F(), c.yaw_rate = F(), c.vel.x = F(), c.vel.y = F(), c.drive_sum = F();
        c.a_x = F(), c.a_y = F(), c.lat_g = F(), c.speed = F();
        return;
    }
    const F dt = c.dt;
    const F ax = c.a_x * dt, ay = c.a_y * dt;
    c.vel.x = c.vel.x + (ax * c.fwd.x + ay * c.lat.x);
    c.vel.y = c.vel.y + (ax * c.fwd.y + ay * c.lat.y);
}

void brake_heat(ex::Car& c, const rules::WheelLayout& l, const ex::BrakeHeatConsts& k) {
    const F dt = c.dt;
    for (int w = 0; w < l.count && w < 4; ++w) {
        ex::Wheel& wh = c.w[size_t(w)];
        const size_t a = l.axle[size_t(w)] & 1;
        F v = wh.rim_speed;
        const F torque = c.p.brake_torque[a] * c.p.tire_radius[a];
        if (v < F()) v = -v;
        const F heat = ((torque * wh.brake) * v) * k.c0;
        const F cool = ((v + k.c2) * k.c1) * (wh.brake_heat + k.c3);
        F h = wh.brake_heat + (heat - cool) * dt;
        if (kOne < h) h = kOne;
        else if (h < F()) h = F();
        wh.brake_heat = h;
    }
}

int draw_mode(const ex::Car& c, u32 race_8c, u32 ghost_word) {
    if (c.ghost == 0) return 3;
    if (race_8c == 0 && ghost_word == 0) return 1;
    return c.control == 1 || c.driver_kind == 1 ? 0 : 2;
}

void class_grip(ex::Car& c, const rules::WheelLayout& l, const ex::ClassGrip& grip) {
    if (!(c.control == 1 || c.control == 2 || c.driver_kind != 0)) return;
    const gt3r::s8 pct = grip[size_t(c.p.drive_class) & 3];
    if (pct == 0) return;
    const F k = gt3r::ee::int_to_f(pct) * F::raw(0x3C23D70A) + kOne;
    for (int i = 0; i < l.count && i < 4; ++i) {
        ex::Wheel& w = c.w[size_t(i)];
        w.slip_fade = w.slip_fade * k;
        w.circle = w.circle * k;
    }
}

void race_rules(ex::RaceInputs& r, const Tables& t, const u8* c, bool wear_on) {
    if (!t.found) return;
    for (size_t k = 0; k < r.class_grip.size(); ++k) r.class_grip[k] = c ? gt3r::s8(c[0x18 + k]) : 0;
    ex::WearParams& w = r.prep.wear;
    w = {};
    if (!c || !wear_on || c[0x2C] == 0) return;
    const u8 knee1 = 4, loss1 = 0; // (+0x31 / +0x32 as the copy writes them with +0x2C set)
    if (!(c[0x33] < c[0x2C]) || !(c[0x34] < c[0x2D]) || !(knee1 < c[0x33]) || !(loss1 < c[0x34]) || !(c[0x2E] < c[0x2D])) return;
    const F k1 = F::raw(0x461C4000), k2 = F::raw(0x3C23D70A);
    w.max = f_of(c[0x2C]) * k1;
    w.max_loss = f_of(c[0x2D]) * k2;
    w.worn = gt3r::ee::int_to_f(s32(100 - u32(c[0x2E]))) * k2;
    w.fresh = (-f_of(c[0x2F])) * k1;
    w.fresh_loss = f_of(c[0x30]) * k2;
    w.knee1 = f_of(knee1) * k1;
    w.loss1 = f_of(loss1) * k2;
    w.knee2 = f_of(c[0x33]) * k1;
    w.loss2 = f_of(c[0x34]) * k2;
    w.slip_cap = f_of(t.wear_slip_cap) / F::raw(0x42C80000);
}

void statics(ex::Statics& s, const Tables& t) {
    if (!t.found) return;
    s.awd3 = t.awd3, s.stepless = t.stepless;
    const ex::Table<8>& r = t.road.rolling_curve;
    for (u32 k = 0; k < 8 && k < u32(r.n); ++k) s.rolling_curve.x[k] = r.x[k], s.rolling_curve.y[k] = r.y[k];
}

void race_inputs(ex::RaceInputs& r, const Tables& t) {
    if (!t.found) return;
    statics(r.statics, t);
    r.brake_heat = t.brake_heat;
    r.bumps.amp = t.bumps.amp, r.bumps.freq = t.bumps.freq, r.bumps.scaled = t.bumps.scaled, r.bumps.mode = t.bumps.mode;
    r.gears = t.gears;
    r.sound_scales = t.sound_scales;
    race_rules(r, t, nullptr, false);
}

rules::WheelLayout wheel_layout(const Tables& t, u8 row) {
    if (!t.found || row >= t.wheel_layouts.size()) return {};
    return rules::wheel_layout(t.wheel_layouts[row].data());
}

rules::TireExtra tire_extra(const ex::Params& p, const TireKinds& kinds, const Tables& t) {
    rules::TireExtra x;
    for (size_t r = 0; r < 6; ++r) {
        const ex::TireRecord& a = p.tire[r];
        rules::Tire& o = x.tire[r];
        o.grip = a.grip, o.wear_rate = a.wear_rate;
        for (size_t s = 0; s < 16; ++s) o.mu[s] = a.mu[s];
        o.wear_floor = a.mu[11];
        o.curve_a = a.curve_a, o.peak_slip = a.peak_slip, o.curve_b = a.curve_b, o.curve_c = a.curve_c;
        o.slip_drive = a.slip_drive, o.slip_brake = a.slip_brake, o.brake_peak = a.brake_peak;
        o.curve_d = a.curve_d, o.load_curve = a.load_curve;
        o.direct_slip = kinds[r][0], o.direct_lateral = kinds[r][1], o.x1da = kinds[r][2];
    }
    for (size_t a = 0; a < 2; ++a) {
        for (size_t s = 0; s < 16; ++s) x.tire_index[a][s] = p.tire_index[a][s];
        x.width[a] = p.width[a], x.camber_grip[a] = p.camber_grip[a], x.axle_grip[a] = p.axle_grip[a];
    }
    x.direct_lateral_scale = kHalfPi / speed_of(t.direct_speed[0]);
    return x;
}

void slip_ratios(ex::Car& c, const rules::TireExtra& x, const rules::WheelLayout& l, const Tables& t) {
    for (int i = 0; i < l.count && i < 4; ++i) {
        ex::Wheel& w = c.w[size_t(i)];
        const rules::Tire& r = rules::tire_record(x, l, i, w.surface);
        const F a = w.steer;
        const F along = gt3r::ee::cos(a) * w.hub_vx - gt3r::ee::sin(a) * w.hub_vy;
        if (!r.direct_slip) {
            rules::slip_ratio(c, x, i, r, along, t.slip);
            continue;
        }
        ex::Drive& d = c.t[size_t(i)];
        const F rim = w.rim_speed;
        F s = along - rim;
        if (F() <= rim) {
            const gt3r::s8 v = along <= rim ? 1 : -1;
            d.slip_state = v, d.slip_sign = v;
        } else {
            s = -s;
            if (rim <= along) d.slip_sign = -1, d.slip_state = 1;
            else d.slip_sign = 1, d.slip_state = -1;
        }
        // The speed by the state: driving +0xE6 (then +0xE5), braking +0xE5 (then +0xE6), then 50 km/h.
        const u8 first = d.slip_state == 1 ? t.direct_speed[2] : t.direct_speed[1];
        const u8 second = d.slip_state == 1 ? t.direct_speed[1] : t.direct_speed[2];
        s = s / speed_of(first ? first : second);
        w.slip_gain = kOne;
        if (kOne < s) s = kOne;
        else if (s < kMinusOne) s = kMinusOne;
        w.slip_ratio = s;
    }
}

TireKinds tire_kinds(const Block& p) {
    TireKinds k{};
    for (u32 r = 0; r < 6; ++r)
        for (u32 j = 0; j < 3; ++j) k[r][j] = p[0x398 + 0x1B8 * r + 0x1B4 + j];
    return k;
}

rules::DriveExtra drive_extra(const ex::Params& p) {
    rules::DriveExtra x;
    rules::EngineBlock& e = x.e;
    e.torque.n = p.e.torque.n;
    for (size_t k = 0; k < p.e.torque.x.size(); ++k) e.torque.x[k] = p.e.torque.x[k], e.torque.y[k] = p.e.torque.y[k];
    e.rev_limit = p.e.rev_limit, e.idle = p.e.idle, e.friction = p.e.friction;
    e.turbo_knee = p.e.turbo_knee, e.turbo_shape = p.e.turbo_shape, e.power_cap_on = p.e.power_cap_on;
    e.power_cap = p.e.power_cap, e.power_cap_soft = p.e.power_cap_soft;
    e.turbo_peak = p.e.turbo_peak, e.turbo_rate = p.e.turbo_rate, e.turbo_coef = p.e.turbo_coef, e.boost_max = p.e.boost_max;
    rules::DrivelineBlock& d = x.d;
    const ex::Driveline& s = p.d;
    d.layout = s.layout, d.unequal = s.unequal, d.gears = s.gears, d.driven_axle = s.driven_axle;
    d.awd_k = s.awd_k, d.awd_capacity = s.awd_capacity, d.engine_inertia = s.engine_inertia;
    d.diff_type = s.diff_type, d.kind = s.kind, d.x13 = 0;
    // The special kind 8 (`mtr_gmv_04`, a gearbox of kind 0) where Gran Turismo 4 tests its gearbox kind 4: its clutch
    // closed at once (0x3B9E10) and its rpm without the idle's floor (0x3B9BB8, at least 0).
    if (p.special == 8 && s.kind == 0) d.kind = 4;
    d.diff_initial = s.diff_initial, d.diff_accel = s.diff_accel, d.diff_decel = s.diff_decel;
    d.launch_rpm = s.launch_rpm, d.up_rpm = s.up_rpm;
    for (size_t g = 0; g < s.down_rpm.size(); ++g) d.down_rpm[g] = s.down_rpm[g];
    for (size_t g = 0; g < s.ratio.size(); ++g) d.ratio[g] = s.ratio[g], d.gear_speed[g] = s.gear_speed[g];
    d.tire_radius = p.tire_radius, d.inv_tire_radius = p.inv_tire_radius, d.width = p.width;
    d.shift_clutch_torque = s.shift_clutch_torque, d.wheel_gain = s.wheel_gain, d.axle_inertia = s.axle_inertia;
    d.inv_axle_inertia = s.inv_axle_inertia, d.inv_engine_inertia = s.inv_engine_inertia;
    d.built_down_rpm0 = s.down_rpm[0];
    x.ratio_word = kOne;
    return x;
}

CarPart car_part(const ex::Car& c, const Block& p, const Tables& t) {
    CarPart x;
    x.drive = drive_extra(c.p);
    x.layout = wheel_layout(t, p[0x30]);
    x.tires = tire_extra(c.p, tire_kinds(p), t);
    x.chassis.mass = c.p.mass;
    x.axle_load = {c.p.xe54, c.p.xe58};
    image_part(x, p.data());
    return x;
}

CarPart build_car(db::SpecDb& db, const Spec& s, const Equipment& eq, int course_kind, bool asm_on, bool tcs_on, const Tables& t, u32 base,
                  ex::Car& c, Block* block, const ConvertIn& in) {
    std::string label;
    const u32 car = db::part_row_id(eq.part(Equipment::Car));
    for (const db::CarEntry& e : db.cars())
        if (e.id == car) label = e.label;
    ex::Spec spec{};
    core_spec(s, label, course_kind, t.convert, spec);
    if (!asm_on) spec[0x109] = t.asm_keep ? u8(spec[0x109] & 0xC0) : 0;
    if (!tcs_on) spec[0x110] = 0;
    Block p{};
    convert(spec, t.convert, in, base, p);
    const ex::ParamImage image = engine_image(p, base);
    std::vector<u8> record(ex::kCarSize, 0);
    std::copy(image.begin(), image.end(), record.begin() + ex::kParams);
    ex::Car loaded;
    ex::load_image(loaded, record.data());
    c.p = loaded.p;
    if (block) *block = p;
    return car_part(c, p, t);
}

void image_part(CarPart& x, const u8* p) {
    auto word = [&](u32 o) { return F::raw(u32(p[o]) | u32(p[o + 1]) << 8 | u32(p[o + 2]) << 16 | u32(p[o + 3]) << 24); };
    x.tire_drop = {word(0x28C), word(0x290)};
    x.front_share = word(0x24);
    x.special_row = p[0x33], x.shift_class = p[0x20B];
    x.part_kind = p[0xE84];
    x.part_lo = word(0xE88), x.part_hi = word(0xE8C), x.part_rate = word(0xE90), x.part_lift = word(0xE94);
}

void wheel_kinds(const ex::Car& c, CarPart& x) {
    for (int w = 0; w < 4; ++w) x.tires.wheel_xdd[size_t(w)] = rules::tire_record(x.tires, x.layout, w, c.w[size_t(w)].surface).x1da;
}

void lateral_yaw(ex::Car& c, const CarPart& x, bool air, const Tables& t) {
    using gt3r::ee::cos;
    using gt3r::ee::sin;
    const rules::WheelLayout& l = x.layout;
    const rules::TireExtra& tx = x.tires;
    const int n = l.count < 4 ? l.count : 4;
    if (air) {
        c.lat_g = F(), c.a_y = F();
        return;
    }
    F lat = F(), torque = F();
    for (int i = 0; i < n; ++i) {
        ex::Wheel& w = c.w[size_t(i)];
        const F steer = w.steer;
        if (t.globals.steer_mode == 1) w.steer = w.steer + tx.steer_offset[size_t(i)];
        else if (t.globals.steer_mode == 2) w.steer = tx.steer_offset[size_t(i)];
        const F gx = w.fx_drive + w.fx_brake;
        F fa, fb;
        if (rules::tire_record(tx, l, i, w.surface).x1da == 1) {
            fa = -cos(w.steer) * w.force_a;
            fb = -sin(w.steer) * w.force_a;
        } else {
            const F cs = cos(w.slip_dir), sn = sin(w.slip_dir);
            fa = -cs * w.force_a + sn * w.force_b;
            fb = -sn * w.force_a + -cs * w.force_b;
        }
        const F cam = tx.camber_force[size_t(i)];
        fa = fa + -cos(w.steer) * cam;
        fb = fb + -sin(w.steer) * cam;
        const F hold = rules::low_speed_hold(w); // (0x3BAFE0 = Gran Turismo 4's 0x3522B0 in its layout)
        fa = fa - cos(w.steer) * hold;
        fb = fb - sin(w.steer) * hold;
        fa = fa - sin(w.steer) * gx;
        fb = fb + cos(w.steer) * gx;
        lat = lat + fa;
        const u8 k = l.geometry[size_t(i)] & 1u;
        const u8 side = l.side[size_t(i)];
        const F lx = side == 0 ? -c.p.half_track[k] : side == 1 ? c.p.half_track[k] : F();
        const F dist = k ? c.p.dist_rear : c.p.dist_front;
        const gt3r::s8 fa_pos = gt3r::s8(l.fore_aft[size_t(i)]);
        const F ly = fa_pos > 0 ? dist : fa_pos < 0 ? -dist : F();
        torque = torque + (lx * fb - ly * fa);
        w.steer = steer;
    }
    c.yaw_accel = torque * c.p.inv_yaw_inertia;
    const F r = c.yaw_rate + c.yaw_accel * c.dt;
    const F hi = F::raw(0x40C90FDA), lo = F::raw(0xC0C90FDA);
    c.yaw_rate = hi < r ? hi : r < lo ? lo : r;
    c.a_y = lat * c.p.inv_mass;
    F grip = F();
    for (int i = 0; i < n; ++i) {
        const u8 s = c.w[size_t(i)].surface;
        const rules::Tire& r2 = rules::tire_record(tx, l, i, s);
        grip = grip + r2.mu[s % 24] * r2.grip;
    }
    c.lat_g = c.a_y * gt3r::ee::int_to_f(n) / grip;
}

void hybrid_start(const ex::Car& c, CarPart& x) {
    if (c.p.d.kind != 3) return;
    rules::hybrid_start(x.hybrid);
    x.hybrid_fuel = x.hybrid_fuel_mark = x.hybrid_odo_mark = F();
    x.mileage = 0, x.mileage_steps = 30;
}

namespace {

// 0x3DBD10: the pair's view of each other (neither a ghost, F +0x3EE; both on or both off a pit lane, F +0x539 bit 4): within
// 100 m and the other's height + 5 m, each one's distance ahead and to the right of the other. Gran Turismo 4's
// (rules::pair_view), no driver's line leaving a car out.
bool view(const ex::Car& a, const ex::Car& b, ex::PairView& out) {
    static const rules::NearExtra kNone;
    rules::PairView v;
    if (!rules::pair_view(a, kNone, b, kNone, v)) return false;
    out.dist = v.dist, out.ua = v.u_a, out.va = v.v_a, out.ub = v.u_b, out.vb = v.v_b;
    return true;
}

// 0x3DBEE8: for a car a computer drives (control source or driver kind set), the gap to a car ahead within the pair's half
// width and how fast it closes (the time-scaled velocities along a's heading); false otherwise.
bool closing(const ex::Car& a, const ex::Car& b, F u, F v, F& gap, F& rate) {
    if (a.control == 0 && a.driver_kind == 0) return false;
    const F p = (u - b.p.body_rear) - a.p.body_front;
    if (p <= F()) return false;
    const F half = (a.p.body_width + b.p.body_width) * F::raw(0x3F000000);
    if (half < v || v < -half) return false;
    const F av[3] = {a.vel.x, a.vel.y, a.vel.z}, bv[3] = {b.vel.x, b.vel.y, b.vel.z};
    const F* af = &a.fwd.x;
    F q = F();
    for (int k = 0; k < 3; ++k) q = q + af[k] * (b.time_scale * bv[k] - a.time_scale * av[k]);
    gap = p, rate = -q;
    return true;
}

// 0x3DC038: the slipstream behind `leader` at (x ahead, y right) of it: over 100 km/h, behind it by less than its speed and
// within its width, (speed + x) / speed.
F slip_factor(const ex::Car& leader, F x, F y) {
    const F v = leader.speed, h = leader.p.body_width;
    if (F::raw(0x41DE38E2) < v && x < F() && -v < x && -h < y && y < h) return (v + x) / v;
    return F();
}

} // namespace

void proximity(std::span<ex::Car> cars, ex::Proximity& k) {
    const F kHalf = F::raw(0x3F000000), five = F::raw(0x40A00000), twenty = F::raw(0x41A00000);
    for (ex::Car& c : cars) c.ai.contact = F(), c.ai.zone = {}; // (0x4281B0)
    // 0x4281E8: the cells (front, front left, front right, left, right, rear left, rear right, rear) from a car at (u ahead, v right),
    // as Gran Turismo 4's (rules::zones; its gaps beside are not kept here).
    const auto zones = [](std::array<u8, 8>& z, F dist, F u, F v, F ahead, F behind, F w) {
        rules::NearExtra x;
        x.zone = z;
        rules::zones(x, dist, u, v, ahead, behind, w);
        z = x.zone;
    };
    // 0x428530: the contact with a car closed on.
    const auto meet = [&](ex::Car& a, const ex::Car& b, F u, F v) {
        F gap, rate;
        if (!closing(a, b, u, v, gap, rate)) return;
        F x;
        if (F::raw(0x3FB1C71B) < rate) x = F::raw(0x3F800000);
        else if (F::raw(0x3CE38E37) < rate && gap / rate < five) x = kHalf;
        if (x == F()) {
            if (gap < kHalf) x = F::raw(0x3D4CCCCC);
            else if (gap < F::raw(0x40800000)) x = F::raw(0x3DCCCCCC);
        }
        if (a.ai.contact < x) a.ai.contact = x;
    };
    const size_t n = cars.size() < ex::kMaxCars ? cars.size() : ex::kMaxCars;
    for (size_t i = 0; i < n; ++i)
        for (size_t j = i + 1; j < n; ++j) {
            ex::Car &a = cars[i], &b = cars[j];
            ex::PairView pv;
            if (!view(a, b, pv)) {
                k.slip[i][j] = k.slip[j][i] = F();
                k.code[i][j] = k.code[j][i] = 0;
                continue;
            }
            const F w = (a.p.body_width + b.p.body_width) * kHalf;
            const F ab = a.p.body_front + b.p.body_rear, ba = a.p.body_rear + b.p.body_front;
            zones(a.ai.zone, pv.dist, pv.ua, pv.va, ab, ba, w);
            zones(b.ai.zone, pv.dist, pv.ub, pv.vb, ba, ab, w);
            // 0x3DC0B0: Gran Turismo 4's codes (0x3F4520).
            k.code[i][j] = rules::position_code(pv.dist, pv.ua, pv.va, ab, ba, w);
            k.code[j][i] = rules::position_code(pv.dist, pv.ub, pv.vb, ba, ab, w);
            if (pv.dist < twenty) meet(a, b, pv.ua, pv.va), meet(b, a, pv.ub, pv.vb);
            k.slip[i][j] = slip_factor(b, pv.ub, pv.vb);
            k.slip[j][i] = slip_factor(a, pv.ua, pv.va);
        }
    for (size_t i = 0; i < n; ++i) {
        F s = F();
        for (size_t j = 0; j < n; ++j) s = s + k.slip[i][j];
        if (F::raw(0x3F800000) < s) s = F::raw(0x3F800000);
        cars[i].slip_target = s;
    }
}

bool fit_grip_tires(db::SpecDb& db, const Program& program, const std::string& type, Equipment& eq) {
    const int kind = type == "low" ? 0 : type == "high" ? 1 : -1;
    if (kind < 0 || !PrologueProgram::locate(program).recognized()) return false;
    std::string label;
    for (u32 at = program.w(0x505298 + 4 * u32(kind)); label.size() < 64 && program.b(at); ++at) label += char(program.b(at));
    // (an ENEMY_CARS row: its DEFAULT_PARTS row's tires)
    const db::Labels* names = db.labels("ENEMY_CARS");
    const std::optional<u32> id = names ? names->id(label) : std::nullopt;
    const db::Table* rows = db.table("ENEMY_CARS");
    const db::Table* parts = db.table("DEFAULT_PARTS");
    if (!id || !rows || !parts) return false;
    const ByteSpan row = rows->row(*id);
    const ByteSpan p = row.size() >= 0x10 ? parts->row(rd32(row, 8)) : ByteSpan{};
    if (p.size() < 0xD0) return false;
    eq.grip_front = db::part_id(rd32(p, 0xC4), rd32(p, 0xC0)), eq.grip_rear = db::part_id(rd32(p, 0xCC), rd32(p, 0xC8));
    return true;
}

int gear_for_speed(const ex::Car& c, F v) {
    if (v < F()) return 0;
    if (c.p.d.kind == 3 || c.p.d.kind == 1) return 1; // (one speed; stepless)
    const int n = c.p.d.gears;
    for (int k = 1; k < n; ++k) {
        const F w = gt3r::ee::int_to_f(s32(c.p.d.up_rpm) - (k == 1 ? 2000 : 500)) * F::raw(0x3DD6774E);
        if (v < w / c.p.d.gear_speed[size_t(k)]) return k;
    }
    return n;
}

u16 mileage(F fuel, F distance) {
    if (distance < F::raw(0x3A83126F)) return 0;
    const F liters = fuel / F::raw(0x44390000); // (740 g a liter)
    if (liters < F::raw(0x358637BD)) return 999;
    const F v = (distance * F::raw(0x3C23D70A)) / liters;
    return F::raw(0x4479C000) < v ? u16(999) : u16(gt3r::ee::to_int(v));
}

namespace {
// The axles of the hybrid (0x3CEAE0 = Gran Turismo 4's 0x36D818) with its box 0x3CC448: Gran Turismo 4's 0x368628 on the engine's
// torque at a throttle (0x3BD6F8 = 0x3554A0), the engine's speeds by power from the parameter block's curve, the fuel an hour's
// and the mileage counted every 30 steps.
void hybrid_axles(ex::Car& c, CarPart& x, const Tables& t) {
    ex::Driveline& d = c.p.d;
    rules::HybridCar k;
    k.shift_class = x.shift_class, k.driven_axle = u8(d.driven_axle), k.ratio = d.ratio[c.gear];
    k.torque = [&](F throttle) { return rules::engine_torque(c, x.drive, throttle); };
    k.speed = [&](F power) { // (0x3CBF50)
        ex::Table<24> e;
        e.n = c.p.e.torque.n;
        for (size_t i = 0; i < c.p.e.torque.x.size() && i < e.x.size(); ++i) e.x[i] = c.p.e.torque.x[i], e.y[i] = c.p.e.torque.y[i];
        const ex::Table<12> p = rules::hybrid_engine_speeds(e);
        return p.n > 0 ? ex::lookup_bisect(p.n, p.x.data(), p.y.data(), power) : F();
    };
    k.fuel = &x.hybrid_fuel, k.fuel_hourly = true;
    k.burnt = [&] {
        if (--x.mileage_steps != 0) return;
        x.mileage = mileage(x.hybrid_fuel - x.hybrid_fuel_mark, c.dist_total - x.hybrid_odo_mark);
        x.hybrid_odo_mark = c.dist_total, x.hybrid_fuel_mark = x.hybrid_fuel, x.mileage_steps = 30;
    };
    x.drive.hybrid = x.hybrid, x.drive.hybrid_car = &k;
    rules::axle_step(c, x.drive, x.layout, t.drive);
    x.hybrid = x.drive.hybrid, x.drive.hybrid_car = nullptr;
}

// 0x3BABC8: the gearbox without steps: forward or reverse alone (the engine's for a stepless box, which also slips its clutch).
void one_speed_gear(ex::Car& c) {
    const F walk = F::raw(0x3E8E38E3);
    int g = -1;
    if (c.reverse_req != 0) {
        if (c.gear != 0) g = 0;
    } else if (walk < c.speed || F() < c.throttle) {
        if (c.gear == 0) g = 1;
    } else if (c.speed < -walk && c.gear != 0) g = 0;
    if (g >= 0) c.gear = u8(g);
}
} // namespace

void dynamics(ex::Car& c, CarPart& x, const ex::Statics& s, const ex::GearSettings& g, const ex::ClassGrip& grip, const Tables& t) {
    const F request = c.clutch_req;
    rules::DriveExtra& dx = x.drive;
    dx.ratio_word = c.later.ratio; // (the stepless ratio, the record's)
    if (c.p.d.kind == 3) c.clutch = 0, c.clutch_req = F(); // (the hybrid's by its request alone, 0x3B9DE8)
    rules::brakes_and_clutch(c, dx, x.layout); // (0x3B9E10: Gran Turismo 4's 0x3511A0 in its layout)
    if (c.p.d.kind == 3) c.clutch_req = request, c.clutch = request == F() ? 0 : 1;
    rules::rolling_resistance(c, x.layout, t.road); // (0x3BBF18: Gran Turismo 4's 0x3534A0 in its layout)
    rules::tire_curves(c, x.tires, x.layout);       // (0x3BA538: 0x351850)
    prologue::class_grip(c, x.layout, grip);
    rules::tire_long_force(c, x.layout, t.slip);    // (0x3BA5E8: 0x3518E8)
    rules::tire_slip_force(c, x.tires, x.layout, t.globals);
    if (t.globals.mean_on) c.x420 = x.tires.mean_slip;
    wheel_kinds(c, x);
    rules::forward_step(c, x.chassis, x.tires, x.layout);
    // (0x3CE4D0, 0x3CE5A8, 0x3CEAE0, 0x3CF740, 0x3BA6C0, 0x3BAAD8: Gran Turismo 4's 0x36D230, 0x36D2F8, 0x36D818, 0x36E4B8,
    // 0x3519B8, 0x351DC8; the hybrid's axles and box its own)
    rules::wheel_torques(c, dx, x.layout);
    rules::vectoring(c, dx, x.layout);
    const bool hybrid = c.p.d.kind == 3;
    if (hybrid) hybrid_axles(c, x, t);
    else rules::axle_step(c, dx, x.layout, t.drive);
    rules::wheel_speeds(c, dx, x.layout);
    if (hybrid) {
        c.rpm = s16(gt3r::ee::to_int((c.omega * F::raw(0x42700000)) / F::raw(0x40C90FDA))); // (0x3CD338)
        one_speed_gear(c);
    } else {
        rules::engine_speed(c, dx, x.layout, &t.drive);
        rules::gear_step(c, dx, x.layout, x.tires, t.drive);
    }
    c.later.ratio = dx.ratio_word;
    const bool air = rules::airborne(c, x.layout); // (0x3BC198: the layout's wheels' loads sum to 0)
    lateral_yaw(c, x, air, t);
    prologue::stop_hold(c, x.layout, air);
}

namespace {

const F kHalf = F::raw(0x3F000000), kPi = F::raw(0x40490FDA);

// The aim of wheel w's steering offset.
F offset_aim(const ex::Car& c, const CarPart& x, const rules::SteerTables& g, int w) {
    const ex::Wheel& wh = c.w[size_t(w)];
    const bool fixed = wh.surface < g.fixed_aim.size() && g.fixed_aim[wh.surface] == 1;
    if (g.mode == 2) {
        if (fixed) return wh.steer;
        if (wh.slip_fade == F()) return x.tires.steer_offset[size_t(w)];
        if (wh.hub_vx < F()) return rules::angle_blend(kHalf, wh.slip_dir - kPi, kHalf, wh.steer);
        return (wh.slip_dir + wh.steer) * kHalf;
    }
    if (fixed || wh.slip_fade == F()) return F();
    if (wh.hub_vx < F()) return rules::angle_diff(wh.slip_dir - kPi, wh.steer) * kHalf;
    return (wh.slip_dir - wh.steer) * kHalf;
}

} // namespace

F wheel_angle(const ex::Car& c, const CarPart& x, const Tables& t, int w) {
    const rules::WheelLayout& l = x.layout;
    const size_t i = size_t(w);
    const bool steered = w < l.count && gt3r::s8(l.fore_aft[i]) > 0;
    if (l.kind == 1) {
        if (!steered) return F();
        const F gain = gt3r::ee::cos(t.lean_gain[x.special_row < 3 ? x.special_row : 0]);
        const F lean = gt3r::ee::cos(c.roll - c.ground_roll);
        return c.steer_cmd * (gain * (F::raw(0x40400000) - (lean + lean)));
    }
    return wheel_angle_by(c, x, w, c.steer_cmd);
}

void wheel_steer(ex::Car& c, CarPart& x, const Tables& t) {
    for (int w = 0; w < x.layout.count && w < 4; ++w) c.w[size_t(w)].steer = wheel_angle(c, x, t, w);
    const rules::SteerTables& g = t.steer;
    if (g.mode == 0) return;
    const rules::WheelLayout& l = x.layout;
    for (int w = 0; w < l.count && w < 4; ++w) {
        const size_t i = size_t(w), k = l.geometry[i] & 1u;
        const ex::Wheel& wh = c.w[i];
        const F aim = offset_aim(c, x, g, w);
        const F off = x.tires.steer_offset[i], rate = x.offset_rate[i];
        F push = g.spring[k] * (aim - off) - g.damping[k] * rate;
        F lim = g.limit[k];
        if (g.scale != 0) {
            const F share = (wh.peak_force * gt3r::ee::int_to_f(l.group_wheels[k])) / x.axle_load[k];
            if (g.scale == 2 || g.scale == 3) push = push * share;
            if (g.scale == 1 || g.scale == 3) lim = lim * share;
        }
        x.offset_rate[i] = rate + push * c.dt;
        x.tires.steer_offset[i] = off + x.offset_rate[i] * c.dt;
        const F o = x.tires.steer_offset[i];
        if (g.mode == 2) {
            const F d = o - wh.steer;
            if (lim < d) x.tires.steer_offset[i] = wh.steer + lim, x.offset_rate[i] = F();
            else if (d < -lim) x.tires.steer_offset[i] = wh.steer - lim, x.offset_rate[i] = F();
        } else {
            if (lim < o) x.tires.steer_offset[i] = lim, x.offset_rate[i] = F();
            else if (o < -lim) x.tires.steer_offset[i] = -lim, x.offset_rate[i] = F();
        }
        c.t[i].steer_sin = x.offset_rate[i], c.t[i].steer_cos = x.tires.steer_offset[i]; // (the drive block's +0x18 / +0x1C)
    }
}

void steer_follow(ex::Car& c, const SteerFollow& k, int r, int m, F target, F mean) {
    const size_t a = size_t(r & 1), i = size_t(2 * (r & 1) + (m & 1));
    const F cmd = c.steer_cmd, dt = c.dt;
    F acc = (target - cmd) * k.gain[a] - c.steer_rate * k.damping[a];
    F lim = k.rate[i], fast = k.fast[i];
    if (!(k.toward[a] == F()) && ((cmd < target && cmd < mean) || (target < cmd && mean < cmd))) {
        acc = acc + (mean - cmd) * k.toward[a]; // (toward the slip direction, beyond the command on the target's side)
        lim = k.rate_toward[i], fast = k.fast_toward[i];
    } else if ((F() < cmd && target < cmd) || (cmd < F() && cmd < target)) { // returning toward the center
        acc = acc - cmd * k.centering[a];
        lim = k.rate_back[i], fast = k.fast_back[i];
    }
    F w = c.steer_rate + acc * dt;
    if (k.by_speed[a] != 0) {
        const F v = c.speed, lo = k.speed_lo[a], hi = k.speed_hi[a];
        if (lo < v) lim = hi <= v ? fast : lim + ((fast - lim) * (v - lo)) / (hi - lo);
    }
    if (lim < w) w = lim;
    else if (w < -lim) w = -lim;
    const F next = cmd + w * dt;
    if ((cmd <= target && target <= next) || (target <= cmd && next <= target)) {
        c.steer_cmd = target;
        c.steer_rate = F();
        return;
    }
    c.steer_rate = w;
    c.steer_cmd = next;
}

void pad_steering(ex::Car& c, const ex::PadFrame& f, u8 course_kind, const rules::WheelLayout& l, const Controls& k) {
    const int n = l.count < 4 ? l.count : 4;
    // The steered wheels' (ahead of the center of gravity) mean slip direction and least surface class.
    F mean = F();
    int steered = 0;
    u8 cls = 2;
    for (int w = 0; w < n; ++w)
        if (gt3r::s8(l.fore_aft[size_t(w)]) > 0) {
            mean = mean + c.w[size_t(w)].slip_dir, ++steered;
            const u8 s = c.w[size_t(w)].surface;
            const u8 v = s < k.surface_class.size() ? k.surface_class[s] : 0;
            if (v < cls) cls = v;
        }
    mean = mean / gt3r::ee::int_to_f(steered);
    if (cls >= 2) cls = 0;
    const bool dirt = course_kind == 2;
    int rate = dirt ? 1 : 0;
    F v = c.speed;
    if (v < F()) v = F();
    F hi;
    if (f.kind == 6) hi = c.p.max_lock;
    else if (f.kind == 4) hi = ex::lookup(dirt ? c.p.steer_c : c.p.steer_a, v);
    else {
        rate = cls;
        hi = ex::lookup(rate == 1 ? c.p.steer_c : c.p.steer_b, v);
    }
    bool extend = f.kind != 6; // the slip direction's extension
    if (f.kind == 4) {
        const gt3r::s8 type = c.wheel_type;
        if (type == 1 || type == 2 || type == 3) { // the steering wheel's least lock
            const F least = k.wheel_lock[size_t((type == 2 ? 2 : 0) + (dirt ? 1 : 0))];
            if (hi < least) hi = least;
        }
        extend = !(type == 3 || type == 4);
    }
    F lo = -hi;
    if (extend && !(lo <= mean && mean <= hi)) {
        if (F() < mean) hi = mean;
        else if (mean < F()) lo = mean;
    }
    const F max = c.p.max_lock;
    if (max < hi) hi = max;
    if (lo < -max) lo = -max;

    const F stick = F::raw(0x39800000); // 1 / 4096
    if (!(f.flags & 1)) { // digital
        c.steer_class = 1;
        c.lock_hi = hi, c.lock_lo = lo;
        const F target = f.steer > 0 ? hi : f.steer < 0 ? lo : F();
        steer_follow(c, k.follow, rate, 0, target, mean);
    } else if (f.kind == 4) { // the steering wheel: its position is the command
        c.steer_class = 0;
        const F s = gt3r::ee::int_to_f(f.steer) * stick;
        const gt3r::s8 type = c.wheel_type;
        if (type >= 0 && type < 4) {
            ex::slew(c.lock_hi, hi, k.wheel_slew * c.dt);
            ex::slew(c.lock_lo, lo, k.wheel_slew * c.dt);
            c.steer_cmd = F() <= s ? c.lock_hi * s : -c.lock_lo * s;
        } else if (type == 4) c.steer_cmd = c.p.max_lock * s;
        else c.steer_cmd = F();
        return;
    } else if (f.kind == 6) { // the position scaled, within the full lock
        c.steer_class = 3;
        F s = gt3r::ee::int_to_f(f.steer) * k.jog_scale[dirt ? 1 : 0];
        if (kOne < s) s = kOne;
        else if (s < kMinusOne) s = kMinusOne;
        c.steer_cmd = c.p.max_lock * s;
        return;
    } else if (f.kind == 2 || f.kind == 3) {
        c.lock_hi = hi, c.lock_lo = lo;
        const F s = gt3r::ee::int_to_f(f.steer) * stick;
        const F target = F() <= s ? hi * s : -lo * s;
        if (f.steer != 0) c.steer_class = f.kind == 3 ? 1 : 2;
        steer_follow(c, k.follow, rate, c.steer_class == 1 ? 0 : 1, target, mean);
    }
    // The HUD's steering percentage for the followed kinds.
    if (c.steer_class == 1 || c.steer_class == 2) c.steer_pct = gt3r::s8(steer_pct_of(c.steer_cmd));
}

ex::PadFrame prefilter(ex::Car& c, const ex::PadFrame& in, const Controls& k, u8 special_row) {
    ex::PadFrame f = in;
    const size_t row = f.kind != 6 ? 0 : special_row ? 2 : 1;
    const u8 mode = k.prefilter_mode[row];
    const s32 gain = k.prefilter_gain[row];
    const s32 pos = c.wheel_pos, prev = c.wheel_pos_prev; // (signed halves)
    const s32 d1 = mode ? s32(f.steer) - pos : 0, d0 = mode ? pos - prev : 0;
    c.wheel_pos_prev = c.wheel_pos;
    c.wheel_pos = f.steer;
    if (mode == 0) return f;
    s32 s = s32(f.steer) + gain * d1;
    if (mode >= 2) s = s + gain * gain * (d1 - d0);
    f.steer = gt3r::s16(s < -0x1000 ? -0x1000 : s > 0x1000 ? 0x1000 : s);
    return f;
}

namespace {
F analog_pedal(const Controls& k, F p) { return p + k.analog_jump * (kOne - p); }
F ease(F from, F to, F up, F down) {
    if (from < to) {
        const F v = from + up;
        return to < v ? to : v;
    }
    if (!(to < from)) return from;
    const F v = from - down;
    return v < to ? to : v;
}
F up_to_one(F v, F step) {
    v = v + step;
    return kOne < v ? kOne : v;
}
F down_to_zero(F v, F step) {
    v = v - step;
    return v < F() ? F() : v;
}

using ex::stepless; // 0x3DB658

} // namespace

void pad_pedals(ex::Car& c, const ex::PadFrame& f, const Tables& t) {
    const Controls& k = t.controls;
    const F kStick = F::raw(0x39800000); // (1 / 4096)
    const bool wheel = f.kind == 4 || f.kind == 6, hybrid = c.p.d.kind == 3;
    const u8 style = c.control != 1 && c.driver_kind == 0 ? c.pedal_style : 0;

    // The throttle and the back axis.
    bool th_analog = (f.flags & 2) != 0, back_analog = (f.flags & 8) != 0;
    u32 th = th_analog ? f.throttle : u32(f.throttle) << 12 & 0xFFFF, back = back_analog ? f.back : u32(f.back) << 12 & 0xFFFF;
    if (c.hold != 0) back = 0;
    if (style <= 2) { // (the back axis replaces a smaller throttle)
        if (back < th) back = 0;
        else th_analog = back_analog, th = back;
    } else if (style == 5) back = 0;
    c.reverse_req = back != 0;
    F p = F();
    if (!th_analog) {
        p = c.throttle_pedal;
        if (th != 0) {
            p = up_to_one(p, k.throttle_up);
            c.throttle_state = back != 0 ? 2 : 1;
        } else {
            p = p - k.throttle_down;
            if (p < F()) c.throttle_state = 0, p = F();
            if (c.throttle_state == 2) c.reverse_req = 1;
        }
    } else if (th != 0) {
        p = analog_pedal(k, gt3r::ee::int_to_f(s32(th)) * kStick);
        if (!wheel && t.pedal_ramps) p = ease(c.throttle_pedal, p, k.throttle_up, k.throttle_down);
        c.throttle_state = 0;
    } else if (c.throttle_state != 0) {
        p = c.throttle_pedal - k.throttle_down;
        if (p <= F()) c.throttle_state = 0, p = F();
        if (c.throttle_state == 2) c.reverse_req = 1;
    }
    if (c.throttle_state == 0 && wheel && !hybrid) p = rules::pedal_curve(k.wheel_throttle, p);
    c.throttle_pedal = p;

    // The brake and the third axis.
    if (!(f.flags & 4)) c.brake_pedal = s16(f.brake) != 0 ? up_to_one(c.brake_pedal, k.brake_up) : down_to_zero(c.brake_pedal, k.brake_down);
    else {
        F b = gt3r::ee::int_to_f(s16(f.brake)) * kStick;
        if (!(b == F())) b = analog_pedal(k, b);
        if (wheel) b = rules::pedal_curve(k.wheel_brake, b);
        else if (t.pedal_ramps) b = ease(c.brake_pedal, b, k.brake_up, k.brake_down);
        c.brake_pedal = b;
    }
    c.shift_req = c.hold != 0 ? gt3r::s8(0) : f.shift;
    if (!(f.flags & 0x10)) c.handbrake = s16(f.third) != 0 ? up_to_one(c.handbrake, k.third_up) : down_to_zero(c.handbrake, k.third_down);
    else {
        const F h = gt3r::ee::int_to_f(s16(f.third)) * kStick;
        c.handbrake = h == F() ? h : analog_pedal(k, h);
    }

    // The clutch by the car and its gearbox.
    if (c.p.special == 8) {
        if (c.race_hold != 0) c.throttle_pedal = F();
        c.clutch_req = kOne;
        return;
    }
    const bool released = s16(f.throttle) == 0 && s16(f.back) == 0;
    if (hybrid) {
        rules::hybrid_clutch_request(c);
        rules::PadFrame g; // (0x3CC368: Gran Turismo 4's creep)
        g.throttle = f.throttle, g.back = f.back;
        rules::one_speed_creep(c, g);
        return;
    }
    // (a bound clutch pedal only where it works the clutch: not a gearbox without steps nor layout 7's motors; rules_drive.h)
    ex::PadFrame pf = f;
    if (u8(c.p.d.kind - 1) < 4 || c.p.d.layout == 7) pf.flags = u8(pf.flags & ~gt3r::sim::exact::kPadClutch);
    pad_clutch(c, pf, style);
    if (!stepless(c.p.d)) return;
    rules::stepless_creep(c, released);
}

void driver_input_pad(ex::Car& c, const ex::PadConstants&, const ex::PadFrame& in, u8 course_kind, const rules::WheelLayout& l,
                      const Tables& t, u8 special_row) {
    const ex::PadFrame f = prefilter(c, in, t.controls, special_row);
    c.full_throttle = 1;
    prologue::pad_hud(c, f);
    if (c.p.special != 4) pad_steering(c, f, course_kind, l, t.controls); // (4, the in-line lean's 0x3DE310, no car of the disc)
    pad_pedals(c, f, t);
    c.throttle = c.throttle_pedal;
    rules::brake_pedal(c, l, c.brake_pedal); // (0x3B22D0 = Gran Turismo 4's 0x343CF8: the pedal onto the layout's wheels)
}

void pad_watched(ex::Car& c, const ex::PadFrame& in, const Tables& t, u8 special_row) {
    const ex::PadFrame f = prefilter(c, in, t.controls, special_row);
    c.full_throttle = 1;
    if (c.control == 0) prologue::pad_hud(c, f);
}

void pitch_terms(const ex::Car& c, const rules::WheelLayout& l, const Tables& t, F& moment, F& lift) {
    F m = F(), up = F();
    const int n = l.count < 4 ? l.count : 4;
    for (int w = 0; w < n; ++w) {
        const ex::Wheel& wh = c.w[size_t(w)];
        const size_t a = l.axle[size_t(w)] & 1u, geo = l.geometry[size_t(w)] & 1u;
        const F f = (gt3r::ee::cos(wh.steer) * (wh.fx_drive + wh.fx_brake)) * (t.pitch_radius ? c.p.tire_radius[a] : c.p.width[a]);
        m = m + f * c.p.pitch_tire[geo];
        const gt3r::s8 fa = gt3r::s8(l.fore_aft[size_t(w)]);
        const F dist = geo ? c.p.dist_rear : c.p.dist_front;
        if (fa > 0) up = up + f / dist;
        else if (fa < 0) up = up - f / dist;
    }
    moment = m, lift = up;
}

bool start_hold(ex::Car& c, F box_heading) {
    const s32 n = c.hold;
    if (n == 0) return false;
    const F zero = F(), height = F::raw(0x3E999999); // 0.3 m
    // 0x375C40: the height over the ground by the counter (300 steps: rising out of 0.3 m over the first 30, held, 0 the last 30)
    int mode = 2;
    F offset = height;
    if (n >= 270) mode = 1, offset = (gt3r::ee::int_to_f(300 - n) * height) / F::raw(0x41F00000);
    else if (n < 30) mode = 0, offset = zero;
    // 0x375CC0: held there unless the body is above it, at rest in pitch and roll.
    const F target = c.ground_pos.z + offset;
    if (target < c.pos.z) return false;
    c.pos.z = target;
    c.vel.z = zero, c.roll = zero, c.pitch = zero, c.roll_rate = zero, c.pitch_rate = zero;
    if (mode == 2) { // (turned toward the box at 0.52 rad/s: 0x3B6350, the conductor's box heading)
        const F d = rules::angle_diff(box_heading, c.heading); // (0x377620 = 0x36CC40)
        if (!(d == zero)) {
            const F step = c.dt * F::raw(0x3F060A90);
            if (step < d) c.heading = c.heading + step;
            else if (d < -step) c.heading = c.heading - step;
            else c.heading = box_heading;
        }
    }
    rules::body_axes(c); // (0x377310)
    return true;
}

void attitude(ex::Car& c, const rules::WheelLayout& l, const Tables& t, F in_line_lean) {
    using gt3r::ee::cos;
    using gt3r::ee::sin;
    const F kRate = F::raw(0x3FC90FDA), kRollRate = F::raw(0x41490FDA), kAngle = F::raw(0x3F490FD9), kGravity = F::raw(0x411CCCCC);
    const F kHalf = F::raw(0x3F000000);
    const int n = l.count < 4 ? l.count : 4;
    const F dt = c.dt;
    F moment, lift;
    pitch_terms(c, l, t, moment, lift);
    if (start_hold(c, c.heading)) return; // (0x376330; ❓ the box's heading: no Prologue race sets a hold)
    // Pitch: the axles' body forces and dampers about their levers, and the tires' moment.
    std::array<F, 4> s{};
    for (int w = 0; w < n; ++w) s[l.axle[size_t(w)] & 3] = s[l.axle[size_t(w)] & 3] + c.body_force[size_t(w)];
    for (int w = 0; w < n; ++w) s[l.axle[size_t(w)] & 3] = s[l.axle[size_t(w)] & 3] + c.w[size_t(w)].damper_f;
    F rate = c.pitch_rate + (((s[0] * c.p.pitch_lever[0]) - (s[1] * c.p.pitch_lever[1])) + moment) * dt;
    if (kRate < rate) rate = kRate;
    else if (rate < -kRate) rate = -kRate;
    F angle = c.pitch + rate * dt;
    if (angle < -kAngle) angle = -kAngle, rate = F();
    else if (kAngle < angle) angle = kAngle, rate = F();
    c.pitch = angle, c.pitch_rate = rate;
    // Roll: the same by side (left plus, right minus) per axle.
    s = {};
    for (int pass = 0; pass < 2; ++pass)
        for (int w = 0; w < n; ++w) {
            const u8 side = l.side[size_t(w)];
            const F v = pass == 0 ? c.body_force[size_t(w)] : c.w[size_t(w)].damper_f;
            F& at = s[l.axle[size_t(w)] & 3];
            if (side == 0) at = at + v;
            else if (side == 1) at = at - v;
        }
    if (l.kind == 1) { // two wheels in line: a lean of their own
        F lean = -c.x4d0 * t.in_line[0];
        const F k = t.in_line[1];
        if (F() < k) {
            const F roll = c.roll;
            const F hw = c.p.width[0] * kHalf;
            const F tn = gt3r::ee::tan(roll), sn = sin(roll), cs = cos(roll);
            const F lean_angle = ex::atan2(rules::behaviour(), k * sn - hw * tn, k * cs);
            const F arm = (k * cos(roll)) / cos(lean_angle);
            lean = lean + ((c.p.mass * kGravity) * sin(lean_angle)) * arm;
        }
        lean = lean - in_line_lean * t.in_line[2];
        std::array<F, 4> spin{};
        for (int w = 0; w < n; ++w)
            spin[size_t(w)] = (c.w[size_t(w)].rim_speed / c.p.tire_radius[l.axle[size_t(w)] & 1u]) * cos(c.w[size_t(w)].steer);
        lean = lean + (t.in_line[3] * spin[0]) * c.inv_mass_eff;
        lean = lean + (t.in_line[4] * spin[0]) * c.yaw_rate;
        lean = lean + (t.in_line[5] * spin[1]) * c.yaw_rate;
        s[1] = s[1] + lean, s[0] = s[0] + lean;
    }
    rate = c.roll_rate + ((s[0] * c.p.roll_lever[0]) + (s[1] * c.p.roll_lever[1])) * dt;
    if (kRollRate < rate) rate = kRollRate;
    else if (rate < -kRollRate) rate = -kRollRate;
    angle = c.roll + rate * dt;
    if (angle < -kAngle) angle = -kAngle, rate = F();
    else if (kAngle < angle) angle = kAngle, rate = F();
    c.roll = angle, c.roll_rate = rate;
    rules::body_axes(c);
    // Heave.
    const u8 mode = t.normal_mode != 0 ? t.normal_mode : l.kind == 1 ? 1 : 0;
    if (mode == 0) { // the body forces and dampers along the body's up axis
        F sum = F();
        for (int w = 0; w < n; ++w) sum = sum + c.body_force[size_t(w)];
        for (int w = 0; w < n; ++w) sum = sum + c.w[size_t(w)].damper_f;
        sum = (sum + lift) * c.p.inv_sprung_mass;
        c.heave_acc = sum - c.up.z * kGravity;
        const F du = sum * dt;
        c.vel.x = c.vel.x + c.up.x * du, c.vel.y = c.vel.y + c.up.y * du, c.vel.z = c.vel.z + c.up.z * du;
        c.vel.z = c.vel.z - dt * kGravity;
        return;
    }
    // Each wheel's load: its ground's normal (mode 2) or the body's up axis against the ground's up axis, along the latter.
    const std::array<F, 3> g{c.ground_up.x, c.ground_up.y, c.ground_up.z};
    std::array<F, 3> acc{};
    for (int w = 0; w < n; ++w) {
        std::array<F, 3> d;
        if (mode == 2) {
            const ex::Vec3& nn = c.g[size_t(w)].normal;
            d = {nn.x, -nn.z, nn.y};
        } else d = {c.up.x, c.up.y, c.up.z};
        F f = F();
        for (size_t i = 0; i < 3; ++i) f = f + g[i] * d[i];
        f = f * c.w[size_t(w)].load;
        for (size_t i = 0; i < 3; ++i) acc[i] = acc[i] + f * g[i];
    }
    const F up = lift - (c.downforce[0] + c.downforce[1]);
    const std::array<F, 3> u{c.up.x, c.up.y, c.up.z};
    for (size_t i = 0; i < 3; ++i) acc[i] = acc[i] + up * u[i];
    for (size_t i = 0; i < 3; ++i) acc[i] = acc[i] * c.p.inv_sprung_mass;
    acc[2] = acc[2] - kGravity;
    F heave = F();
    std::array<F*, 3> v{&c.vel.x, &c.vel.y, &c.vel.z};
    for (size_t i = 0; i < 3; ++i) {
        *v[i] = *v[i] + acc[i] * dt;
        heave = heave + acc[i] * u[i];
    }
    c.heave_acc = heave;
}

namespace {

// 0x3753C8: the hub's rest point under the wheel's travel at its static place.
F rest_drop(const ex::Car& c, const CarPart& x, int w) {
    const rules::WheelLayout& l = x.layout;
    const size_t a = w < l.count ? (l.axle[size_t(w)] & 1u) : 0;
    const ex::Suspension& s = c.p.susp[a];
    return (-s.x_static - (c.p.tire_radius[a] - x.tire_drop[a])) + s.offset;
}

} // namespace

void query_points(ex::Car& c, const CarPart& x) {
    const rules::WheelLayout& l = x.layout;
    const int n = l.count < 4 ? l.count : 4;
    for (int w = 0; w < n; ++w) {
        const ex::Wheel& wh = c.w[size_t(w)];
        const F drop = rest_drop(c, x, w);
        ex::Ground& g = c.g[size_t(w)];
        g.x = (c.pos.x + wh.hub.x) + c.up.x * drop;
        g.h = (c.pos.z + wh.hub.z) + c.up.z * drop;
        g.z = -((c.pos.y + wh.hub.y) + c.up.y * drop);
    }
}

void road_bumps(ex::Car& c, const CarPart& x, const ex::SurfaceBumps& b) {
    const rules::WheelLayout& l = x.layout;
    const int n = l.count < 4 ? l.count : 4;
    for (int w = 0; w < n; ++w) {
        ex::Wheel& wh = c.w[size_t(w)];
        const ex::Ground& g = c.g[size_t(w)];
        if (g.miss) {
            wh.bump = F();
            continue;
        }
        const size_t s = wh.surface & 15;
        const F amp = b.amp[s];
        if (amp == F()) {
            wh.bump = F();
            continue;
        }
        F v = rules::bump_wave(b.mode[s], g.x, g.z, b.freq[s]); // (0x375340 = 0x369640)
        if (b.scaled[s]) v = v * wh.speed_ramp;
        wh.bump = v * amp;
    }
}

ex::GroundCounts ground_contact(ex::Car& c, const CarPart& x, const ex::CourseGround& course, const ex::SurfaceBumps& b, bool mark_flagged) {
    query_points(c, x);
    course.query(c.g, c.behaviour);
    const rules::WheelLayout& l = x.layout;
    const int n = l.count < 4 ? l.count : 4;
    ex::GroundCounts k; // (the layout's wheels on the road: on a pit-lane triangle, on a soft material 0x3B4738)
    for (int w = 0; w < n; ++w) {
        ex::Wheel& wh = c.w[size_t(w)];
        const ex::Ground& g = c.g[size_t(w)];
        if (g.miss) continue;
        wh.ground0 = g.height, wh.ground = g.height;
        wh.surface = u8(sim::surface_index(g.material, g.flags)); // (0x3B46C8 = Gran Turismo 4's 0x3F4E40)
        wh.x25 = g.x32, wh.surface_flags = g.flags;
        k.flagged += g.flags & 1;
        k.soft += b.soft[g.material & 15] != 0;
    }
    road_bumps(c, x, b);
    c.x535 = u8(c.x535 & 0xEF);
    c.road_seg = c.g[0].seg;
    if (k.flagged && mark_flagged) c.x535 = u8(c.x535 | 0x10);
    return k;
}

void susp_coords(ex::Car& c, const CarPart& x) {
    const rules::WheelLayout& l = x.layout;
    const int n = l.count < 4 ? l.count : 4;
    for (int w = 0; w < n; ++w) {
        const ex::Wheel& wh = c.w[size_t(w)];
        const size_t a = l.axle[size_t(w)] & 1u;
        const F drop = rest_drop(c, x, w);
        const F hub = (c.pos.z + wh.hub.z) + c.up.z * drop;
        F h = (hub - (wh.ground0 + wh.bump)) * c.ground_up.z;
        h = h / c.terrain;
        c.susp_x[size_t(w)] = ((h - c.p.tire_radius[a]) + c.p.susp[a].offset) - drop;
    }
}

void terrain(ex::Car& c, const CarPart& x) {
    F d = F();
    d = d + c.ground_up.x * c.up.x;
    d = d + c.ground_up.y * c.up.y;
    d = d + c.ground_up.z * c.up.z;
    c.terrain = d;
    susp_coords(c, x);
    c.bump_mask = u8(rules::bump_mask(c, x.layout, 0));
}

void bump_nudge(ex::Car& c, const CarPart& x) {
    const rules::WheelLayout& l = x.layout;
    const F kHalf = F::raw(0x3F000000);
    if (c.bump_mask == 0) return;
    rules::hub_heights(c, l, 1); // (0x3B4390)
    susp_coords(c, x);
    const u32 mask = rules::bump_mask(c, l, u32(c.bump_mask) << 4);
    c.bump_mask = u8(mask);
    const int n = l.count < 4 ? l.count : 4;
    if (mask & 0xF) {
        std::array<F, 4> d{};
        for (int w = 0; w < n; ++w) {
            const F p = c.p.susp[w < l.count ? (l.axle[size_t(w)] & 1u) : 0].bump_limit - c.susp_x[size_t(w)];
            d[size_t(w)] = p < F() ? F() : p;
        }
        F front = F(), rear = F(), left = F(), right = F();
        const F rw = c.p.rear_weight;
        switch (l.kind) {
        case 0:
            left = d[0] + (d[2] - d[0]) * rw, right = d[1] + (d[3] - d[1]) * rw;
            front = (d[0] + d[1]) * kHalf, rear = (d[2] + d[3]) * kHalf;
            break;
        case 1: front = d[0], rear = d[1]; break;
        case 2:
            front = d[0];
            left = front + (d[1] - front) * rw, right = front + (d[2] - front) * rw;
            rear = (d[1] + d[2]) * kHalf;
            break;
        case 3:
            rear = d[2];
            left = rear + (d[0] - rear) * x.front_share, right = rear + (d[1] - rear) * x.front_share;
            front = (d[0] + d[1]) * kHalf;
            break;
        default: break;
        }
        F lift = F();
        if (!(left == F() && right == F())) {
            if (right < left) {
                c.roll = c.roll + ex::atan2(rules::behaviour(), left - right, c.p.track);
                lift = right * kHalf;
            } else if (left < right) {
                c.roll = c.roll + ex::atan2(rules::behaviour(), left - right, c.p.track);
                lift = left * kHalf;
            } else lift = left * kHalf;
        }
        if (!(front == F() && rear == F())) {
            F half;
            if (rear < front) {
                c.pitch = c.pitch + ex::atan2(rules::behaviour(), front - rear, c.p.wheelbase);
                half = rear * kHalf;
            } else if (front < rear) {
                c.pitch = c.pitch + ex::atan2(rules::behaviour(), front - rear, c.p.wheelbase);
                half = front * kHalf;
            } else half = front * kHalf;
            lift = lift + half;
        }
        c.pos.z = c.pos.z + lift;
    }
    rules::body_axes(c);
    // The downward speed held to the vertical part of the velocity in the ground's plane.
    F along = F(), side = F();
    along = along + c.ground_fwd.x * c.vel.x, side = side + c.ground_lat.x * c.vel.x;
    along = along + c.ground_fwd.y * c.vel.y, side = side + c.ground_lat.y * c.vel.y;
    along = along + c.ground_fwd.z * c.vel.z, side = side + c.ground_lat.z * c.vel.z;
    F floor = along * c.ground_fwd.z + side * c.ground_lat.z;
    if (F() < floor) floor = F();
    if (c.vel.z < floor) c.vel.z = floor;
}

void ground_frame(ex::Car& c) {
    // (the layout's kind 0, the only one Prologue's cars have: its row 0, the special kinds 4 .. 6 that pick the others none)
    const F g0 = c.w[0].ground, g1 = c.w[1].ground, g2 = c.w[2].ground, g3 = c.w[3].ground;
    const F w = c.p.rear_weight, half = F::raw(0x3F000000);
    c.ground_pos.x = c.pos.x, c.ground_pos.y = c.pos.y;
    const F rise = ((g0 + g1) - (g2 + g3)) * half;
    const F u = g0 + (g2 - g0) * w, v = g1 + (g3 - g1) * w;
    c.ground_pitch = ex::atan2(c.behaviour, rise, c.p.wheelbase);
    c.ground_roll = ex::atan2(c.behaviour, u - v, c.p.track);
    c.ground_pos.z = (u + v) * half;
    rules::body_axes(c.ground_pitch, c.ground_roll, c.heading, c.ground_fwd, c.ground_lat, c.ground_up); // (0x377310)
}

} // namespace gt4r::sim::prologue
