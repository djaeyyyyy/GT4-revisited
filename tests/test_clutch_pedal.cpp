// Ours: the driver's clutch pedal under Gran Turismo 4's rules (rules::pedal_clutch), which works as GT3 Revisited's does
// (engine/gt3r/tests/test_clutch_pedal.cpp): the request, the clutch's states and torque, and a drive on the user's own disc.
// Without the pedal, and on a driveline whose clutch it does not work, the clutch is the game's. A recording keeps the pedal (the
// frame's +0x1F written and read again through a saved demonstration).

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/formats/replay/demonstration.h"
#include "gt4r/input/player_controls.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/rules_drive.h"
#include "gt4r/sim/rules_input.h"
#include "gt4r/sim/session.h"
#include "sim/exact/tick.h"
#include "test_framework.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace gt4r;
namespace rules = gt4r::sim::rules;
namespace ex = gt3r::sim::exact;
using gt3r::ee::F;

namespace {

// A car in the manual gearbox under the pedal, its engine at `rpm` (idle 800), 300 N m at full throttle.
struct Rig {
    ex::Car c{};
    rules::DriveExtra x{};
    rules::WheelLayout l{};
    Rig(gt3r::s16 rpm, float engage, u8 state) {
        c.pedal_style = 1, c.control = 0, c.driver_kind = 0;
        x.e.idle = 800, x.e.rev_limit = 8000, x.d.launch_rpm = 1300, x.d.gears = 5;
        c.rpm = rpm, c.torque_wot = F(300.0f), c.torque_friction = F(20.0f), c.gear = 1, c.clutch = state;
        pedal(engage);
    }
    void pedal(float engage) { c.pedal.on = 1, c.pedal.engage = c.clutch_req = F(engage); }
    u8 step() { return rules::brakes_and_clutch(c, x, l), c.clutch; }
};

rules::PadFrame clutch_frame(u8 pressed) {
    rules::PadFrame f;
    f.flags = rules::kPadClutch;
    f.clutch = pressed;
    return f;
}

ex::Car manual_car() {
    ex::Car c{};
    c.pedal_style = 1; // (the player's car: control 0, driver kind 0)
    return c;
}

// The clutch state after the pedal's request (`pressed` 0 .. 255) on a driveline of `d`, the clutch locked before.
u8 clutch_after(u8 pressed, const rules::DrivelineBlock& d) {
    ex::Car c = manual_car();
    c.clutch = 1;
    rules::pad_clutch(c, clutch_frame(pressed), 1, rules::clutch_pedal_works(d));
    rules::DriveExtra x;
    x.d = d;
    rules::brakes_and_clutch(c, x, rules::WheelLayout{});
    return c.clutch;
}

Disc* full_disc() {
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) return d;
    return nullptr;
}

struct DriveLog {
    int grabs = 0, flips = 0; // the clutch biting again as the pedal comes up; letting go with it all the way out
    float worst_jolt = 0, kmh = 0;
};

// A standing start and a shift to second, the pedal let out over `release` seconds (without one: the game's clutch).
DriveLog drive(Disc& disc, const std::string& car, float release, float gas, bool log) {
    gt3r::Volume* vol = &disc.volume();
    db::SpecDb db(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const Bytes data = vol->read(*vol->find("crs/tsukuba"));
    std::optional<course::Runway> road = course::course_road(course::CourseFile::parse(data), data);
    const sim::Program program = sim::Program::load(disc);
    std::vector<sim::Entry> e(1);
    DriveLog out;
    const bool built = road && sim::stock_car(db, program, car, e[0].equipment);
    CHECK(built);
    if (!built) return out;
    e[0].automatic = false;
    sim::Session s(db, program, std::make_shared<const course::Runway>(std::move(*road)), e, sim::course_row(db, "tsukuba"));
    float v0 = 0, a0 = 0;
    int was = -1;
    for (int i = 0; i < 60 * 12; ++i) {
        const float t = float(s.time());
        float pedal = 1, throttle = t < 0 ? 0 : gas;
        if (t >= 1) pedal = std::max(0.0f, 1 - (t - 1) / release);
        if (t >= 5 && t < 5.1f) pedal = 1, throttle = 0;
        else if (t >= 5.1f) pedal = std::max(0.0f, 1 - (t - 5.1f) / 0.4f);
        gt3r::PadState pad;
        pad.connected = pad.has_clutch = true;
        pad.clutch = u8(std::lround(pedal * 255));
        const auto press = [&](gt3r::PadButton b, float p) {
            if (p > 0) pad.buttons |= gt3r::u16(1u << unsigned(b)), pad.pressure[size_t(b)] = u8(std::lround(p * 255));
        };
        press(gt3r::PadButton::Cross, throttle);
        press(gt3r::PadButton::R2, t >= 5.04f && t < 5.08f ? 1.0f : 0.0f);
        race::PadRecord record;
        input::modern_input({}, pad).frame.to_bytes(record.bytes.data());
        race::CarInput in;
        in.pad = &record;
        s.step_once(std::span<const race::CarInput>(&in, 1));
        const ex::Car& c = s.record(0);
        const float v = c.speed.host(), a = (v - v0) * 60;
        if (t > 1 && t < 9) {
            if (was == 1 && c.clutch != 1 && pedal == 0) ++out.flips;
            if (was == 0 && c.clutch == 2 && pedal < 1) ++out.grabs;
            if (t > 1.05f) out.worst_jolt = std::max(out.worst_jolt, std::fabs(a - a0));
        }
        if (log && t >= 0 && t < 9)
            std::printf("    %5.2f pedal %.2f thr %.2f gear %d clutch %d rpm %5d %6.1f km/h a %6.2f tc %7.1f\n", double(t), double(pedal),
                        double(throttle), int(c.gear), int(c.clutch), int(c.rpm), double(v * 3.6f), double(a), double(c.clutch_torque.host()));
        was = c.clutch, v0 = v, a0 = a, out.kmh = v * 3.6f;
    }
    CHECK(s.record(0).gear == 2);
    return out;
}

} // namespace

