// The player's standing start on Gran Turismo 4 Spec II, held against the program's own runs: the pad's Cross held from rest
// on Tsukuba's main straight (the car as sold, automatic or manual gearbox, ASM and TCS on), its speed and shifts step by step
// as the running program had them (World Circuits' practice, the car braked to a stop where it stood and Cross held;
// docs/formats/spec_ii.md, "The player's car from rest").

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/input/player_controls.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"
#include "sim/exact/tick.h"
#include "test_framework.h"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace gt4r;

namespace {

struct Shift {
    int step = 0, from = 0, to = 0;
    float kmh = 0;
    int held = 0; // the steps the clutch stays in its shift state (3)
};

struct Launch {
    std::vector<float> kmh; // each step's speed from the first with the throttle pedal down
    std::vector<Shift> shifts;
};

// Where the program's car stood: x, y, z in the car record's frame (z up) and the direction it drove off in (radians from +x).
struct Spot {
    float x, y, z, direction;
};

// `car` at rest at `at` on Tsukuba: Cross held from 1 s after the start for `steps` steps; `second`: a manual gearbox put in
// second at rest first (R2).
Launch launch(Disc& disc, const std::string& car, bool automatic, bool second, const Spot& at, int steps) {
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
    Launch out;
    const bool built = road && sim::stock_car(db, program, car, e[0].equipment);
    CHECK(built);
    if (!built) return out;
    e[0].automatic = automatic;
    // (a place in the course's frame, y up; the car faces the place's heading turned half a turn, and its record's heading is
    // the direction it drives off in less a quarter turn)
    constexpr float kPi = 3.14159265f;
    e[0].place = course::Runway::Place{{at.x, at.z, -at.y}, at.direction - kPi / 2 - kPi};
    sim::Session s(db, program, std::make_shared<const course::Runway>(std::move(*road)), e, sim::course_row(db, "tsukuba"));
    int start = -1, gear = 0, in_shift = -1;
    for (int i = 0; start < 0 || i - start < steps; ++i) {
        const double t = s.time();
        gt3r::PadState pad;
        pad.connected = true;
        const auto press = [&](gt3r::PadButton b) { pad.buttons |= gt3r::u16(1u << unsigned(b)), pad.pressure[size_t(b)] = 255; };
        if (second && t >= 0.2 && t < 0.25) press(gt3r::PadButton::R2);
        if (t >= 1) press(gt3r::PadButton::Cross);
        race::PadRecord record;
        input::modern_input({}, pad).frame.to_bytes(record.bytes.data());
        race::CarInput in;
        in.pad = &record;
        s.step_once(std::span<const race::CarInput>(&in, 1));
        const gt3r::sim::exact::Car& c = s.record(0);
        if (start < 0) {
            if (c.throttle_pedal.host() <= 0) {
                gear = c.gear;
                continue;
            }
            start = i;
        }
        const int k = i - start;
        out.kmh.push_back(c.speed.host() * 3.6f);
        if (c.gear != gear) out.shifts.push_back({k, gear, int(c.gear), out.kmh.back(), 0}), gear = c.gear;
        if (c.clutch == 3 && in_shift < 0) in_shift = k;
        if (c.clutch != 3 && in_shift >= 0) {
            if (!out.shifts.empty()) out.shifts.back().held = k - in_shift;
            in_shift = -1;
        }
    }
    return out;
}

// The program's speed `kmh` at step `step`: ours within `pct` percent (and 0.3 km/h).
bool near(const Launch& l, int step, float kmh, float pct) {
    const float ours = step < int(l.kmh.size()) ? l.kmh[size_t(step)] : NAN;
    const bool ok = std::fabs(ours - kmh) <= std::max(0.3f, kmh * pct / 100);
    std::printf("    step %3d: %7.2f km/h, the program's %7.2f%s\n", step, double(ours), double(kmh), ok ? "" : "  <-- off");
    return ok;
}

// The `n`th shift as the program's: from, to, its step and speed, the steps of the clutch's shift state (the program's samples
// are a step or two apart).
bool shift_near(const Launch& l, size_t n, int from, int to, int step, float kmh, int held) {
    if (n >= l.shifts.size()) {
        std::printf("    no shift %d -> %d (the program's at step %d)\n", from, to, step);
        return false;
    }
    const Shift& s = l.shifts[n];
    std::printf("    shift %d -> %d at step %d, %.2f km/h, the clutch's shift state %d steps; the program's %d, %.2f km/h, %d steps\n",
                s.from, s.to, s.step, double(s.kmh), s.held, step, double(kmh), held);
    return s.from == from && s.to == to && std::abs(s.step - step) <= 4 && std::fabs(s.kmh - kmh) <= 1.5f && std::abs(s.held - held) <= 3;
}

} // namespace

