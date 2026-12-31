// The tire wear: the program's routines against ours at every call, the events' wear rules, and the wear of a long race on
// our session.

#include "test_framework.h"

#include "diff.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/rules_wear.h"
#include "gt4r/sim/session.h"

#include <cmath>
#include <cstdlib>
#include <cstring>

using namespace gt4r;

namespace {

// The wear rules a race of the event runs with (0x35E108's bytes, then 0x367C90).
sim::rules::WearRules event_rules(const db::RaceEvent& e, const sim::Program& program) {
    u8 block[0x80] = {};
    sim::rules::event_wear_bytes(e.bytes.data(), block);
    const auto b = sim::rules::wear_rules_block(block, true, program);
    return sim::rules::wear_rules(b.data());
}

} // namespace

TEST(sim_program_wear_equal) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // The tread wear's curve in the rule block (its switch on) and both wears' made-up rules with spread wears, so the
    // sliding measures, the tire wear and the wear's grip run every branch.
    ::setenv("GT4R_STEP_TREAD", "1", 1);
    ::setenv("GT4R_STEP_WEAR", "7", 1);
    for (const auto& [car, course] : {std::pair{"nsx_r_02", "tsukuba"}, std::pair{"r34_gtr_v2_nur_02", "tsukuba"}, std::pair{"focus_wrc_99", "grandcanyon"}}) {
        const diff::StepResult r = diff::run_step(*disc, false, course, car, 900);
        if (!r.ran) std::printf("  %s: %s\n", car, r.error.c_str());
        CHECK(r.ran);
        for (const diff::StepTap& t : r.taps) {
            if (t.name != "sliding measures" && t.name != "tire wear" && t.name != "wear grip" && t.name != "sliding measures' tables (ours)") continue;
            if (t.equal != t.calls) std::printf("  %s, %s: %zu of %zu calls equal\n", car, t.name.c_str(), t.equal, t.calls);
            CHECK(t.calls > 0 && t.equal == t.calls);
        }
    }
    ::unsetenv("GT4R_STEP_TREAD");
    ::unsetenv("GT4R_STEP_WEAR");
}

TEST(sim_disc_event_wear_rules) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb = sim::ai::open_specdb(*disc);
    const db::RaceEvents ev(sdb, test::reader(*disc));
    // The original's Family Cup at Tsukuba and Tuning Car Grand Prix race 1 (its saved states' conductor + 4): new tires at
    // -10,000 losing 5 % of their grip, full grip from 0 to 40,000, then down 5 % to 50,000 and to 40 % at 80,000; new tires
    // wanted under 88 %; the sliding measure at most 1, a driven or braked wheel's slip doubling it.
    for (const char* label : {"family", "pr_tuning_0500"}) {
        const std::optional<db::RaceEvent> e = ev.event(label);
        CHECK(e.has_value());
        if (!e) continue;
        const sim::rules::WearRules k = event_rules(*e, program);
        CHECK(k.tread_on == 1 && k.second_on == 0);
        CHECK(k.tread_neg.host() == -10000.0f && std::fabs(k.tread_neg_loss.host() - 0.05f) < 1e-6f);
        CHECK(k.tread_knee1.host() == 40000.0f && k.tread_loss1.host() == 0.0f);
        CHECK(k.tread_knee2.host() == 50000.0f && std::fabs(k.tread_loss2.host() - 0.05f) < 1e-6f);
        CHECK(k.tread_max.host() == 80000.0f && std::fabs(k.tread_max_loss.host() - 0.4f) < 1e-6f);
        CHECK(std::fabs(k.tread_pit.host() - 0.88f) < 1e-6f && k.tread_cap.host() == 1.0f && k.tread_skid.host() == 1.0f);
    }
    // Practice and free runs have none.
    for (const char* label : {"practice", "freerun"}) {
        const std::optional<db::RaceEvent> e = ev.event(label);
        if (e) CHECK(event_rules(*e, program).tread_on == 0);
    }
}