TEST(clutch_pedal_is_the_request) {
    ex::Car c{};
    c.rpm = 3000, c.p.e.idle = 800, c.clutch = 1;
    rules::PadFrame f;
    f.flags = rules::kPadClutch;
    const auto ask = [&](u8 pedal, u8 style) { return f.clutch = pedal, rules::pad_clutch(c, f, style, true), c.clutch_req.host(); };
    CHECK(ask(0, 1) == 1.0f && c.pedal.on == 1);
    CHECK(ask(255, 1) == 0.0f);
    CHECK(std::fabs(ask(128, 1) - 0.5f) < 0.01f);
    // All the way out it stays the pedal's, below idle and under the brake at a standstill, where the game's clutch opens.
    c.rpm = 799;
    CHECK(ask(0, 1) == 1.0f);
    c.clutch = 0, c.brake_pedal = F(1.0f);
    CHECK(ask(0, 1) == 1.0f);
    // The automatic gearbox, and a frame without the pedal: the game's. The race's holds win.
    CHECK(ask(0, 0) == 0.0f && c.pedal.on == 0);
    f.flags = 0;
    CHECK(ask(0, 1) == 0.0f && c.pedal.on == 0);
    f.flags = rules::kPadClutch, c.race_hold = 1;
    CHECK(ask(0, 1) == 0.0f);
}

TEST(clutch_pedal_states_as_gt3) {
    // Standing below the launch speed: the game's clutch stays open, the pedal's slips as it comes up.
    Rig game(1000, 1.0f, 0);
    game.c.pedal.on = 0;
    CHECK(game.step() == 0);
    CHECK(Rig(1000, 0.3f, 0).step() == 2);
    for (u8 s : {u8(1), u8(2), u8(3)}) CHECK(Rig(3000, 0.0f, s).step() == 0); // pressed home: open, from any state
    CHECK(Rig(3000, 0.7f, 3).step() == 3);                                   // a shift runs on until the speeds meet
    // Locked at full throttle: the pedal out holds it, half way it slips; off the throttle half way holds.
    Rig r(4000, 1.0f, 1);
    r.c.throttle = F(1.0f);
    CHECK(r.step() == 1);
    r.pedal(0.5f);
    CHECK(r.step() == 2);
    r.c.clutch = 1, r.c.throttle = F();
    CHECK(r.step() == 1);
    r.c.rpm = 790;
    CHECK(r.step() == 2); // below idle it slips rather than opening
    // Not for a stepless or one-speed box, the automatic gearbox nor a computer's car.
    CHECK(rules::pedal_clutch(r.c, r.x.d));
    for (u8 kind : {u8(1), u8(2), u8(3), u8(4)}) {
        r.x.d.kind = kind;
        CHECK(!rules::pedal_clutch(r.c, r.x.d));
    }
    r.x.d.kind = 0, r.c.driver_kind = 1;
    CHECK(!rules::pedal_clutch(r.c, r.x.d));
    r.c.driver_kind = 0, r.c.pedal_style = 0;
    CHECK(!rules::pedal_clutch(r.c, r.x.d));
}

// Its torque is GT3 Revisited's, number for number.
TEST(clutch_pedal_torque_as_gt3) {
    Rig r(1800, 1.0f, 2);
    r.x.d.inv_engine_inertia = r.c.p.d.inv_engine_inertia = F(5.0f);
    r.c.p.e.idle = 800;
    const float idle = 800 * 6.2831853f / 60;
    for (float engage : {1.0f, 0.5f, 0.1f})
        for (float engine : {0.0f, 1.0f, 60.0f, 300.0f})
            for (float wheel : {-idle, -20.0f, 0.0f, 50.0f, 298.0f})
                for (float te : {-20.0f, 100.0f, 300.0f}) {
                    r.pedal(engage);
                    r.c.clutch_engine = r.c.omega = F(idle + engine), r.c.clutch_wheel = F(idle + wheel);
                    CHECK(std::fabs(rules::pedal_clutch_torque(r.c, r.x, F(te)).host() - ex::pedal_clutch_torque(r.c, F(te)).host()) < 0.01f);
                }
}

