// gt4r_diff's run of the computer drivers (diff.h run_ai): a field of the program's own drivers in the program's own
// race, run in the interpreter, its lap times beside ours (sim::ai::run_field), the drivers' routines compared in
// place at every call (docs/specs/ai.md "Checks").

#include "diff.h"
#include "base/ee_math.h"
#include "gt4r/sim/ai/ee_math.h"
#include "collide_check.h"
#include "whole_step.h"
#include "orig.h"
#include "pit_check.h"
#include "gt4r/sim/ai/bspec_skill.h"
#include "taps.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/grid.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/exact_bridge.h"
#include "sim/exact/race_inputs.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <set>

namespace gt4r::diff {

namespace {

constexpr u32 kAiCourse = 0xDA50;    // the conductor's AI course object (K)
constexpr Pa kLapLength{0x46A0B0}; // (K): the course's lap length
constexpr u32 kDistance = 0x4A4;     // F+: the car's distance along the course
constexpr u32 kSpeed = 0x53C;        // F+: its speed (m/s)

// A car's state block (F): `F + off` its place of v1.01's F +off in the running program's record.
struct FAt {
    u32 car;
    u32 operator+(u32 off) const { return car + car_off(kF + off); }
};


// The program's race's cars as our drivers read them (drivers.h Cars): each car's record read from the interpreter's
// memory into ours before every step.
class ProgramCars final : public sim::ai::Cars {
public:
    // The records start as our session's for the same cars (the parameter block's members the program's record has no
    // known place for), the state read over them at every refresh.
    ProgramCars(Ee& ee, const OrigRace& o, db::SpecDb& sdb, const sim::Program& program, const course::Runway& road)
        : ee_(ee), o_(o), ground_(road), recs_(size_t(o.cars)), states_(size_t(o.cars)), specs_(size_t(o.cars)) {
        std::vector<sim::Entry> entries(size_t(o.cars));
        for (int i = 0; i < o.cars; ++i) {
            ee.read_bytes(o.entries[size_t(i)] + entry_layout().equipment, entries[size_t(i)].equipment.bytes.data(), sim::Equipment::kSize);
            sim::build_spec(sdb, program, entries[size_t(i)].equipment, 0, specs_[size_t(i)]);
        }
        const sim::Session ours(sdb, program, std::make_shared<const course::Runway>(road), entries);
        for (int i = 0; i < o.cars; ++i) recs_[size_t(i)].car = ours.record(size_t(i)), recs_[size_t(i)].x = ours.gt4_record(size_t(i));
        loose_ = ee.call(pa(0x34C998), {Arg::ptr(o.cond)}).v0_s32() != 0; // the course's kind: loose (dirt, snow)
        refresh();
    }
    void refresh() {
        for (int i = 0; i < o_.cars; ++i) {
            const size_t k = size_t(i);
            load(recs_[k], read_image(ee_, o_.car(i)));
            const FAt F{o_.car(i)};
            race::CarState& st = states_[k];
            // (0x3658F0: the line's crossings less those backwards still to take back, these not after the car's run)
            st.course_v = ee_.rf(F + kDistance), st.lap = s16(ee_.r16(F + 0x4AC)) - (ee_.r8(F + 0x4B2) ? 0 : int(ee_.r8(F + 0x4B0)));
            const auto& c = recs_[k].car;
            st.speed = c.speed.host();
            st.brake = c.brake_pedal.host();
            st.position = {c.pos.x.host(), c.pos.z.host(), -c.pos.y.host()};
            const float fx = c.fwd.x.host(), fy = c.fwd.y.host(), l = std::max(std::hypot(fx, fy), 1e-6f);
            st.forward = {fx / l, 0, -fy / l};
            // The parameter block's members the drivers read that the record's mirror has no place for, as the program has them.
            {
                const u32 P = ee_.r32(o_.car(i) + 0x10);
                recs_[k].car.p.top_speed = gt3r::ee::F::raw(ee_.r32(P + block_off(0xFD8)));
            }
            for (int w = 0; w < 4; ++w) st.wheels[w].on_ground = true, st.wheels[w].material = u8(c.w[size_t(w)].surface), st.wheels[w].surface = 0;
        }
    }
    size_t size() const override { return size_t(o_.cars); }
    const gt3r::sim::exact::Car& record(size_t i) const override { return recs_[i].car; }
    const race::CarState& state(size_t i) const override { return states_[i]; }
    const sim::Spec& spec(size_t i) const override { return specs_[i]; }
    bool loose() const override { return loose_; }
    const sim::RoadGround& ground() const override { return ground_; }
    const sim::Extra& extra(size_t i) const override { return recs_[i].x; }
    bool hits(size_t i, bool& front, bool& rear) const override {
        const u32 body = cond_body(o_.cond, i);
        front = ee_.r32(body + body_off(0x434)) != 0, rear = ee_.r32(body + body_off(0x438)) != 0;
        return true;
    }
    bool lat_filter(size_t i, gt3r::ee::F& x) const override {
        x = gt3r::ee::F::raw(ee_.r32(o_.car(int(i)) + car_off(kF + 0x560)));
        return true;
    }
    bool course_rate(size_t i, gt3r::ee::F& x) const override {
        x = gt3r::ee::F::raw(ee_.r32(o_.car(int(i)) + car_off(kF + 0x650)));
        return true;
    }
    bool rank(size_t i, int& r) const override {
        r = gt3r::s8(ee_.r8(o_.car(int(i)) + car_off(kF + 0x4AF)));
        return true;
    }
    bool finished(size_t i) const override { return ee_.r8(o_.car(int(i)) + car_off(kF + 0x4B2)) != 0; }
    bool wear_on() const override { return ee_.r8(o_.cond + 4 + 0x68) != 0 || ee_.r8(o_.cond + 4 + 0x69) != 0; }
    bool japan() const override { return gt4r::diff::japan(); }
    bool marks(size_t i, bool& lane, bool& tire_out) const override {
        const FAt F{o_.car(int(i))};
        lane = (ee_.r8(F + 0x4B1) & 0x10) != 0, tire_out = ee_.r8(F + 0x5C2) != 0;
        return true;
    }
    bool clock(u32& c) const override {
        c = ee_.r32(o_.cond + cond_off(0xF89C));
        return true;
    }

private:
    Ee& ee_;
    const OrigRace& o_;
    sim::RoadGround ground_;
    std::vector<sim::Record> recs_;
    std::vector<race::CarState> states_;
    std::vector<sim::Spec> specs_;
    bool loose_ = false;
};

// The drivers' course object K: the one the first car's driver points at (D +0xEC, as the drivers' routines take it; the
// online public test's is not at v1.01's conductor place), else the conductor's.
u32 ai_course(Ee& ee, const OrigRace& o) {
    const u32 k = o.cars > 0 ? ee.r32(o.car(0) + 0x14 + 0xEC) : 0;
    return k != 0 ? k : o.cond + cond_off(kAiCourse);
}

// The driver object D of car i (the car's +0x14) as our drivers' probe state.
sim::ai::Field::Probe probe_of(Ee& ee, const OrigRace& o, int i, float lap) {
    using gt3r::ee::F;
    const u32 D = o.car(i) + 0x14;
    sim::ai::Field::Probe p;
    p.line = ee.r8(D + 0x1C), p.next = ee.r8(D + 0x1D), p.mode = ee.r8(D + 0x1E), p.next_kind = ee.r8(D + 0x1F), p.status = gt3r::s8(ee.r8(D + 0x43));
    p.follow = gt3r::s8(ee.r8(D + 0x51)), p.chain = ee.r8(D + 0x6A);
    p.v_cur = F::raw(ee.r32(D + 0x24)), p.v_next = F::raw(ee.r32(D + 0x28)), p.contact = F::raw(ee.r32(D + 0x44));
    float s = ee.rf(o.car(i) + car_off(kF + kDistance));
    p.s = s; // (as it stands: 0 off the gates, the lap's length on the line)
    p.rand = ee.r16(D + 0x68);
    p.corner_mult = F::raw(ee.r32(D + 0xB8)), p.brake_mult = F::raw(ee.r32(D + 0xBC));
    p.alongside_mult = F::raw(ee.r32(D + 0xC0));
    for (u32 k = 0; k < 8; ++k) p.zone[k] = ee.r8(D + 0x48 + k);
    p.cooldown = s16(ee.r16(D + 0x18));
    p.state = ee.r8(D + 0x1B), p.prev_line = ee.r8(D + 0x21), p.state_hold = ee.r8(D + 0x6B), p.start_flag = ee.r8(D + 0x1A);
    p.stop_count = ee.r8(D + 0x52), p.pit = ee.r8(D + 0x20), p.arc_ticks = ee.r16(D + 0x22);
    p.blend = F::raw(ee.r32(D + 0x2C)), p.offset = F::raw(ee.r32(D + 0x54));
    p.gap_left = F::raw(ee.r32(D + 0x58)), p.gap_right = F::raw(ee.r32(D + 0x5C));
    p.steer = F::raw(ee.r32(D + 0x30)), p.throttle = F::raw(ee.r32(D + 0x34)), p.brake = F::raw(ee.r32(D + 0x38));
    p.reverse = ee.r8(D + 0x3E) != 0, p.shift_lock = ee.r16(D + 0x3C);
    p.aim_x = F::raw(ee.r32(o.car(i) + car_off(kF + 0x61C))), p.aim_y = F::raw(ee.r32(o.car(i) + car_off(kF + 0x620)));
    p.kind = ee.r8(o.car(i) + car_off(kF + 0x467)), p.ended = ee.r8(o.car(i) + car_off(kF + 0x4B2)) != 0;
    for (u32 k = 0; k < 5; ++k) p.pd_last[k] = F::raw(ee.r32(D + 4 * k));
    p.pd_rate = F::raw(ee.r32(o.car(i) + car_off(kF + 0x484)));
    for (u32 k = 0; k < 0x40; ++k) p.record[k] = ee.r8(o.car(i) + 0x8C + k);
    p.car_class = sim::ai::bspec_class(F::raw(ee.r32(ee.r32(o.car(i) + 0x10) + block_off(0xFE0))));
    p.threat = gt3r::s8(ee.r8(D + 0x53)), p.threat_gap = F::raw(ee.r32(D + 0x60)), p.threat_rate = F::raw(ee.r32(D + 0x64));
    return p;
}

struct Tally {
    u64 n = 0, off = 0;
    double worst = 0;
    std::string example;
    void add(const char* what, double theirs, double ours, double tol = 1e-5) {
        ++n;
        const double d = std::fabs(theirs - ours), rel = d / std::max(1e-6, std::fabs(theirs));
        if (rel > tol && d > 1e-6) {
            ++off;
            if (rel > worst) {
                worst = rel;
                char b[160];
                std::snprintf(b, sizeof b, "%s: the program's %.6g, ours %.6g", what, theirs, ours);
                example = b;
            }
        }
    }
    // Bit for bit.
    void bits(const char* what, u32 theirs, gt3r::ee::F ours) {
        ++n;
        if (theirs == ours.bits) return;
        ++off;
        float t;
        std::memcpy(&t, &theirs, 4);
        const double rel = std::fabs(double(t) - ours.value()) / std::max(1e-6, std::fabs(double(t)));
        if (example.empty() || rel > worst) {
            worst = rel;
            char b[200];
            std::snprintf(b, sizeof b, "%s: the program's %.9g (%08X), ours %.9g (%08X)", what, double(t), theirs, ours.value(), ours.bits);
            example = b;
        }
    }
    void print(const char* name) const {
        std::printf("  %-34s %8llu compared, %6llu differ%s%s\n", name, (unsigned long long)n, (unsigned long long)off, off ? "; worst " : "",
                    off ? example.c_str() : "");
    }
};

// The program's prepared lines (K +0x08: per line a u32 count, the points at +0x40, 0x40 bytes each) against ours.
void check_lines(Ee& ee, const OrigRace& o, const sim::ai::Field& field, std::map<std::string, Tally>& t) {
    const u32 K = ai_course(ee, o), table = ee.r32(K + 8);
    for (int k = 1; k < 8; ++k) {
        const u32 line = table ? ee.r32(table + 4 * u32(k)) : 0;
        const auto& ours = field.lines().line(k);
        t["line present"].add("line", line ? 1 : 0, ours.empty() ? 0 : 1, 0);
        if (!line) continue;
        // The line as the program's own accessor (0x469F08 / 0x469FC8) gives it: 0x40-byte points ("ADLN" files), or the older
        // fixed-point files' 0x28-byte ones, where the fields prepared at +0x28 .. +0x34 fall on the next point's first ones
        // (so only those no write reaches are compared).
        const u32 view = ee.alloc(16);
        ee.call(pa(0x469F08), {Arg::ptr(view), Arg::ptr(K), Arg::integer(k)});
        const u32 n = ee.r32(view + 4), first = ee.r32(view + 8);
        const bool wide = ee.r8(view) != 0;
        t["line points"].add("count", n, double(ours.size()), 0);
        if (std::getenv("GT4R_AI_LINES") && ours.empty()) // (a line only the program has)
            for (u32 i = 0; i < n; ++i) std::printf("  line %d point %2u (the program's only): distance %9.3f\n", k, i, double(ee.rf(first + (wide ? 0x40 : 0x28) * i + 0x14)));
        for (u32 i = 0; i < n && i < ours.size(); ++i) {
            const u32 P = first + (wide ? 0x40 : 0x28) * i;
            const sim::ai::LinePoint& q = ours[i];
            char w[48];
            std::snprintf(w, sizeof w, "line %d point %u", k, i);
            t[wide ? "line distance" : "fixed-point line distance"].bits(w, ee.r32(P + 0x14), gt3r::ee::F(q.dist));
            if (std::getenv("GT4R_AI_LINES"))
                std::printf("  line %d point %2u: distance %9.3f / %9.3f slope %+.5f / %+.5f bank %+.5f / %+.5f x %8.2f / %8.2f y %8.2f / %8.2f\n", k, i,
                            double(ee.rf(P + 0x14)), double(q.dist), double(ee.rf(P + 0x1C)), double(q.slope), double(ee.rf(P + 0x20)), double(q.bank),
                            double(ee.rf(P + 4)), double(q.x), double(ee.rf(P + 8)), double(q.y)),
                std::printf("      height %9.3f / %9.3f\n", double(ee.rf(P + 0x0C)), double(q.height));
            if (!wide) {
                t["fixed-point line surface"].add(w, ee.r8(P + 0x12), q.surface, 0);
                t["fixed-point line radius"].bits(w, ee.r32(P + 0x18), gt3r::ee::F(q.radius));
                t["fixed-point line slope"].bits(w, ee.r32(P + 0x1C), gt3r::ee::F(q.slope));
                t["fixed-point line bank"].bits(w, ee.r32(P + 0x20), gt3r::ee::F(q.bank));
                t["fixed-point line heading"].bits(w, ee.r32(P + 0x24), gt3r::ee::F(q.heading));
                continue;
            }
            t["line height"].bits(w, ee.r32(P + 0x0C), gt3r::ee::F(q.height));
            t["line x"].bits(w, ee.r32(P + 0x04), gt3r::ee::F(q.x));
            t["line y"].bits(w, ee.r32(P + 0x08), gt3r::ee::F(q.y));
            t["line radius"].bits(w, ee.r32(P + 0x18), gt3r::ee::F(q.radius));
            t["line heading"].bits(w, ee.r32(P + 0x24), gt3r::ee::F(q.heading));
            t["line slope"].bits(w, ee.r32(P + 0x1C), gt3r::ee::F(q.slope));
            t["line bank"].bits(w, ee.r32(P + 0x20), gt3r::ee::F(q.bank));
            t["line surface"].add(w, ee.r8(P + 0x12), q.surface, 0);
            t["line kind"].add(w, ee.r8(P + 0x00), q.kind, 0);
            t["line length"].bits(w, ee.r32(P + 0x2C), gt3r::ee::F(q.length));
            t["line rise"].bits(w, ee.r32(P + 0x30), gt3r::ee::F(q.rise));
            t["line pitch"].bits(w, ee.r32(P + 0x34), gt3r::ee::F(q.pitch));
            t["line crest"].add(w, ee.r8(P + 0x28), q.crest ? 1 : 0, 0);
        }
    }
}

// Each driver's parameter block against ours.
void check_params(Ee& ee, const OrigRace& o, const sim::ai::Field& field, std::map<std::string, Tally>& t) {
    for (int i = 0; i < o.cars; ++i) {
        const u32 PB = ee.r32(o.cond + cond_off(0x10024) + 4 * u32(i));
        if (!PB) continue;
        const sim::ai::Params& p = field.params(size_t(i));
        auto f = [&](const char* n, u32 off, gt3r::ee::F ours) { t[std::string("params ") + n].bits(n, ee.r32(PB + off), ours); };
        f("brake", 0x00, p.brake), f("corner scale", 0x04, p.corner_scale), f("corner offset", 0x08, p.corner_offset), f("yaw gain", 0x0C, p.yaw_gain);
        f("sat throttle", 0x10, p.sat_throttle), f("sat brake", 0x14, p.sat_brake), f("look speed", 0x18, p.look_speed), f("look min", 0x1C, p.look_min);
        f("look max", 0x20, p.look_max), f("front weight", 0x58, p.front_weight), f("corner bonus", 0x5C, p.corner_bonus), f("steer rate", 0x60, p.steer_rate);
        f("pit speed", 0x64, p.pit_speed), f("throttle", 0x6C, p.throttle), f("downforce", 0x70, p.downforce);
        // (SCPS-17001 v1.05's block has no aero bonus word: what follows it is 4 bytes earlier)
        const u32 a = japan() ? 4 : 0;
        if (!japan()) f("aero bonus", 0x74, p.aero_bonus);
        f("bonus angle", 0x7C - a, p.bonus_angle), f("bonus speed", 0x80 - a, p.bonus_speed);
        t["params bonus ticks"].add("ticks", double(ee.r32(PB + 0x68)), p.bonus_ticks, 0);
        t["params straight bonus"].add("flag", ee.r8(PB + 0x78 - a), p.straight_bonus ? 1 : 0, 0);
        for (u32 k = 0; k < 3; ++k) f("grip", 0xA8 - a + 4 * k, p.grip[k]);
    }
}

// Each driver's own state as its set-up leaves it: who drives, the event's share of its skill and its pace level.
void check_setup(Ee& ee, const OrigRace& o, const sim::ai::Field& field, float lap, std::map<std::string, Tally>& t) {
    for (int i = 0; i < o.cars; ++i) {
        const sim::ai::Field::Probe th = probe_of(ee, o, i, lap), my = field.probe_get(size_t(i));
        char w[32];
        std::snprintf(w, sizeof w, "car %d", i);
        t["set-up who drives"].add(w, gt3r::s8(ee.r8(o.car(i) + car_off(kF + 0x466))), field.control(size_t(i)), 0);
        t["set-up pace level"].add(w, ee.r8(o.car(i) + 0x14 + 0x6D), field.pace_level(size_t(i)), 0);
        t["set-up passing"].add(w, ee.r8(o.car(i) + 0x14 + 0x6E) ? 1 : 0, field.overtaking(size_t(i)) ? 1 : 0, 0);
        // (a player's car's are its driver's skill from his record, 0x468C50: gt4r_diff bspec)
        if (field.control(size_t(i)) != 2) continue;
        t["set-up multipliers"].bits(w, th.corner_mult.bits, my.corner_mult);
        t["set-up multipliers"].bits(w, th.brake_mult.bits, my.brake_mult);
        t["set-up multipliers"].bits(w, th.alongside_mult.bits, my.alongside_mult);
    }
}

const sim::ai::Cars* pcars_for_checks = nullptr;

// Every point's speed of each driver's line (0x4674F0) against ours, the driver's state as the program's.
void check_corners(Ee& ee, const OrigRace& o, sim::ai::Field& field, float lap, std::map<std::string, Tally>& t) {
    for (int i = 0; i < o.cars; ++i) {
        const sim::ai::Field::Probe p = probe_of(ee, o, i, lap);
        field.probe_set(size_t(i), p);
        const auto& pts = field.lines().line(p.line);
        for (int k = 0; k < int(pts.size()); ++k) {
            const u32 bits = ee.call(pa(0x4674F0), {Arg::ptr(o.car(i) + 0x14), Arg::integer(k)}).f0;
            char w[64];
            std::snprintf(w, sizeof w, "car %d line %d point %d", i, p.line, k);
            const gt3r::ee::F mine = field.probe_corner_speed(size_t(i), k);
            t["corner speed"].bits(w, bits, mine);
            static int shown = 0;
            if (std::getenv("GT4R_AI_CORNER") && bits != mine.bits && shown++ < 6) {
                const auto& q = pts[size_t(k)];
                const u32 P = ee.r32(o.car(i) + 0x10);
                const u32 lay = u32(ee.call(pa(0x359510), {Arg::ptr(P)}).v0.lo);
                const u32 rf = u32(ee.call(pa(0x360F80), {Arg::ptr(P), Arg::integer(ee.r8(lay + 0xC)), Arg::integer(q.surface)}).v0.lo);
                const u32 g = ee.call(pa(0x467470), {Arg::ptr(o.car(i)), Arg::integer(q.surface)}).f0;
                const sim::Extra& x = pcars_for_checks->extra(size_t(i));
                const u8 cls = x.tires.tire_index[0][size_t(q.surface)];
                std::printf("  %s: surface %d, record +%X class %d/%d mu %08X/%08X grip %08X/%08X aigrip %08X w %08X/%08X bank %08X r %08X\n", w, q.surface,
                            rf - P, (rf - P - 0x410) / 0x1EC, cls, ee.r32(rf + 8 + 4 * u32(q.surface)), x.tires.tire[cls].mu[size_t(q.surface)].bits,
                            ee.r32(rf), x.tires.tire[cls].grip.bits, g, ee.r32(ee.r32(o.cond + cond_off(0x10024) + 4 * u32(i)) + 0x58), field.params(size_t(i)).front_weight.bits,
                            gt3r::ee::F(q.bank).bits, gt3r::ee::F(q.radius).bits);
                const u32 rr = u32(ee.call(pa(0x360F80), {Arg::ptr(P), Arg::integer(ee.r8(lay + 0xD)), Arg::integer(q.surface)}).v0.lo);
                std::printf("    layout C %d D %d 10 %d; rear record +%X mu %08X grip %08X; ours class %d mu %08X grip %08X\n", ee.r8(lay + 0xC), ee.r8(lay + 0xD),
                            ee.r8(lay + 0x10), rr - P, ee.r32(rr + 8 + 4 * u32(q.surface)), ee.r32(rr), x.tires.tire_index[1][size_t(q.surface)],
                            x.tires.tire[x.tires.tire_index[1][size_t(q.surface)]].mu[size_t(q.surface)].bits, x.tires.tire[x.tires.tire_index[1][size_t(q.surface)]].grip.bits);
                const u32 Kl = ee.r32(ee.r32(ai_course(ee, o) + 8) + 4 * u32(p.line)), Pt = Kl + 0x40 + 0x40 * u32(k);
                std::printf("    flags P+0x104A %d F+0x5C2 %d\n", ee.r8(P + block_off(0x104A)), ee.r8(o.car(i) + car_off(kF + 0x5C2)));
                std::printf("    axle grip %08X %08X ours %08X %08X; speed %08X ours %08X; mult %08X ctl %d kind %d\n", ee.r32(P + block_off(0xFD0)), ee.r32(P + block_off(0xFD4)), x.tires.axle_grip[0].bits, x.tires.axle_grip[1].bits, bits, mine.bits, p.corner_mult.bits, ee.r8(o.car(i) + car_off(kF + 0x466)), p.kind);
                std::printf("    program's point: radius %08X bank %08X crest %d surf %d spd %d\n", ee.r32(Pt + 0x18), ee.r32(Pt + 0x20), ee.r8(Pt + 0x28), ee.r8(Pt + 0x12),
                            gt3r::s8(ee.r8(Pt + 2)));
                const u32 T = da(0x623E50);
                std::printf("    T[A] %d T[B] %d T[9] %d lo(1) %08X hi %08X ours %08X %08X; T+0x90 %08X ours %08X; zone %02X%02X%02X%02X\n", ee.r8(T + 0xA), ee.r8(T + 0xB),
                            ee.r8(T + 9), u32(ee.call(pa(0x359568), {Arg::ptr(T + 0xAC), Arg::fbits(0x3F800000)}).f0),
                            u32(ee.call(pa(0x359568), {Arg::ptr(T + 0xB8), Arg::fbits(0x3F800000)}).f0), field.tables().tuning.corner_lo.at(gt3r::ee::F(1.0f)).bits,
                            field.tables().tuning.corner_hi.at(gt3r::ee::F(1.0f)).bits, ee.r32(T + 0x90), field.tables().tuning.alongside_share.bits,
                            ee.r8(o.car(i) + 0x14 + 0x49), ee.r8(o.car(i) + 0x14 + 0x4A), ee.r8(o.car(i) + 0x14 + 0x4B), ee.r8(o.car(i) + 0x14 + 0x4C));
            }
        }
    }
}

// The index of a driver's next point. Behind the line of a course without a lap the program's distance is under 0 and the index stays
// 0; ours, the distance a lap on, has the count, which is the first point too: both as 0 there.
int next_point(const sim::ai::Field& field, bool no_lap, const sim::ai::Field::Probe& p) {
    return no_lap && p.next == int(field.lines().line(p.line).size()) ? 0 : p.next;
}

// The braking routine (0x463EA8) of each driver against ours, from the same state (the program's driver object kept as
// it was).
void check_braking(Ee& ee, const OrigRace& o, sim::ai::Field& field, float lap, bool no_lap, std::map<std::string, Tally>& t) {
    for (int i = 0; i < o.cars; ++i) {
        const u32 D = o.car(i) + 0x14;
        u8 saved[0xF0];
        ee.read_bytes(D, saved, sizeof saved);
        const sim::ai::Field::Probe p = probe_of(ee, o, i, lap);
        field.probe_set(size_t(i), p);
        const u32 bits = ee.call(pa(0x463EA8), {Arg::ptr(D)}).f0;
        float theirs;
        std::memcpy(&theirs, &bits, 4);
        (void)theirs;
        const sim::ai::Field::Probe after = probe_of(ee, o, i, lap);
        const gt3r::ee::F ours = field.probe_braking(size_t(i));
        const sim::ai::Field::Probe mine = field.probe_get(size_t(i));
        ee.write_bytes(D, ByteSpan(saved, sizeof saved));
        char w[96];
        std::snprintf(w, sizeof w, "car %d s %.1f next %d", i, double(p.s), p.next);
        t["braking multiplier"].bits(w, bits, ours);
        t["braking status"].add(w, after.status, mine.status, 0);
        t["braking mode"].add(w, after.mode, mine.mode, 0);
        t["braking next"].add(w, next_point(field, no_lap, after), next_point(field, no_lap, mine), 0);
        t["braking v_next"].bits(w, after.v_next.bits, mine.v_next);
        if (std::getenv("GT4R_AI_BRAKING") && (after.status != mine.status || after.mode != mine.mode))
            std::printf("  %s v %.2f: status %d/%d mode %d/%d next %d/%d v_next %.3f/%.3f mult %.3f/%.3f\n", w, double(ee.rf(o.car(i) + car_off(kF + kSpeed))),
                        after.status, mine.status, after.mode, mine.mode, after.next, mine.next, after.v_next.value(), mine.v_next.value(), double(theirs), ours.value());
    }
}

// A line's place at a distance (0x46B480) against ours: each car's line at its distance and on to 60 m ahead.
void check_places(Ee& ee, const OrigRace& o, sim::ai::Field& field, std::map<std::string, Tally>& t) {
    using gt3r::ee::F;
    const u32 out = ee.alloc(16);
    for (int i = 0; i < o.cars; ++i) {
        const u32 D = o.car(i) + 0x14;
        const int line = ee.r8(D + 0x1C), hint = ee.r8(D + 0x1D);
        if (line == 4) continue;
        const F s0 = F::raw(ee.r32(o.car(i) + car_off(kF + kDistance)));
        for (int k = 0; k < 7; ++k) {
            const F s = s0 + F(float(k * 10) - 3.0f);
            ee.write_bytes(out, ByteSpan(reinterpret_cast<const u8*>("\0\0\0\0\0\0\0\0\0\0\0\0"), 12));
            ee.call(pa(0x46B480), {Arg::ptr(ai_course(ee, o)), Arg::integer(line), Arg::integer(hint), Arg::ptr(out), Arg::ptr(out + 4), Arg::ptr(out + 8),
                               Arg::integer(0), Arg::integer(0), Arg::fbits(s.bits)});
            F x, y, h;
            field.probe_place(line, hint, s, x, y, h);
            char w[64];
            std::snprintf(w, sizeof w, "car %d line %d s %.2f", i, line, s.value());
            t["place x"].bits(w, ee.r32(out), x);
            t["place y"].bits(w, ee.r32(out + 4), y);
            t["place height"].bits(w, ee.r32(out + 8), h);
        }
    }
}

// The program's sinf, cosf and atan2f (0x57D2B8, 0x57D1F0, 0x57D118) against the engine's.
void check_math(Ee& ee, const sim::Program& program, std::map<std::string, Tally>& t) {
    using gt3r::ee::F;
    u32 x = 12345;
    for (int i = 0; i < 4000; ++i) {
        x = x * 1103515245u + 12345u;
        const F a = F(float(int(x >> 8) % 20000 - 10000) * 0.00071f);
        x = x * 1103515245u + 12345u;
        const F b = F(float(int(x >> 8) % 20000 - 10000) * 0.013f);
        char w[64];
        std::snprintf(w, sizeof w, "%.6g %.6g", a.value(), b.value());
        t["math sin"].bits(w, ee.call(pa(0x57D2B8), {Arg::fbits(a.bits)}).f0, gt3r::ee::sin(a));
        t["math cos"].bits(w, ee.call(pa(0x57D1F0), {Arg::fbits(a.bits)}).f0, gt3r::ee::cos(a));
        t["math atan2"].bits(w, ee.call(pa(0x57D118), {Arg::fbits(a.bits), Arg::fbits(b.bits)}).f0, sim::ai::atan2(a, b));
        t["math atan"].bits(w, ee.call(pa(0x57D008), {Arg::fbits(a.bits)}).f0, gt3r::ee::atan(a));
    }
    // The race's generator (0x579330 / 0x578598 on a word of our own): 40,000 numbers from several starting words.
    const u32 word = ee.alloc(16);
    for (u32 start : {0x12345678u, 0u, 0xFFFFFFFFu, 0x80000000u, 0x7FFFFFFFu, 0x0000FFFFu, 0xDEADBEEFu, 0x00010000u}) {
        sim::ai::RaceRandom ours(start, program.release() == sim::Release::OnlineTest);
        ee.w32(word, start);
        for (int i = 0; i < 5000; ++i) {
            char w[48];
            std::snprintf(w, sizeof w, "from %08X, %d", start, i);
            const gt3r::ee::F mine = ours.next();
            t["race random"].bits(w, ee.call(pa(0x578598), {Arg::ptr(word)}).f0, mine);
            t["race random word"].add(w, double(ee.r32(word)), double(ours.state()), 0);
        }
    }
}

// A driver as one of the routines that change it outside its decision leaves it (the end of a run, the pit lane's steps, B-spec's
// commands), against ours.
void same_driver(Tally& t, const char* w, const sim::ai::Field::Probe& th, const sim::ai::Field::Probe& my) {
    t.add(w, th.kind * 1000 + th.stop_count, my.kind * 1000 + my.stop_count, 0);
    t.add(w, th.line * 10 + th.prev_line, my.line * 10 + my.prev_line, 0);
    t.add(w, th.next * 100 + th.mode * 10 + th.next_kind, my.next * 100 + my.mode * 10 + my.next_kind, 0);
    t.add(w, th.rand, my.rand, 0);
    t.add(w, th.ended, my.ended, 0);
    t.bits(w, th.v_cur.bits, my.v_cur), t.bits(w, th.v_next.bits, my.v_next), t.bits(w, th.blend.bits, my.blend), t.bits(w, th.offset.bits, my.offset);
    t.bits(w, th.corner_mult.bits, my.corner_mult), t.bits(w, th.brake_mult.bits, my.brake_mult);
}

// The decision (0x465078) and the proximity pass (0x3F4638) at every call: ours run from the program's state at the
// call's entry, compared with what the program leaves at the call's exit.
class CallChecks {
public:
    CallChecks(Ee& ee, const OrigRace& o, sim::ai::Field& field, ProgramCars& cars, float lap, bool no_lap, std::map<std::string, Tally>& t)
        : ee_(ee), o_(o), field_(field), cars_(cars), lap_(lap), no_lap_(no_lap), t_(t) {}
    void install() {
        ee_.add_probe(pa(0x465078), [this](Ee&) { decision_in(); });
        ee_.add_probe(pa(0x3F4638), [this](Ee&) { proximity_in(); });
        // The end of a run and the pit lane's steps, as the race itself asks for them.
        const std::pair<u32, const char*> asked[] = {{0x343D78, "end of a run (the race's)"}, {0x3453A0, "onto the pit lane"}, {0x345400, "onto the stop line"},
                                                     {0x345450, "off the stop line"}, {0x345228, "back to the race"}};
        for (const auto& [at, name] : asked) ee_.add_probe(pa(at), [this, at, name](Ee& e) { routine_in(at, name, e); });
        // 0x3491AC, the active steering's line heading (0x4649F0's return in the pad cars' steering 0x348850, after the car's
        // decision; $s1 = F): ours as the race world feeds it (Field::line_heading_at / line_mode_at).
        ee_.add_probe(pa(0x3491AC), [this](Ee& e) {
            for (int i = 0; i < o_.cars; ++i)
                if (o_.car(i) + kF == e.g32(17)) {
                    char w[48];
                    std::snprintf(w, sizeof w, "car %d", i);
                    t_["active steering line heading"].bits(w, e.fpr[0], field_.line_heading_at(size_t(i)));
                    if (std::getenv("GT4R_AI_ACTIVETRACE") && e.fpr[0] != field_.line_heading_at(size_t(i)).bits) {
                        const auto p = field_.probe_get(size_t(i));
                        std::printf("  active: line %u/%d next %u/%d s %.3f v %.2f: %.6f / %.6f\n", e.r8(o_.car(i) + 0x30), p.line, e.r8(o_.car(i) + 0x31), p.next,
                                    double(e.rf(o_.car(i) + car_off(kF + kDistance))), double(e.rf(o_.car(i) + car_off(kF + 0x53C))), double(gt3r::ee::F::raw(e.fpr[0]).host()),
                                    double(field_.line_heading_at(size_t(i)).host()));
                    }
                    t_["active steering mode"].add(w, e.r8(o_.car(i) + 0x32), field_.line_mode_at(size_t(i)), 0);
                }
        });
        // 0x469E58, the suggested gear's speed: ours from the driver as the call finds it, against D +0x40 / +0x41 after.
        ee_.add_probe(pa(0x469E58), [this](Ee& e) {
            const u32 D = u32(e.a(0));
            using gt3r::ee::F;
            // GT4R_AI_SUGFORCE: the driver's targets and mode made up around the car's speed at the call (every branch run)
            if (std::getenv("GT4R_AI_SUGFORCE")) {
                const float sp = e.rf(e.r32(D + 0xE8) + car_off(kF + kSpeed));
                const u32 n = ++sug_force_;
                e.wf(D + 0x28, sp * (0.5f + 0.25f * float(n % 4)));
                e.wf(D + 0x24, sp * (0.4f + 0.3f * float((n / 4) % 4)));
                e.w8(D + 0x1E, u8((n / 16) % 5));
            }
            const F vnext = F::raw(e.r32(D + 0x28)), vcur = F::raw(e.r32(D + 0x24)), v = F::raw(e.r32(e.r32(D + 0xE8) + car_off(kF + kSpeed)));
            const int mode = e.r8(D + 0x1E);
            F target = vnext;
            if (mode == 4 && !(vnext < vcur)) target = vcur;
            if (std::getenv("GT4R_AI_SUGTRACE") && (++sug_n_ % 120) == 1)
                std::printf("  suggest: mode %d v_next %g v_cur %g speed %g\n", mode, double(vnext.host()), double(vcur.host()), double(v.host()));
            sug_d_ = D, sug_on_ = !(v < target), sug_firm_ = sug_on_ && (mode == 3 || mode == 4), sug_sp_ = e.g32(29);
            const u32 ra = e.g32(31);
            if (sug_rets_.insert(ra).second)
                ee_.add_probe(ra, [this](Ee& x) {
                    if (!sug_d_ || x.g32(29) != sug_sp_) return;
                    const gt3r::s8 gear = gt3r::s8(x.r8(sug_d_ + 0x40));
                    t_["suggested gear set"].add("set", gear != -1 ? 1 : 0, sug_on_ ? 1 : 0, 0);
                    t_["suggested gear firm"].add("firm", x.r8(sug_d_ + 0x41), sug_firm_ ? 1 : 0, 0);
                    if (gear != -1) t_["suggested gear (the program's set)"].add("gear", gear, gear, 0);
                    sug_d_ = 0;
                });
        });
    }

private:
    struct Pending {
        u32 sp;
        int car;
        sim::ai::Field::Probe ours;
    };
    void load_all() {
        cars_.refresh();
        for (int j = 0; j < o_.cars; ++j) field_.probe_set(size_t(j), probe_of(ee_, o_, j, lap_));
    }
    void at_return(u32 ra) {
        if (returns_.insert(ra).second) ee_.add_probe(ra, [this](Ee&) { decision_out(), proximity_out(), routine_out(); });
    }
    void routine_in(u32 at, const char* name, Ee& e) {
        routine_.name = nullptr;
        for (int i = 0; i < o_.cars; ++i) {
            if (o_.car(i) != u32(e.a(0))) continue;
            const int mode = int(e.a(1));
            if (at == 0x343D78 && (mode < 0 || mode > 3)) return;
            load_all();
            const size_t k = size_t(i);
            if (at == 0x343D78) field_.finish(k, mode);
            else if (at == 0x3453A0) field_.pit_enter(k);
            else if (at == 0x345400) field_.pit_stop(k);
            else if (at == 0x345450) field_.pit_leave(k);
            else if (const int kind = field_.kind(k); kind >= 2 && kind <= 4) field_.pit_return(k);
            else field_.release_rolling(k); // (a car let go out of its rolling start)
            routine_ = {name, e.g32(29), i, field_.probe_get(k)};
            return at_return(e.g32(31));
        }
    }
    void routine_out() {
        if (!routine_.name || routine_.sp != ee_.g32(29)) return;
        char w[32];
        std::snprintf(w, sizeof w, "car %d", routine_.car);
        same_driver(t_[routine_.name], w, probe_of(ee_, o_, routine_.car, lap_), routine_.ours);
        routine_.name = nullptr;
    }
    struct Routine {
        const char* name = nullptr;
        u32 sp = 0;
        int car = 0;
        sim::ai::Field::Probe ours;
    } routine_;
    u64 pd_seen_ = 0;
    void decision_in() {
        const u32 D = u32(ee_.a(0));
        int car = -1;
        for (int i = 0; i < o_.cars; ++i)
            if (o_.car(i) + 0x14 == D) car = i;
        if (car < 0) return;
        load_all();
        decisions_.push_back({ee_.g32(29), car, field_.probe_decide(size_t(car))});
        at_return(ee_.g32(31));
    }
    void decision_out() {
        if (decisions_.empty() || decisions_.back().sp != ee_.g32(29)) return;
        const Pending p = decisions_.back();
        decisions_.pop_back();
        const sim::ai::Field::Probe th = probe_of(ee_, o_, p.car, lap_);
        const sim::ai::Field::Probe& my = p.ours;
        char w[64];
        std::snprintf(w, sizeof w, "car %d at %.1f s", p.car, double(ee_.r32(o_.cond + cond_off(0xF89C))) / 3000.0);
        t_["decision steer"].bits(w, th.steer.bits, my.steer);
        for (size_t k = 0; k < 5; ++k) t_["decision pd terms"].bits(w, th.pd_last[k].bits, my.pd_last[k]);
        t_["decision pd rate"].bits(w, th.pd_rate.bits, my.pd_rate);
        t_["decision bspec record"].add("record", th.record == my.record ? 1 : 0, 1, 0);
        if (th.record != my.record && std::getenv("GT4R_AI_RECTRACE"))
            for (u32 k = 0; k < 0x40; k += 2)
                if (th.record[k] != my.record[k] || th.record[k + 1] != my.record[k + 1])
                    std::printf("  record %s +%02X: the program's %u, ours %u\n", w, k, th.record[k] | (th.record[k + 1] << 8), my.record[k] | (my.record[k + 1] << 8));
        // (the record as the car's first decision leaves it counts as no change)
        if (!rec_last_.count(p.car)) rec_last_[p.car] = th.record;
        if (th.record != rec_last_[p.car]) {
            // (the changes with another car near: table e, record +0x38 ..)
            if (!std::equal(th.record.begin() + 0x38, th.record.end(), rec_last_[p.car].begin() + 0x38))
                t_["decision bspec record (the program's company)"].add("company", 1, 1, 0);
            rec_last_[p.car] = th.record;
            t_["decision bspec record (the program's changes)"].add("changes", 1, 1, 0);
        }
        if (std::getenv("GT4R_AI_PDTRACE") && th.pd_rate.bits != 0 && (++pd_seen_ % 600) == 1)
            std::printf("  pd %s: rate %g terms %g %g %g %g %g steer %g\n", w, double(th.pd_rate.host()), double(th.pd_last[0].host()), double(th.pd_last[1].host()),
                        double(th.pd_last[2].host()), double(th.pd_last[3].host()), double(th.pd_last[4].host()), double(th.steer.host()));
        t_["decision throttle"].bits(w, th.throttle.bits, my.throttle);
        t_["decision brake"].bits(w, th.brake.bits, my.brake);
        t_["decision aim x"].bits(w, th.aim_x.bits, my.aim_x);
        t_["decision aim y"].bits(w, th.aim_y.bits, my.aim_y);
        t_["decision blend"].bits(w, th.blend.bits, my.blend);
        t_["decision offset"].bits(w, th.offset.bits, my.offset);
        t_["decision v_cur"].bits(w, th.v_cur.bits, my.v_cur);
        t_["decision v_next"].bits(w, th.v_next.bits, my.v_next);
        t_["decision state"].add(w, th.state, my.state, 0);
        t_["decision state hold"].add(w, th.state_hold, my.state_hold, 0);
        t_["decision status"].add(w, th.status, my.status, 0);
        t_["decision line"].add(w, th.line * 10 + th.prev_line, my.line * 10 + my.prev_line, 0);
        t_["decision next"].add(w, next_point(field_, no_lap_, th), next_point(field_, no_lap_, my), 0);
        t_["decision mode"].add(w, th.mode, my.mode, 0);
        t_["decision arc ticks"].add(w, th.arc_ticks, my.arc_ticks, 0);
        t_["decision cooldown"].add(w, th.cooldown, my.cooldown, 0);
        t_["decision reverse, shift lock"].add(w, (th.reverse ? 1000 : 0) + th.shift_lock, (my.reverse ? 1000 : 0) + my.shift_lock, 0);
        t_["decision start flag"].add(w, th.start_flag, my.start_flag, 0);
        t_["decision kind, stop count"].add(w, th.kind * 1000 + th.stop_count, my.kind * 1000 + my.stop_count, 0);
        if (th.kind) ++kinds_[th.kind];
        // How often each situation was met (the decisions of a race that never reaches one prove nothing about it).
        {
            const FAt F{o_.car(p.car)};
            const int control = ee_.r8(F + 0x466), gear = ee_.r8(F + 0x520);
            const float speed = ee_.rf(F + kSpeed);
            auto met = [&](bool yes, const std::string& what) { if (yes) ++t_["met: " + what].n; };
            static const char* const who[] = {"pad", "B-spec", "computer", "control 3", "control 4"};
            met(th.kind != 0, std::string(control < 5 ? who[control] : "?") + " car, kind " + std::to_string(th.kind) + (th.line == 3 || th.line == 4 ? ", pit lines" : ""));
            met(th.state != 0, "recovery state " + std::to_string(th.state));
            met(th.reverse || gear == 0, "reverse");
            met(speed < -0.5f, "rolling backwards");
            met((ee_.r8(F + 0x4B1) & 0x10) != 0, "on the pit lane");
            met(th.follow >= 0, "following");
            met(th.contact.value() > 0, "near contact");
            const u32 body = cond_body(o_.cond, size_t(p.car));
            met(ee_.r32(body + body_off(0x434)) != 0 || ee_.r32(body + body_off(0x438)) != 0, "hit front or rear");
            met(ee_.r8(F + 0x5C2) != 0, "a tire out");
            met(ee_.r16(F + 0x4BA) != 0, "held in the box");
            met(th.line != 6, "off the main line");
            met(ee_.rf(o_.car(p.car) + car_off(0x5D0)) > 0 && ee_.rf(o_.car(p.car) + car_off(0x5D4)) <= 0, "out of fuel");
            met(speed > 200 / 3.6f, "faster than 200 km/h");
        }
        if (std::getenv("GT4R_AI_DBG") && th.throttle.bits != my.throttle.bits && shown_++ < 10) {
            const auto& c = cars_.record(size_t(p.car));
            const gt3r::ee::F load = -((c.rolling + c.drag) + (-((c.ground_fwd.z * c.p.mass) * gt3r::ee::F::raw(0x411CCCCC))));
            std::printf("  %s kind %d: throttle %.4f / %.4f; road load %08X / %08X; limits %d %d gear %d stop %d\n", w, th.kind, th.throttle.value(),
                        my.throttle.value(), ee_.r32(o_.car(p.car) + car_off(kF + 0x5BC)), load.bits, ee_.r8(o_.cond + cond_off(0xF818) + 0x42),
                        ee_.r8(o_.cond + cond_off(0xF818) + 0x43), int(c.gear), th.stop_count);
        }
        if (std::getenv("GT4R_AI_DECISION") && (th.steer.bits != my.steer.bits || th.throttle.bits != my.throttle.bits || th.brake.bits != my.brake.bits ||
                                                th.aim_x.bits != my.aim_x.bits || th.offset.bits != my.offset.bits) && shown_++ < 40) {
            std::printf("  offset %08X / %08X contact %08X kind %d hold %d rank %d cool %d\n", th.offset.bits, my.offset.bits, th.contact.bits,
                        ee_.r8(o_.car(p.car) + car_off(kF + 0x467)), ee_.r8(o_.car(p.car) + car_off(kF + 0x4BC)), gt3r::s8(ee_.r8(o_.car(p.car) + car_off(kF + 0x4AF))), th.cooldown);
            std::printf("  %s: steer %.6f/%.6f thr %.4f/%.4f brk %.3f/%.3f aim %.4f,%.4f / %.4f,%.4f state %d/%d status %d/%d mode %d/%d line %d/%d\n", w,
                        th.steer.value(), my.steer.value(), th.throttle.value(), my.throttle.value(), th.brake.value(), my.brake.value(),
                        th.aim_x.value(), th.aim_y.value(), my.aim_x.value(), my.aim_y.value(), th.state, my.state, th.status, my.status, th.mode,
                        my.mode, th.line, my.line);
        }
    }
    void proximity_in() {
        load_all();
        field_.probe_proximity();
        prox_.clear();
        for (int j = 0; j < o_.cars; ++j) prox_.push_back(field_.probe_get(size_t(j)));
        prox_sp_ = ee_.g32(29);
        at_return(ee_.g32(31));
    }
    void proximity_out() {
        if (prox_.empty() || prox_sp_ != ee_.g32(29)) return;
        for (int j = 0; j < o_.cars; ++j) {
            const sim::ai::Field::Probe th = probe_of(ee_, o_, j, lap_);
            const sim::ai::Field::Probe& my = prox_[size_t(j)];
            char w[48];
            std::snprintf(w, sizeof w, "car %d", j);
            for (int k = 0; k < 8; ++k) t_["proximity zone"].add(w, th.zone[size_t(k)] + 10 * k, my.zone[size_t(k)] + 10 * k, 0);
            t_["proximity contact"].bits(w, th.contact.bits, my.contact);
            t_["proximity follow"].add(w, th.follow, my.follow, 0);
            t_["proximity chain"].add(w, th.chain, my.chain, 0);
            t_["proximity gaps"].bits(w, th.gap_left.bits, my.gap_left);
            t_["proximity gaps"].bits(w, th.gap_right.bits, my.gap_right);
            // The threat record (0x469888 in the pairs pass): the car, its gap and closing speed.
            t_["proximity threat car"].add(w, th.threat, my.threat, 0);
            t_["proximity threat gap"].bits(w, th.threat_gap.bits, my.threat_gap);
            t_["proximity threat rate"].bits(w, th.threat_rate.bits, my.threat_rate);
            if (th.threat != -1) t_["proximity threat (the program's set)"].add(w, 1, 1, 0);
        }
        prox_.clear();
    }
    Ee& ee_;
    const OrigRace& o_;
    sim::ai::Field& field_;
    ProgramCars& cars_;
    float lap_;
    bool no_lap_; // (a course without a lap)
    std::map<std::string, Tally>& t_;
    std::vector<Pending> decisions_;
    std::vector<sim::ai::Field::Probe> prox_;
    u32 prox_sp_ = 0;
    std::set<u32> returns_, sug_rets_;
    u32 sug_d_ = 0, sug_sp_ = 0, sug_n_ = 0, sug_force_ = 0;
    std::map<int, std::array<u8, 0x40>> rec_last_;
    bool sug_on_ = false, sug_firm_ = false;
    int shown_ = 0;

public:
    std::map<int, u64> kinds_; // the decisions compared by the driver's kind (past the finish)
};

// A switch's list of events: "a,b,c;d,e" as its numbers.
std::vector<std::vector<double>> numbers(const char* name) {
    std::vector<std::vector<double>> out;
    const char* p = std::getenv(name);
    if (!p || !*p) return out;
    out.emplace_back();
    for (char* end = nullptr; *p; p = end) {
        out.back().push_back(std::strtod(p, &end));
        if (end == p) throw std::runtime_error(std::string(name) + ": not a list of numbers");
        if (*end == ';') out.emplace_back();
        if (*end) ++end;
    }
    return out;
}

std::string clock(double s) {
    char b[32];
    const int m = int(s / 60);
    std::snprintf(b, sizeof b, "%d'%06.3f", m, s - 60.0 * m);
    return b;
}

} // namespace

AiRunResult run_ai(Disc& disc, bool print, const std::string& course, const std::vector<std::string>& cars, int laps, AiRunOptions options) {
    if (std::getenv("GT4R_AI_OURS")) options.ours = true;
    if (std::getenv("GT4R_AI_CHECK")) options.checks = true;
    if (std::getenv("GT4R_AI_BAND")) options.band = true;
    AiRunResult result;
    OrigRace o;
    if (cars.empty() || cars.size() > std::size(o.pad)) {
        result.error = "expected one to six cars";
        return result;
    }
    db::SpecDb sdb = open_db(disc);
    Ee ee;
    boot(ee, disc, sdb);
    std::string err;
    set_extend_grid(japan() || running_release() == sim::Release::OnlineTest); // (boot has set the program)
    // GT4R_AI_EVENT=<throttle>,<braking>,<arcs>: the event's percents (the configuration's +0x0C / +0x10 / +0x14, a byte per driveline
    // class). A B-spec player enters the race in mode 1, with the player's controller.
    // GT4R_AI_NOSPREAD: the drivers told apart by their grid index, not by draws (0x469468 left out of the cars' set-up).
    const std::vector<std::vector<double>> event = numbers("GT4R_AI_EVENT");
    const bool percents = !event.empty() && event[0].size() > 2, no_spread = std::getenv("GT4R_AI_NOSPREAD") != nullptr;
    const std::vector<std::vector<double>> pads = numbers("GT4R_AI_PAD"), bspecs = numbers("GT4R_AI_BSPEC");
    int bspec_car = -1, bspec_level = -1, bspec_step = -1;
    if (!bspecs.empty()) {
        const auto& b = bspecs.front();
        if (bspecs.size() != 1 || (b.size() != 1 && b.size() != 3) || !(b[0] >= 0 && b[0] < double(cars.size())) || b[0] != std::trunc(b[0])) {
            result.error = "GT4R_AI_BSPEC expects a grid index (zero-based), optionally followed by pace and seconds";
            return result;
        }
        bspec_car = int(b[0]);
        if (b.size() == 3) {
            if (!(b[1] >= 0 && b[1] <= 4 && b[1] == std::trunc(b[1]) && b[2] >= 0 && b[2] * 60 <= std::numeric_limits<int>::max())) {
                result.error = "GT4R_AI_BSPEC expects pace 0 to 4 and a nonnegative command time";
                return result;
            }
            bspec_level = int(b[1]), bspec_step = int(b[2] * 60.0);
        }
    }
    const bool first_pad = percents && !pads.empty() && pads[0][0] == 0, first_bspec = bspec_car == 0;
    const auto before_init = [&] {
        if (first_bspec) o.set_mode(ee, 1);
        for (u32 k = 0; percents && k < 4; ++k)
            for (u32 e = 0; e < 3; ++e) ee.w8(o.cond + cond_off(0xF818) + 0x0C + 4 * e + k, u8(event[0][e]));
        if (no_spread) ee.hle(pa(0x469468), [](Ee&) {}, "the drivers' draws");
    };
    // GT4R_AI_TUNED=<build>: the cars with parts that fit them (tuned_equipment: 0 the last of each, else a mix).
    std::vector<std::array<u8, 0x178>> tuned;
    if (const char* b = std::getenv("GT4R_AI_TUNED")) {
        const sim::Program tables = sim::Program::load(disc);
        for (const std::string& c : cars)
            if (const auto eq = tuned_equipment(disc, sdb, tables, c, u32(std::atoi(b)))) tuned.push_back(*eq);
        if (tuned.size() != cars.size()) {
            result.error = "GT4R_AI_TUNED: a car without parts";
            if (print) std::printf("ai: %s\n", result.error.c_str());
            return result;
        }
    }
    if (!setup_race(ee, disc, sdb, course, cars, first_pad || first_bspec ? 1 : 0, o, err, true, tuned.empty() ? nullptr : &tuned, before_init)) {
        result.error = err;
        if (print) std::printf("ai: %s\n", err.c_str());
        return result;
    }
    // The rubber band off (the race's set-up from an event row is left out: the conductor's own values would hurry the
    // cars behind car 0; GT4R_AI_BAND keeps them).
    if (!options.band) ee.wf(o.cond + cond_off(0x7C), 0.0f), ee.wf(o.cond + cond_off(0x88), 0.0f), ee.wf(o.cond + cond_off(0x94), 1.0f);
    // GT4R_AI_AIDS: the driving aids' taps (taps_aids.cpp) on the computer drivers' cars.
    std::unique_ptr<ex::RaceInputs> aid_inputs;
    std::unique_ptr<Taps> aid_taps;
    if (std::getenv("GT4R_AI_AIDS")) {
        aid_inputs = std::make_unique<ex::RaceInputs>(ex::race_inputs(sim::core_program(sim::Program::load(disc)), ex::Conductor::SinglePlayer, ex::RaceConfig{}, false, 0));
        aid_taps = std::make_unique<Taps>(ee, o, *aid_inputs);
        add_taps_aids(*aid_taps);
    }
    // GT4R_AI_STEER: the steering phase's taps (taps_steer.cpp) on the computer drivers' cars.
    if (std::getenv("GT4R_AI_STEER")) {
        if (!aid_taps) {
            aid_inputs = std::make_unique<ex::RaceInputs>(ex::race_inputs(sim::core_program(sim::Program::load(disc)), ex::Conductor::SinglePlayer, ex::RaceConfig{}, false, 0));
            aid_taps = std::make_unique<Taps>(ee, o, *aid_inputs);
        }
        add_taps_steer(*aid_taps);
    }
    // GT4R_AI_STEPTAPS: the step's other ported routines' taps (step.cpp) on the computer drivers' cars.
    if (std::getenv("GT4R_AI_STEPTAPS")) {
        if (!aid_taps) {
            aid_inputs = std::make_unique<ex::RaceInputs>(ex::race_inputs(sim::core_program(sim::Program::load(disc)), ex::Conductor::SinglePlayer, ex::RaceConfig{}, false, 0));
            aid_taps = std::make_unique<Taps>(ee, o, *aid_inputs);
        }
        static const sim::Program step_program = sim::Program::load(disc); // (the taps that read the program's tables)
        set_step_program(&step_program);
        add_step_taps(*aid_taps);
    }
    // GT4R_AI_COLLIDE: the collision step and the road query against ours at every call (collide_check.cpp); =1 both,
    // =2 the collision step only, =3 the road query only.
    std::unique_ptr<CollideCheck> collide_check;
    if (const char* c = std::getenv("GT4R_AI_COLLIDE")) options.collide = std::atoi(c);
    if (options.collide) {
        const int mode = options.collide;
        collide_check = std::make_unique<CollideCheck>(ee, o, disc, course);
        collide_check->install(mode != 3, mode != 2);
        if (const char* s = std::getenv("GT4R_AI_COLLIDE_SHOVE")) {
            options.shove_every = std::atoi(s);
            if (const char* c = std::strchr(s, ',')) options.shove_speed = std::atof(c + 1);
        }
        collide_check->set_shove(options.shove_every, options.shove_speed);
    }
    if (std::getenv("GT4R_AI_DUMP")) {
        for (u32 a : {0x622080u, 0x622088u, 0x622090u, 0x622098u, 0x6220A0u, 0x6220A8u, 0x6220B0u, 0x6220C8u, 0x6220E0u, 0x623E40u}) {
            std::printf("%06X:", a);
            for (u32 k = 0; k < 24; ++k) std::printf(" %02X", ee.r8(pa(a) + k));
            std::printf("\n");
        }
    }
    const u32 lap_bits = ee.call(kLapLength, {Arg::ptr(ai_course(ee, o))}).f0;
    float lap_length;
    std::memcpy(&lap_length, &lap_bits, 4);
    result.lap_length = lap_length;
    // GT4R_AI_OURS: our drivers in the program's race (the decision 0x465078 replaced by ours on the program's cars).
    std::unique_ptr<course::Runway> road;
    std::unique_ptr<ProgramCars> pcars;
    std::unique_ptr<sim::ai::Field> field;
    std::unique_ptr<CallChecks> calls;
    std::unique_ptr<PitCheck> pit_check;
    bool no_lap = false; // a course without a lap
    // GT4R_AI_FINISH=<mode>,<seconds>[,<car>][;...]: the runs ended so, every car's or one's, in turn.
    // GT4R_AI_FUEL=<car>,<seconds>,<share>[;...]: that car's tank left with that share of what it holds (with GT4R_STEP_FUEL).
    // GT4R_AI_TURN=<car>,<seconds>,<degrees>[,<speed share>][;...]: that car turned on the spot and its speed over the ground scaled.
    const std::vector<std::vector<double>> finishes = numbers("GT4R_AI_FINISH"), turns = numbers("GT4R_AI_TURN"), pit_asks = numbers("GT4R_AI_PIT"),
                                           commands = numbers("GT4R_AI_COMMAND"), fuels = numbers("GT4R_AI_FUEL");
    const sim::Program program = sim::Program::load(disc);
    const bool ours = options.ours, checks = options.checks;
    std::map<std::string, Tally> tally;
    const char* whole_step = std::getenv("GT4R_AI_WHOLESTEP");
    sim::ai::Pace pace;
    if (ours || checks || std::getenv("GT4R_AI_PITCHECK") || whole_step || options.whole_race || bspec_car >= 0) {
        const gt3r::Volume::Entry* file = disc.volume().find("crs/" + course);
        const Bytes data = disc.volume().read(*file);
        const course::CourseFile parsed = course::CourseFile::parse(data);
        road = std::make_unique<course::Runway>(course::Runway::parse(parsed.section(data, course::kSlotRunway)));
        pcars = std::make_unique<ProgramCars>(ee, o, sdb, program, *road);
        pcars_for_checks = pcars.get();
        const std::optional<course::AiData> ad = sim::ai::Field::read(disc, course);
        if (!ad) {
            result.error = "no driver lines for " + course;
            return result;
        }
        std::vector<size_t> computer;
        for (int i = 0; i < o.cars; ++i) computer.push_back(size_t(i));
        // GT4R_AI_SOLO=1: the run as one alone (a free run's, a license test's): the conductor's virtual 6 (0x358248, the
        // races') answers 1, the computer drivers' passing off as their set-up (0x3F1890) then leaves it, and ours the same.
        if (std::getenv("GT4R_AI_SOLO")) {
            pace.solo = true;
            // (the routine from the race's own virtual table: the online public test has a row of routines answering 0 alike)
            ee.hle(ee.r32(ee.r32(o.cond + cond_off(0x10140)) + 0x34), [](Ee& e) { e.set_v0(1); }, "the conductor's virtual 6: a run alone");
            for (int i = 0; i < o.cars; ++i) ee.w8(o.car(i) + 0x14 + 0x6E, 0);
        }
        pace.random_spread = !no_spread;
        // (the course's: the drag strip, the start code's fourth digit, a course without a lap)
        const race::CourseStart start = race::course_start(sdb, course);
        pace.strip = start.strip, pace.start_look = u8(std::max(0, race::start_code_digit(start.code, 3))), pace.way = u8(start.way);
        no_lap = start.way == 1;
        for (size_t k = 0; percents && k < 4; ++k) pace.throttle[k] = u8(event[0][0]), pace.brake[k] = u8(event[0][1]), pace.corner[k] = u8(event[0][2]);
        field = std::make_unique<sim::ai::Field>(*pcars, *ad, program, computer, pace);
        if (first_bspec) field->set_bspec(0);
        else if (first_pad) field->set_shadow(0);
        // GT4R_AI_STEERMODE=<T[2]>: the steering mode this program leaves unused (2: the PD steering), in both races.
        if (const char* m = std::getenv("GT4R_AI_STEERMODE")) {
            ee.w8(da(0x623E52), u8(std::atoi(m)));
            field->set_steer_mode(u8(std::atoi(m)));
        }
        sim::ai::Field* f = field.get();
        const OrigRace* race = &o;
        if (checks) check_lines(ee, o, *field, tally), check_params(ee, o, *field, tally), check_setup(ee, o, *field, lap_length, tally), check_math(ee, program, tally);
        {
            // The band as the conductor holds it (+0x7C .. +0x94) and the race's mode (the configuration's +0x22).
            sim::ai::Field::Band b;
            auto rf = [&](u32 off) { return gt3r::ee::F::raw(ee.r32(o.cond + off)); };
            b.slow = rf(0x7C), b.slow_start = rf(0x80), b.slow_full = rf(0x84), b.fast = rf(0x88), b.fast_start = rf(0x8C), b.fast_full = rf(0x90);
            b.global = rf(0x94), b.mode = gt3r::s8(ee.r8(o.cond + cond_off(0xF818) + 0x22)), b.on = true;
            field->set_band(b);
        }
        // GT4R_AI_BSPEC=<car>[,<level>,<seconds>]: that car's driver as B-spec's (control source 1, its setup 0x3F1890), in
        // the program's race and ours; at <seconds> the pace command <level> (0x3F19E0) to both.
        if (bspec_car >= 0) {
            if (!first_bspec) {
                // For a synthetic B-spec rival change the computer entry after setup.
                // A B-spec player was set up directly by the program in mode 1.
                ee.w8(o.car(bspec_car) + car_off(kF + 0x466), 1);
                ee.call(pa(0x3F1890), {Arg::ptr(o.cond), Arg::integer(bspec_car)});
                field->set_bspec(size_t(bspec_car));
                const u32 PB = ee.r32(o.cond + cond_off(0x10024) + 4 * u32(bspec_car));
                ee.w32(PB + 0x0C, field->params(size_t(bspec_car)).yaw_gain.bits);
                ee.w16(o.car(bspec_car) + 0x14 + 0x68, field->probe_get(size_t(bspec_car)).rand);
            }
            // The record (car +0x8C, the save's) empty in both races (the harness's set-up leaves the program's unset),
            // so what the race adds shows; the class as the conversion leaves it.
            const std::array<u8, 0x40> none{};
            ee.write_bytes(o.car(bspec_car) + 0x8C, ByteSpan(none.data(), none.size()));
            const auto rating = gt3r::ee::F::raw(ee.r32(ee.r32(o.car(bspec_car) + 0x10) + block_off(0xFE0)));
            field->set_bspec_record(size_t(bspec_car), none, sim::ai::bspec_class(rating));
            if (first_bspec) {
                // As in RaceWorld::arm_bspec, the player's skill replaces the event's multipliers after the first plan.
                const bool flag = ee.r8(o.cond + cond_off(0xCBE7)) != 0;
                const auto skill = sim::ai::bspec_skill(sim::ai::BSpecTables::load(program), {}, rating, flag);
                if (!skill) throw std::runtime_error("B-spec driver skill unavailable");
                field->set_bspec_skill(0, skill->corner, skill->brake, skill->alongside);
                if (checks) {
                    const auto p = probe_of(ee, o, 0, lap_length);
                    tally["set-up B-spec skill"].bits("corner", p.corner_mult.bits, skill->corner);
                    tally["set-up B-spec skill"].bits("brake", p.brake_mult.bits, skill->brake);
                    tally["set-up B-spec skill"].bits("alongside", p.alongside_mult.bits, skill->alongside);
                }
            }
            // GT4R_AI_BSKILL=<corner>,<brake>,<alongside>: its skill's multipliers (D +0xB8 / +0xBC / +0xC0), in both races.
            if (const char* sk = std::getenv("GT4R_AI_BSKILL")) {
                float m[3] = {1, 1, 1};
                std::sscanf(sk, "%f,%f,%f", &m[0], &m[1], &m[2]);
                for (u32 k = 0; k < 3; ++k) ee.wf(o.car(bspec_car) + 0x14 + 0xB8 + 4 * k, m[k]);
                field->set_bspec_skill(size_t(bspec_car), gt3r::ee::F(m[0]), gt3r::ee::F(m[1]), gt3r::ee::F(m[2]));
            }
        }
        if (checks && !ours) {
            calls = std::make_unique<CallChecks>(ee, o, *field, *pcars, lap_length, no_lap, tally);
            calls->install();
        }
        field->prepared(); // (the program's race is prepared: its switches set)
        // GT4R_AI_PITCHECK: the pit pass (0x359008 / 0x35B060) against ours at every call (pit_check.cpp).
        if (std::getenv("GT4R_AI_PITCHECK")) {
            // (the race information's laps, the conductor's virtual 37: the pits' race state reads them)
            ee.w32(o.info, u32(laps));
            pit_check = std::make_unique<PitCheck>(ee, o, field->lines(), program, lap_length);
            // GT4R_AI_WEAR=<limit>: the race's tire wear on (the configuration's switch, conductor + 4 + 0x68) with that limit
            // (+0x20) for the tread left, so the wear phase asks for the pits.
            if (const char* w = std::getenv("GT4R_AI_WEAR")) ee.w8(o.cond + 4 + 0x68, 1), ee.wf(o.cond + 4 + 0x20, float(std::atof(w)));
            pit_check->install();
        }
        if (ours) ee.hle(
            pa(0x465078),
            [f, race](Ee& e) {
                const u32 D = u32(e.a(0));
                const u32 stride = cond_car(race->cond, 1) - cond_car(race->cond, 0);
                const int i = int((D - 0x14 - cond_car(race->cond, 0)) / stride);
                race::CarInput in;
                f->decide_car(size_t(i), in);
                const sim::ai::Field::Probe p = f->probe_get(size_t(i));
                e.w32(D + 0x30, p.steer.bits), e.w32(D + 0x34, p.throttle.bits), e.w32(D + 0x38, p.brake.bits);
                e.w8(D + 0x3E, p.reverse ? 1 : 0), e.w16(D + 0x3C, p.shift_lock);
                e.w8(D + 0x1E, u8(p.mode)), e.w8(D + 0x1B, u8(p.state)), e.w8(D + 0x1C, u8(p.line)), e.w8(D + 0x1D, u8(p.next));
                e.w8(D + 0x43, u8(p.status)), e.w8(D + 0x21, u8(p.prev_line)), e.w16(D + 0x22, p.arc_ticks);
                e.w32(D + 0x24, p.v_cur.bits), e.w32(D + 0x28, p.v_next.bits), e.w32(D + 0x2C, p.blend.bits), e.w32(D + 0x54, p.offset.bits);
            },
            "our decision");
    }
    result.cars.resize(cars.size());
    std::vector<double> lap_start(cars.size(), 0.0);
    std::vector<float> last_s(cars.size());
    std::vector<bool> started(cars.size(), false);
    for (size_t i = 0; i < cars.size(); ++i) {
        result.cars[i].car = cars[i];
        last_s[i] = ee.rf(o.car(int(i)) + car_off(kF + kDistance));
    }
    const int trace = std::getenv("GT4R_AI_TRACE") ? std::atoi(std::getenv("GT4R_AI_TRACE")) : -1;
    int limit = int((std::max(400.0, double(lap_length) / 5.0) * std::max(laps, 1) + 60.0) * 60.0);
    if (options.seconds > 0) limit = int(options.seconds * 60.0);
    if (const char* l = std::getenv("GT4R_AI_SECONDS")) limit = int(std::atof(l) * 60.0); // a set length of run
    std::unique_ptr<WholeStep> whole;
    int whole_from = 0;
    if (whole_step || options.whole_race) {
        whole = std::make_unique<WholeStep>(ee, o, disc, course, cars, *field, pace, options.whole_race);
        if (whole_step && !options.whole_race) whole_from = int(std::atof(whole_step) * 60.0);
    }
    int step = 0;
    try {
        for (; step < limit; ++step) {
            if (field) {
                pcars->refresh(), field->begin_step();
                // The time scales the program set at the last step's end against ours from the same cars.
                if (checks && step > 0)
                    for (int i = 0; i < o.cars; ++i) {
                        char w[48];
                        std::snprintf(w, sizeof w, "car %d step %d", i, step);
                        tally["band time scale"].bits(w, ee.r32(o.car(i) + car_off(kF + 0x444)), gt3r::ee::F::raw(field->time_scale_bits(size_t(i))));
                    }
            }
            // GT4R_AI_FINISH: 0x343D78 (the conductor's virtual 21) on the program's cars and ours from the same state, what it leaves compared.
            for (const auto& fin : finishes) {
                if (fin.size() < 2 || int(fin[1] * 60.0) != step || !field) continue;
                for (int i = 0; i < o.cars; ++i) {
                    if (fin.size() > 2 && i != int(fin[2])) continue;
                    const sim::ai::Field::Probe from = probe_of(ee, o, i, lap_length);
                    ee.call(pa(0x343D78), {Arg::ptr(o.car(i)), Arg::integer(s64(fin[0]))});
                    if (checks) field->probe_set(size_t(i), from);
                    field->finish(size_t(i), int(fin[0]));
                    if (!checks) continue;
                    const sim::ai::Field::Probe th = probe_of(ee, o, i, lap_length), my = field->probe_get(size_t(i));
                    char w[64];
                    std::snprintf(w, sizeof w, "car %d step %d mode %d", i, step, int(fin[0]));
                    same_driver(tally["end of a run"], w, th, my);
                    tally["end of a run's throttle share"].bits(w, ee.r32(ee.r32(o.cond + cond_off(0x10024) + 4 * u32(i)) + 0x6C), field->params(size_t(i)).throttle);
                }
            }
            for (const auto& fu : fuels)
                if (fu.size() > 2 && int(fu[1] * 60.0) == step && fu[0] >= 0 && fu[0] < o.cars) {
                    const u32 C = o.car(int(fu[0]));
                    ee.wf(C + car_off(0x5D4), ee.rf(C + car_off(0x5D0)) * float(fu[2]));
                }
            for (const auto& tn : turns)
                if (tn.size() > 2 && int(tn[1] * 60.0) == step && tn[0] >= 0 && tn[0] < o.cars) {
                    const FAt F{o.car(int(tn[0]))};
                    float h = ee.rf(F + 0x570) + float(tn[2] * 3.14159265358979 / 180.0);
                    ee.wf(F + 0x570, float(std::remainder(h, 2 * 3.14159265358979)));
                    if (tn.size() > 3)
                        for (u32 k = 0; k < 3; ++k) ee.wf(F + 0x544 + 4 * k, ee.rf(F + 0x544 + 4 * k) * float(tn[3]));
                }
            // GT4R_AI_PIT=<car>,<seconds>[;...]: that car's pit request (F +0x4B1 bit 3, as B-spec's command 6 and the wear's phase
            // 0x353218 set it) at that time; its pit fields printed every half second from then.
            for (const auto& ask : pit_asks) {
                const int pc = ask.empty() ? -1 : int(ask[0]), ps = ask.size() > 1 ? int(ask[1] * 60.0) : 0;
                if (pc >= 0 && pc < o.cars) {
                    const FAt F{o.car(pc)};
                    if (step == ps) ee.w8(F + 0x4B1, u8(ee.r8(F + 0x4B1) | 8));
                    if (print && step >= ps && step % 30 == 0)
                        std::printf("pit t %.1f d %.1f v %.1f kind %u line %u flags %02X 4B2 %u box %d service %04X hold %u 62E %u 64C %d 5C3 %u 5FA %u/%u pits %u\n", step / 60.0,
                                    double(ee.rf(F + kDistance)), double(ee.rf(F + 0x53C)) * 3.6, ee.r8(F + 0x467), ee.r8(o.car(pc) + 0x14 + 0x1C), ee.r8(F + 0x4B1),
                                    ee.r8(F + 0x4B2), int(gt3r::s8(ee.r8(F + 0x4B7))), ee.r16(F + 0x4B8), ee.r16(F + 0x4BA), ee.r8(F + 0x62E), int(s16(ee.r16(F + 0x64C))),
                                    ee.r8(F + 0x5C3), ee.r8(F + 0x5FA), ee.r8(F + 0x5FB), ee.r8(o.cond + cond_off(0xCBE0)));
                }
            }
            // GT4R_AI_DELAY=<car>,<steps>: that car's own start hold (conductor + 0xCBFC + 4 car, the missions' held starts) set
            // at the first step; when the program's hold (F + 0x4BC) lets it go and it starts to move printed.
            if (const char* de = std::getenv("GT4R_AI_DELAY")) {
                const int dc = std::atoi(de);
                const char* c = std::strchr(de, ',');
                if (step == 0 && dc >= 0 && dc < o.cars) ee.w32(o.cond + cond_off(0xCBFC) + 4 * u32(dc), c ? u32(std::atoi(c + 1)) : 0);
                if (dc >= 0 && dc < o.cars && print && (step < 4 || step % 30 == 0 || ee.r32(o.cond + cond_off(0xCBFC) + 4 * u32(dc)) == 1))
                    std::printf("delay t %.2f car %d counter %u hold %u speed %.2f km/h\n", step / 60.0, dc, ee.r32(o.cond + cond_off(0xCBFC) + 4 * u32(dc)),
                                ee.r8(o.car(dc) + car_off(kF + 0x4BC)), double(ee.rf(o.car(dc) + car_off(kF + kSpeed))) * 3.6);
            }
            // GT4R_AI_PAD=<car>: that car the pad's (control source 0, a steady part throttle, no steering): its own driver plans
            // and the input phase gives it the suggested gear (0x469E58, checked with GT4R_AI_CHECK).
            if (const char* pe = std::getenv("GT4R_AI_PAD")) {
                const int pc = std::atoi(pe);
                if (pc >= 0 && pc < o.cars) {
                    if (step == 0) {
                        ee.w8(o.car(pc) + car_off(kF + 0x466), 0);
                        if (field) {
                            field->set_shadow(size_t(pc));
                            // (its yaw gain as a pad's driver's, as B-spec's above)
                            ee.w32(ee.r32(o.cond + cond_off(0x10024) + 4 * u32(pc)) + 0x0C, field->params(size_t(pc)).yaw_gain.bits);
                        }
                    }
                    // (the pad follows the car's own driver's outputs of the last step, roughly: its steering over the lock)
                    const u32 D = o.car(pc) + 0x14;
                    o.pad[pc] = Pad{};
                    o.pad[pc].steer = std::clamp(-ee.rf(D + 0x30) / std::max(ee.rf(o.car(pc) + car_off(kF + 0x498)), 0.05f), -1.0f, 1.0f);
                    o.pad[pc].throttle = ee.rf(D + 0x34), o.pad[pc].brake = ee.rf(D + 0x38);
                    // GT4R_AI_ACTIVE: the stick let go on the straights (the active steering runs with it centered).
                    // Its pedals after the driver's target speeds (a pad car's decision leaves D +0x34 / +0x38 at 0).
                    if (std::getenv("GT4R_AI_ACTIVE")) {
                        if (std::fabs(o.pad[pc].steer) < 0.08f) o.pad[pc].steer = 0;
                        const int mode = ee.r8(D + 0x1E);
                        const float target = mode == 0 ? 100.0f : ee.rf(D + (mode < 3 ? 0x24 : 0x28)), gap = target * 0.93f - ee.rf(o.car(pc) + car_off(kF + 0x53C));
                        o.pad[pc].throttle = std::clamp(0.3f + gap * 0.5f, 0.0f, 1.0f), o.pad[pc].brake = std::clamp(-gap * 0.2f, 0.0f, 1.0f);
                    }
                    if (std::getenv("GT4R_AI_SUGFORCE")) o.pad[pc] = Pad{}, o.pad[pc].throttle = step < 600 ? 0.5f : 0.0f, o.pad[pc].brake = step < 600 ? 0.0f : 0.3f;
                }
            }
            auto command = [&](int level, int passing) {
                field->command(size_t(bspec_car), {level, passing});
                if (whole) whole->command(size_t(bspec_car), level, passing);
            };
            if (step == bspec_step && bspec_car >= 0) {
                ee.call(pa(0x3F19E0), {Arg::ptr(o.car(bspec_car)), Arg::integer(0), Arg::integer(4), Arg::integer(bspec_level)});
                command(bspec_level, -1);
                // GT4R_AI_PASS: passing turned on at the same time (command 5), so its lane changes teach it too.
                if (std::getenv("GT4R_AI_PASS")) {
                    ee.call(pa(0x3F19E0), {Arg::ptr(o.car(bspec_car)), Arg::integer(0), Arg::integer(5), Arg::integer(1)});
                    command(-1, 1);
                }
            }
            // GT4R_AI_COMMAND=<command>,<value>,<seconds>[;...]: B-spec's commands (0x3F19E0: 4 the pace level, 5 passing) to that car in both
            // races, what they leave compared.
            for (const auto& cm : commands) {
                if (cm.size() < 3 || int(cm[2] * 60.0) != step || bspec_car < 0 || !field) continue;
                const size_t k = size_t(bspec_car);
                const u32 D = o.car(bspec_car) + 0x14;
                if (checks) field->probe_set(k, probe_of(ee, o, bspec_car, lap_length));
                ee.call(pa(0x3F19E0), {Arg::ptr(o.car(bspec_car)), Arg::integer(0), Arg::integer(s64(cm[0])), Arg::integer(s64(cm[1]))});
                command(cm[0] == 4 ? int(cm[1]) : -1, cm[0] == 5 ? int(cm[1]) : -1);
                if (!checks) continue;
                char w[64];
                std::snprintf(w, sizeof w, "command %d, %d", int(cm[0]), int(cm[1]));
                same_driver(tally["B-spec command"], w, probe_of(ee, o, bspec_car, lap_length), field->probe_get(k));
                const bool tank = ee.rf(o.car(bspec_car) + car_off(0x5D0)) > 0; // (without one the shifts keep their speeds)
                tally["B-spec command's levels"].add(w, ee.r8(D + 0x6D) * 1000 + ee.r8(D + 0x6F) * 2 + (ee.r8(D + 0x6E) ? 1 : 0),
                                                     field->pace_level(k) * 1000 + (tank ? field->shift_factor(k) : 128) * 2 + (field->overtaking(k) ? 1 : 0), 0);
            }
            if (checks && !ours && step % 120 == 60) check_corners(ee, o, *field, lap_length, tally);
            if (checks && !ours && step % 4 == 1) check_braking(ee, o, *field, lap_length, no_lap, tally);
            if (checks && !ours && step % 60 == 30) check_places(ee, o, *field, tally);
            // GT4R_AI_WHOLESTEP=<from s>: from that time, every step of ours from the program's state compared (whole_step.cpp).
            if (whole && step >= whole_from) whole->before();
            if (std::getenv("GT4R_AI_PLACES") && step == 0) // (and before the first step)
                for (int i = 0; i < o.cars; ++i)
                    std::printf("place %d set-up: %.2f %.2f %.2f heading %.3f distance %.1f\n", i, double(ee.rf(o.car(i) + car_off(kF))), double(ee.rf(o.car(i) + car_off(kF + 8))),
                                double(-ee.rf(o.car(i) + car_off(kF + 4))), double(ee.rf(o.car(i) + car_off(kF + 0x570))), double(ee.rf(o.car(i) + car_off(kF + kDistance))));
            orig_step(ee, o);
            if (whole && step >= whole_from) whole->after();
            if (std::getenv("GT4R_AI_PLACES") && (step == 0 || step == 600)) // GT4R_AI_PLACES: every car's place (course x, height, z) and heading
                for (int i = 0; i < o.cars; ++i)
                    std::printf("place %d step %d: %.2f %.2f %.2f heading %.3f distance %.1f\n", i, step, double(ee.rf(o.car(i) + car_off(kF))), double(ee.rf(o.car(i) + car_off(kF + 8))),
                                double(-ee.rf(o.car(i) + car_off(kF + 4))), double(ee.rf(o.car(i) + car_off(kF + 0x570))), double(ee.rf(o.car(i) + car_off(kF + kDistance))));
            if (std::getenv("GT4R_AI_GEARTRACE") && step % 15 == 0) { // car 0's gearbox (F = car + 0x104)
                const FAt F{o.car(0)};
                if (step == 0) {
                    const u32 D = ee.r32(o.car(0) + 0x10) + block_off(0x234);
                    std::printf("up %u down %u %u %u %u course kind %u\n", ee.r16(D + 0x2E), ee.r16(D + 0x30), ee.r16(D + 0x32), ee.r16(D + 0x34), ee.r16(D + 0x36),
                                ee.r8(o.cond + cond_off(0x10000 - 0x3423)));
                }
                std::printf("t %.2f d %.1f tcs %d ascc %d brk %.2f v %.1f gear %d rpm %d clutch %d req %.2f lock %d hunt %d thr %.2f pedal %.2f\n", step / 60.0,
                            double(ee.rf(F + 0x4A4)), int(ee.r8(F + 0x5F9)), int(ee.r8(F + 0x5F8)), double(ee.rf(F + 0x48C)), double(ee.rf(F + 0x53C)) * 3.6,
                            int(ee.r8(F + 0x520)), int(s16(ee.r16(F + 0x4FA))), int(ee.r8(F + 0x522)), double(ee.rf(F + 0x514)), int(ee.r8(F + 0x526)),
                            int(ee.r16(F + 0x52A)), double(ee.rf(F + 0x494)), double(ee.rf(F + 0x488)));
            }
            if (field) field->end_step();
            const double t = double(step + 1) / 60.0;
            bool all = true;
            for (size_t i = 0; i < cars.size(); ++i) {
                AiCarRun& r = result.cars[i];
                const FAt F{o.car(int(i))};
                const float s = ee.rf(F + kDistance), v = ee.rf(F + kSpeed);
                r.top_speed = std::max(r.top_speed, v);
                if (t > 10.0 && !r.finished && std::fabs(v) < 5.0f / 3.6f) r.stuck += 1.0 / 60.0;
                if (!r.finished && last_s[i] > 0.75f * lap_length && s < 0.25f * lap_length) {
                    if (started[i]) {
                        r.laps.push_back(t - lap_start[i]);
                        r.total += r.laps.back();
                    }
                    started[i] = true;
                    lap_start[i] = t;
                    if (int(r.laps.size()) >= laps) r.finished = true;
                }
                last_s[i] = s;
                if (!r.finished) all = false;
                if (int(i) == trace && field && ours && step % 15 == 0) {
                    const sim::ai::Field::Snapshot sn = field->snapshot(i);
                    std::printf("  ours: dist %.1f to %.1f look %.1f\n", double(sn.brake_dist), double(sn.brake_to), double(sn.look));
                }
                if (int(i) == trace && step % 30 == 0) {
                    const u32 D = o.car(int(i)) + 0x14;
                    std::printf("%7.2f s %7.1f %5.1f km/h line %d next %2d mode %d status %d state %d cur %5.1f next %5.1f thr %.2f brk %.2f steer %+.3f\n", t,
                                double(s), double(v) * 3.6, ee.r8(D + 0x1C), ee.r8(D + 0x1D), ee.r8(D + 0x1E), ee.r8(D + 0x43), ee.r8(D + 0x1B),
                                double(ee.rf(D + 0x24)) * 3.6, double(ee.rf(D + 0x28)) * 3.6, double(ee.rf(D + 0x34)), double(ee.rf(D + 0x38)),
                                double(ee.rf(D + 0x30)));
                }
            }
            if (std::getenv("GT4R_AI_SCALE") && step % 600 == 0) {
                std::printf("%6.1f s scales:", t);
                for (int i = 0; i < o.cars; ++i) std::printf(" %.3f", double(ee.rf(o.car(i) + car_off(kF + 0x444))));
                std::printf("\n");
            }
            if (all) break;
        }
    } catch (const std::exception& e) {
        char b[160];
        std::snprintf(b, sizeof b, "stopped after %d steps: %s (pc %08X ra %08X)", step, e.what(), ee.cur_pc, ee.g32(31));
        result.error = b;
        if (print) std::printf("ai: %s\n", b);
    }
    // GT4R_AI_RECTRACE: the B-spec car's record at the run's end, the program's and ours (a[8], b[8], c[8], d[4], e[4]).
    if (bspec_car >= 0 && field && std::getenv("GT4R_AI_RECTRACE")) {
        const std::array<u8, 0x40> mine = field->bspec_record(size_t(bspec_car));
        for (u32 row = 0; row < 2; ++row) {
            std::printf("  record %s:", row ? "ours" : "the program's");
            for (u32 k = 0; k < 0x40; k += 2)
                std::printf(" %u", row ? u32(mine[k] | (mine[k + 1] << 8)) : u32(ee.r16(o.car(bspec_car) + 0x8C + k)));
            std::printf("\n");
        }
    }
    if (aid_taps && print) aid_taps->print();
    if (pit_check && print) pit_check->print();
    if (pit_check) {
        result.pit_calls = pit_check->calls(), result.pit_equal = pit_check->equal();
        const auto it = pit_check->counts().find(sim::ai::PitAction::CountStop);
        result.pit_stops = it == pit_check->counts().end() ? 0 : it->second;
        result.hold_calls = pit_check->hold_calls(), result.hold_equal = pit_check->hold_equal();
        result.request_calls = pit_check->need_calls(), result.request_equal = pit_check->need_equal(), result.requests = pit_check->need_asked();
        result.tire_change_calls = pit_check->change_calls(), result.tire_change_equal = pit_check->change_equal();
        result.pit_tire_cars = pit_check->list_calls(), result.pit_tire_equal = pit_check->list_equal();
    }
    if (collide_check && print) collide_check->print();
    if (whole) {
        result.whole_steps = whole->steps();
        if (print) whole->print();
        if (!whole->equal() && result.error.empty()) result.error = result.whole_steps ? "whole race step mismatch" : "no whole race steps compared";
    }
    if (collide_check) {
        result.collide_calls = collide_check->calls(), result.collide_equal = collide_check->clean(), result.collide_walls = collide_check->wall_contacts(), result.collide_cars = collide_check->car_contacts();
        result.query_calls = collide_check->query_calls(), result.query_equal = collide_check->query_clean();
    }
    // GT4R_AI_INCIDENTS (with GT4R_AI_OURS): each car's incidents as the drivers count them (the walls and cars met).
    if (field && std::getenv("GT4R_AI_INCIDENTS"))
        for (int i = 0; i < o.cars; ++i) {
            const auto& inc = field->incidents(size_t(i));
            std::printf("  incidents car %d: walls %d cars %d spins %d off %d\n", i, inc.wall_hits, inc.car_hits, inc.spins, inc.off_road);
        }
    if (calls && print)
        for (const auto& [kind, n] : calls->kinds_) std::printf("  decisions of driver kind %d: %llu\n", kind, (unsigned long long)n);
    for (const auto& [name, tl] : tally) {
        result.checks[name] = {tl.n, tl.off};
        if (print) tl.print(name.c_str());
    }
    result.seconds = double(step) / 60.0;
    result.ran = result.error.empty();
    if (print) {
        std::printf("ai: %s drivers, %s, lap %.1f m, %.1f s run\n", ours ? "our" : "the program's", course.c_str(), double(lap_length), result.seconds);
        for (const AiCarRun& r : result.cars) {
            std::printf("  %-28s %-10s", r.car.c_str(), r.finished ? clock(r.total).c_str() : "-");
            for (double l : r.laps) std::printf(" %s", clock(l).c_str());
            std::printf("  top %.0f km/h, %.1f s below 5 km/h\n", double(r.top_speed) * 3.6, r.stuck);
        }
    }
    return result;
}

// (states.cpp: a driver as the program has it)
sim::ai::Field::Probe driver_probe(Ee& ee, const OrigRace& o, int i, float lap) { return probe_of(ee, o, i, lap); }

} // namespace gt4r::diff