TEST(sim_disc_long_race_wear) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb = sim::ai::open_specdb(*disc);
    const db::RaceEvents ev(sdb, test::reader(*disc));
    const std::optional<db::RaceEvent> e = ev.event("pr_tuning_0500");
    CHECK(e.has_value());
    if (!e) return;
    u8 block[0x80] = {};
    sim::rules::event_wear_bytes(e->bytes.data(), block);
    sim::ai::FieldCar car;
    car.name = "r34_gtr_v2_nur_02";
    CHECK(sim::stock_car(sdb, program, car.name, car.entry.equipment));
    car.entry.fuel = true; // (the event's rule block +0x4C)
    // Tuning Car Grand Prix race 1 (Apricot Hill Reverse, 3 laps) for the R34 alone, our session with the computer driver.
    bool set = false;
    std::array<float, 4> start{}, end{};
    float grip_start = 0, grip_end = 0, fuel_start = 0, fuel_end = 0;
    const sim::ai::FieldRun run = sim::ai::run_field(
        *disc, "r_apricot", std::vector<sim::ai::FieldCar>{car}, 3, {}, 0,
        [&](const sim::Session& s, const sim::ai::Field&) {
            for (int w = 0; w < 4; ++w) end[size_t(w)] = s.tread(0, w);
            grip_end = s.wear_grip(0, 0);
            fuel_end = s.fuel(0);
        },
        [&](sim::Session& s, sim::ai::Field&) {
            if (set) return;
            s.set_wear_rules(block, !s.loose(), program);
            for (int w = 0; w < 4; ++w) start[size_t(w)] = s.tread(0, w);
            grip_start = s.wear_grip(0, 0);
            fuel_start = s.fuel(0);
            set = true;
        });
    CHECK(set && !run.cars.empty() && run.cars[0].finished);
    std::printf("  R34 at Apricot Hill Reverse, 3 laps (%.1f s): tread %.0f %.0f %.0f %.0f from %.0f; grip %.4f from %.4f\n", run.seconds,
                double(end[0]), double(end[1]), double(end[2]), double(end[3]), double(start[0]), double(grip_end), double(grip_start));
    // New tires at the rules' least, their grip 95 %; the original's R34 in this race (B-spec, Push) ended its third lap
    // with the treads at 6,231 / 3,886 / 6,184 / 3,621 (the left tires wearing more): each of ours within 20 % of the wear,
    // and the grip back to 1 (scrubbed in). (Ours, with the fuel counted: 6,190 / 3,637 / 5,859 / 3,238.)
    const float original[4] = {6231.0f, 3886.0f, 6184.0f, 3621.0f};
    for (int w = 0; w < 4; ++w) {
        CHECK(start[size_t(w)] == -10000.0f);
        const float worn = end[size_t(w)] - start[size_t(w)], want = original[w] + 10000.0f;
        CHECK(std::fabs(worn - want) < want * 0.2f);
    }
    CHECK(end[0] > end[1] && end[2] > end[3]);
    CHECK(std::fabs(grip_start - 0.95f) < 1e-4f && grip_end > 0.999f);
    // The fuel: the original's tank at the green 79.95 liters, at the finish 73.60 (6.35 burnt).
    std::printf("  fuel %.2f -> %.2f liters\n", double(fuel_start), double(fuel_end));
    CHECK(std::fabs(fuel_start - 79.95f) < 0.1f);
    CHECK(std::fabs((fuel_start - fuel_end) - 6.35f) < 6.35f * 0.2f);
}

TEST(sim_program_motors_equal) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Layout 7's motors (the Acura DN-X, the one car of four wheel drive system 5) and every other routine of its step equal to
    // the program's at every call of the test drive.
    const diff::StepResult r = diff::run_step(*disc, false, "tsukuba", "acura_dnx_02", 1200);
    if (!r.ran) std::printf("  %s\n", r.error.c_str());
    CHECK(r.ran);
    int motors = 0;
    for (const diff::StepTap& t : r.taps) {
        if (t.equal != t.calls) std::printf("  acura_dnx_02, %s: %zu of %zu calls equal\n", t.name.c_str(), t.equal, t.calls);
        CHECK(t.equal == t.calls);
        if (t.name.rfind("motors:", 0) == 0) {
            CHECK(t.calls > 0);
            ++motors;
        }
    }
    CHECK(motors == 7);
}

TEST(disc_forced_wear_curve_and_scale) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    db::SpecDb sdb = sim::ai::open_specdb(*disc);
    const db::RaceEvents ev(sdb, test::reader(*disc));
    const std::optional<db::RaceEvent> e = ev.event("s_sunday_b_0001");
    CHECK(e.has_value());
    if (!e) return;
    CHECK(!race::has_wear_curve(e->bytes));
    db::RaceEvent forced = *e;
    race::force_wear_curve(forced.bytes);
    CHECK(race::has_wear_curve(forced.bytes));
    const sim::rules::WearRules base = event_rules(forced, program);
    CHECK(base.tread_on == 1 && base.tread_max.host() == 80000.0f);
    sim::rules::WearRules scaled = base;
    sim::rules::scale_wear_thresholds(scaled, 2.0f);
    CHECK(scaled.tread_max.host() == 40000.0f && scaled.tread_knee2.host() == 25000.0f);
    CHECK(scaled.tread_knee1.host() == 20000.0f && scaled.tread_neg.host() == -5000.0f);
    CHECK(scaled.tread_max_loss.host() == base.tread_max_loss.host() && scaled.tread_pit.host() == base.tread_pit.host());
}