TEST(clutch_pedal_drive) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const bool log = std::getenv("GT4R_CLUTCH_LOG") != nullptr;
    for (const char* car : {"nsx_r_02", "r34_gtr_v2_nur_02"})
        for (float release : {0.3f, 1.0f, 2.0f}) {
            if (log) std::printf("  %s, the pedal out over %.1f s\n", car, double(release));
            const DriveLog d = drive(*disc, car, release, 0.4f, log);
            std::printf("  %s release %.1f s: %d grabs, %d flips, worst jolt %.1f m/s^2, %.0f km/h at the end\n", car, double(release),
                        d.grabs, d.flips, double(d.worst_jolt), double(d.kmh));
            CHECK(d.grabs <= 2 && d.flips == 0); // (the launch's and the shift's)
            CHECK(d.worst_jolt < 4.0f && d.kmh > 40.0f);
        }
}

TEST(clutch_pedal_request) {
    ex::Car c = manual_car();
    rules::pad_clutch(c, clutch_frame(255), 1, true);
    CHECK(c.pedal.on == 1 && c.pedal.engage == F() && c.clutch_req == F());
    c = manual_car();
    rules::pad_clutch(c, clutch_frame(0), 1, true);
    CHECK(c.pedal.on == 1 && c.pedal.engage == F(1.0f));
    // Not the driveline's clutch, or another pedal style: the pedal is not taken.
    c = manual_car();
    rules::pad_clutch(c, clutch_frame(255), 1, false);
    CHECK(c.pedal.on == 0);
    c = manual_car();
    rules::pad_clutch(c, clutch_frame(255), 0, true);
    CHECK(c.pedal.on == 0);
}

TEST(clutch_pedal_states) {
    const rules::DrivelineBlock manual;
    CHECK(rules::clutch_pedal_works(manual));
    CHECK(clutch_after(255, manual) == 0); // pressed home: open
    CHECK(clutch_after(0, manual) == 1);   // let out: as without the pedal (locked stays locked)
    // A stepless box, layout 7's motors and an electric car keep their own clutch.
    rules::DrivelineBlock stepless, motors, electric;
    stepless.kind = 1, motors.layout = 7, electric.x13 = 4;
    for (const rules::DrivelineBlock& d : {stepless, motors, electric}) {
        CHECK(!rules::clutch_pedal_works(d));
        CHECK(clutch_after(255, d) == 1);
    }
}

TEST(clutch_pedal_frame_bytes) {
    rules::PadFrame f = clutch_frame(0xA5);
    f.count = 6, f.buttons[4] = 3; // (a B-spec command's mail beside it)
    u8 b[32] = {};
    f.to_bytes(b);
    CHECK(b[3] == 16 && b[0x1F] == 0xA5 && b[0x14] == 3);
    const rules::PadFrame g = rules::PadFrame::from_bytes(b);
    CHECK(g.clutch == 0xA5 && (g.flags & rules::kPadClutch) && g.buttons[4] == 3);
    // Without the pedal the count is the mail's.
    rules::PadFrame h;
    h.count = 4;
    h.to_bytes(b);
    CHECK(b[3] == 4);
}

TEST(clutch_pedal_kept_in_a_saved_demonstration) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    std::optional<replay::Demonstration> d;
    for (const std::string& n : disc->volume().list_dir("replay/license")) {
        if (const gt3r::Volume::Entry* e = disc->volume().find("replay/license/" + n)) d = replay::Demonstration::parse(disc->volume().read(*e), program);
        if (d && !d->streams.empty()) break;
    }
    CHECK(d && !d->streams.empty());
    if (!d || d->streams.empty()) return;
    // Three frames: the pedal let out, pressed part way, pressed home.
    std::vector<replay::PadRecord> frames(3);
    const u8 pressed[3] = {0, 0x80, 0xFF};
    for (size_t k = 0; k < frames.size(); ++k) {
        rules::PadFrame f = clutch_frame(pressed[k]);
        f.flags |= 2, f.throttle = 4096;
        f.to_bytes(frames[k].bytes.data());
    }
    replay::ControlStream& s = d->streams[0];
    s.frames = frames, s.last = frames.back();
    const Bytes file = d->encode(program);
    const auto e = replay::Demonstration::parse(file, program);
    CHECK(e && !e->streams.empty() && e->streams[0].frames.size() == 3);
    if (!e || e->streams.empty() || e->streams[0].frames.size() != 3) return;
    for (size_t k = 0; k < 3; ++k) {
        const rules::PadFrame f = rules::PadFrame::from_bytes(e->streams[0].frames[k].bytes.data());
        CHECK((f.flags & rules::kPadClutch) && f.clutch == pressed[k] && f.throttle == 4096);
    }
}