TEST(disc_spec_ii_player_launch) {
    Disc* disc = test::spec_ii_disc();
    if (!disc) SKIP("needs Gran Turismo 4 Spec II (GT4R_DISC)");
    // The program's runs, each from its first step with the throttle pedal down (the game's step counter, which the samples
    // read a step or two apart).
    {
        std::printf("  Demio Sport '03 (on the road tires Spec II gives it as sold), automatic\n");
        const Launch l = launch(*disc, "demio_sport_03", true, false, {-47.4987f, -108.9576f, 10.7130f, 2.7188f}, 360);
        CHECK(near(l, 50, 6.79f, 3) && near(l, 100, 16.53f, 2) && near(l, 150, 27.68f, 2) && near(l, 200, 39.01f, 2));
        CHECK(near(l, 300, 49.99f, 2) && near(l, 350, 56.33f, 2));
        CHECK(shift_near(l, 0, 1, 2, 224, 44.29f, 32));
    }
    {
        std::printf("  Corvette C2 '63, automatic\n");
        const Launch l = launch(*disc, "corvette_coupe_63", true, false, {-87.9635f, -91.3239f, 10.6987f, 2.7249f}, 360);
        CHECK(near(l, 50, 10.86f, 3) && near(l, 100, 24.72f, 2) && near(l, 150, 38.64f, 2) && near(l, 200, 52.97f, 2));
        CHECK(near(l, 250, 66.62f, 2) && near(l, 300, 79.22f, 2) && near(l, 350, 88.79f, 2)); // (braked before its first shift)
    }
    {
        std::printf("  Impreza WRX STi '02 (four-wheel drive), automatic\n");
        const Launch l = launch(*disc, "impreza_wrx_sti_02", true, false, {-69.0515f, -99.9108f, 10.7096f, 2.7298f}, 420);
        CHECK(near(l, 50, 13.87f, 4) && near(l, 100, 40.58f, 4) && near(l, 150, 64.76f, 2) && near(l, 200, 74.75f, 2));
        CHECK(near(l, 300, 100.02f, 2) && near(l, 400, 116.69f, 2));
        CHECK(shift_near(l, 0, 1, 2, 146, 64.31f, 22) && shift_near(l, 1, 2, 3, 306, 101.40f, 16));
    }
    {
        std::printf("  Impreza WRX STi '02, manual, from rest in second\n");
        const Launch l = launch(*disc, "impreza_wrx_sti_02", false, true, {-68.7078f, -100.0584f, 10.7100f, 2.7265f}, 420);
        CHECK(near(l, 50, 7.70f, 4) && near(l, 100, 14.00f, 2) && near(l, 150, 21.92f, 2) && near(l, 200, 35.09f, 2));
        CHECK(near(l, 300, 74.28f, 2) && near(l, 400, 99.38f, 2) && l.shifts.empty());
    }
    {
        std::printf("  787B '91, automatic\n");
        const Launch l = launch(*disc, "_787b_91", true, false, {-71.5922f, -98.6830f, 10.6506f, 2.7321f}, 330);
        CHECK(near(l, 40, 21.06f, 4) && near(l, 80, 50.23f, 2) && near(l, 120, 79.36f, 2) && near(l, 200, 129.14f, 2));
        CHECK(near(l, 280, 171.13f, 2) && near(l, 320, 191.26f, 2));
        CHECK(shift_near(l, 0, 1, 2, 122, 80.94f, 16) && shift_near(l, 1, 2, 3, 202, 130.66f, 12) && shift_near(l, 2, 3, 4, 316, 190.88f, 10));
    }
}
