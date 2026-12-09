// A best lap's ghost (app/screen_race.cpp step_ghost): the car's copy alone on the course (sim::Session::solo), stepped by
// the lap's pad records and given what the race gave the car (sim::Session::Given), or planned for by a driver of its own
// (a lap from a file), follows the car that drove them.

#include "net_machines.h"

#include "gt4r/sim/ai/demo_driver.h"
#include "gt4r/sim/record_image.h"

#include <cmath>
#include <cstdio>

using namespace gt4r;
using namespace gt4r::test::net;

namespace {

struct Follow {
    int first_off = -1;   // the first record the copy's position differs from the car's (-1: never)
    double worst_m = 0;   // the widest gap between them
    int steps = 0;
};

// The car driven `lead` steps and copied as it stands (the lap's seed), then `n` steps more (the lap: its frames, what it
// was given and its positions kept). Then the seed's copy is stepped by the lap's frames while the car drives on elsewhere
// on the course, one step of each in turn as the race takes them (RaceWorld::step, then step_ghost). `planned`: the car's
// session stepped as a race steps it, with the player's car's planning driver (Field::set_shadow), which plans its line
// (the active steering's heading and mode). `give`: the copy given what the car was given each step; `plan`: the copy with
// a planning driver of its own (a lap from a file, which keeps no record of what the car was given).
Follow follow(World& w, const std::string& car, int lead, int n, bool planned, bool give, bool plan = false) {
    std::vector<sim::Entry> e = w.entries(std::vector<std::string>{car});
    std::unique_ptr<sim::Session> a = w.session(e);
    std::unique_ptr<sim::ai::Field> field;
    if (planned) {
        const std::vector<size_t> computer{0};
        field = sim::ai::Field::open(*w.disc, w.course, *a, computer);
        field->set_shadow(0);
    }
    sim::LineDriver line(*a, 0);
    for (int k = 0; k < 30; ++k) {
        std::vector<race::CarInput> none(1);
        if (field) field->step(*a, none, -1, u32(30 - k));
        else a->hold_once({});
    }
    std::unique_ptr<sim::Session> seed;
    std::vector<race::PadRecord> frames;
    std::vector<sim::Session::Given> given;
    std::vector<race::CarState> path;
    race::PadRecord now;
    auto drive = [&](int k) {
        race::CarInput in = line.drive(1.0f, true);
        in.steer = std::clamp(in.steer + 0.15f * std::sin(float(k) * 0.05f), -1.0f, 1.0f);
        if (std::fabs(in.steer) < 0.1f) in.steer = 0; // (the stick at its center: the active steering helps)
        now = pad_of(in);
        race::CarInput p;
        p.pad = &now;
        sim::Session::Given g = a->given(0); // (the flags the step reads)
        if (field) field->step(*a, {&p, 1}, -1, 0);
        else a->step_once({&p, 1});
        const sim::Session::Given after = a->given(0);
        g.line_heading = after.line_heading, g.line_mode = after.line_mode; // (the line planned in the step)
        return g;
    };
    for (int k = 0; k < lead + n; ++k) {
        if (k == lead) seed = a->solo(0);
        const sim::Session::Given g = drive(k);
        if (seed) frames.push_back(now), given.push_back(g), path.push_back(a->cars()[0]);
    }
    std::unique_ptr<sim::Session> ghost = seed->solo(0);
    std::unique_ptr<sim::ai::Field> own;
    if (plan) {
        const std::vector<size_t> computer{0};
        own = sim::ai::Field::open(*w.disc, w.course, *ghost, computer);
        own->set_shadow(0);
    }
    Follow f;
    for (int k = 0; k < n; ++k) {
        drive(lead + n + k);
        if (give) ghost->give(0, given[size_t(k)]);
        race::CarInput g = sim::ai::pad_input(replay::PadRecord{frames[size_t(k)].bytes});
        g.pad = &frames[size_t(k)];
        if (own) own->step(*ghost, {&g, 1}, -1, 0);
        else ghost->step_once({&g, 1});
        const race::CarState &ca = path[size_t(k)], &cg = ghost->cars()[0];
        const double d = std::hypot(double(ca.position.x - cg.position.x), double(ca.position.z - cg.position.z));
        if (f.first_off < 0 && (ca.position.x != cg.position.x || ca.position.z != cg.position.z)) f.first_off = f.steps;
        f.worst_m = std::max(f.worst_m, d);
        ++f.steps;
    }
    return f;
}

} // namespace

TEST(ghost_follows_its_lap) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    for (const char* course : {"tsukuba", "laguna", "grandvalley_east"}) {
        World w(*disc, course);
        if (!w.road) continue;
        // Alone, as the copy is: nothing to give it.
        const Follow alone = follow(w, "rx7_r_br_01", 300, 1800, false, false);
        // In a race's step, given what the car was given.
        const Follow race = follow(w, "rx7_r_br_01", 300, 1800, true, true);
        // And not given it: the active steering aims along a line planned at the copy's moment, not the lap's.
        const Follow bare = follow(w, "rx7_r_br_01", 300, 1800, true, false);
        const Follow own = follow(w, "rx7_r_br_01", 300, 1800, true, false, true);
        std::printf("  %s: its own planner first apart at %d (%.3f m at the widest)\n", course, own.first_off, own.worst_m);
        std::printf("  %s: alone first apart at %d, given %d, not given %d (%.2f m apart at the widest)\n", course, alone.first_off, race.first_off,
                    bare.first_off, bare.worst_m);
        CHECK(alone.first_off < 0);
        CHECK(race.first_off < 0);
        CHECK(bare.first_off >= 0);
        CHECK(own.first_off < 0);
    }
}

// A lap kept as a best lap replay keeps it (the car's record of 0x10A0 bytes with its driver's plan in it, 0x35AB08) and played
// in a race of its own (RaceWorld::resume): the driver there has planned from the start's place before the record is loaded.
// The car follows its lap in every bit from any place on the course.
TEST(best_lap_replay_follows_its_lap) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    for (const char* course : {"tsukuba", "laguna", "deepforest"}) {
        World w(*disc, course);
        if (!w.road) continue;
        const std::vector<sim::Entry> e = w.entries(std::vector<std::string>{"rx7_r_br_01"});
        const std::vector<size_t> computer{0};
        auto race = [&](std::unique_ptr<sim::ai::Field>& field) {
            std::unique_ptr<sim::Session> s = w.session(e);
            field = sim::ai::Field::open(*disc, course, *s, computer);
            field->set_shadow(0);
            return s;
        };
        for (const int lead : {300, 900, 1500}) {
            const int n = 1200;
            std::unique_ptr<sim::ai::Field> field, played;
            std::unique_ptr<sim::Session> a = race(field), b = race(played);
            sim::LineDriver line(*a, 0);
            Bytes record(0x10A0, 0);
            std::vector<race::PadRecord> frames;
            std::vector<race::CarState> path;
            for (int k = 0; k < lead + n; ++k) {
                if (k == lead) {
                    sim::Record r;
                    r.car = a->record(0), r.x = a->gt4_record(0), r.layout = a->wheel_layout(0);
                    sim::store_car_record(r, record);
                    field->store_plan(0, record);
                }
                race::CarInput in = line.drive(1.0f, true);
                if (std::fabs(in.steer) < 0.1f) in.steer = 0; // (the stick at its center: the active steering helps)
                const race::PadRecord now = pad_of(in);
                race::CarInput p;
                p.pad = &now;
                field->step(*a, {&p, 1}, -1, 0);
                if (k >= lead) frames.push_back(now), path.push_back(a->cars()[0]);
            }
            sim::Record r;
            r.car = b->record(0), r.x = b->gt4_record(0), r.layout = b->wheel_layout(0);
            sim::load_car_record(r, record);
            b->load_moment(0, r.car, r.x);
            played->load_plan(0, record);
            Bytes again = record;
            played->store_plan(0, again);
            CHECK(again == record);
            int first = -1;
            double worst = 0;
            for (int k = 0; k < n; ++k) {
                race::CarInput p;
                p.pad = &frames[size_t(k)];
                played->step(*b, {&p, 1}, -1, 0);
                const race::CarState &ca = path[size_t(k)], &cb = b->cars()[0];
                if (first < 0 && (ca.position.x != cb.position.x || ca.position.z != cb.position.z)) first = k;
                worst = std::max(worst, std::hypot(double(ca.position.x - cb.position.x), double(ca.position.z - cb.position.z)));
            }
            std::printf("  %s from step %d: first apart at %d (%.3f m at the widest)\n", course, lead, first, worst);
            CHECK(first < 0);
        }
    }
}

TEST(ghost_held_on_its_moving_start) {
    // A license test's lap opens as the hold ends, its car still held to its moving start's pace (F +0x467 = 1) until it takes
    // the line (RaceWorld::release_start): its driver's outputs drive it, whatever its controller gives. The lap's copy, taken
    // while it is held, follows only when it takes the inputs the car took while held and is let go after the same record.
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    World w(*disc, "tsukuba");
    if (!w.road) SKIP("no course");
    const int n = 900, release_at = 90;
    std::vector<sim::Entry> e = w.entries(std::vector<std::string>{"rx7_r_br_01"});
    e[0].start_speed = 80 / 3.6f, e[0].start_distance = -60;
    std::unique_ptr<sim::Session> a = w.session(e);
    const std::vector<size_t> computer{0};
    std::unique_ptr<sim::ai::Field> field = sim::ai::Field::open(*w.disc, w.course, *a, computer);
    field->set_shadow(0);
    for (int k = 0; k < 30; ++k) { // (the race's hold)
        std::vector<race::CarInput> none(1);
        field->step(*a, none, -1, u32(30 - k));
    }
    CHECK(a->cars()[0].rolling);
    std::unique_ptr<sim::Session> seed = a->solo(0);
    sim::LineDriver line(*a, 0);
    std::vector<race::PadRecord> frames(static_cast<size_t>(n));
    std::vector<sim::Session::Given> given;
    std::vector<race::CarInput> held; // (the inputs the car took while held: its driver's)
    std::vector<race::CarState> path;
    for (int k = 0; k < n; ++k) {
        frames[size_t(k)] = pad_of(line.drive(1.0f, true));
        race::CarInput p;
        p.pad = &frames[size_t(k)];
        sim::Session::Given g = a->given(0);
        field->step(*a, {&p, 1}, -1, 0);
        const sim::Session::Given after = a->given(0);
        g.line_heading = after.line_heading, g.line_mode = after.line_mode;
        if (k <= release_at) held.push_back(p);
        if (k == release_at && field->release_rolling(0)) a->release_start(0);
        given.push_back(g), path.push_back(a->cars()[0]);
    }
    CHECK(!a->cars()[0].rolling);
    auto replay = [&](bool take_held, bool let_go) {
        std::unique_ptr<sim::Session> ghost = seed->solo(0);
        double worst = 0;
        for (int k = 0; k < n; ++k) {
            ghost->give(0, given[size_t(k)]);
            race::CarInput g = take_held && size_t(k) < held.size() ? held[size_t(k)] : sim::ai::pad_input(replay::PadRecord{frames[size_t(k)].bytes});
            g.pad = &frames[size_t(k)];
            ghost->step_once({&g, 1});
            if (let_go && k == release_at && ghost->cars()[0].rolling) ghost->release_start(0);
            const race::CarState &ca = path[size_t(k)], &cg = ghost->cars()[0];
            worst = std::max(worst, std::hypot(double(ca.position.x - cg.position.x), double(ca.position.z - cg.position.z)));
        }
        return worst;
    };
    const double both = replay(true, true), not_let_go = replay(true, false), pads = replay(false, true);
    std::printf("  held inputs and let go %.4f m apart at the widest; never let go %.2f m; its controller's frames while held %.2f m\n", both, not_let_go, pads);
    CHECK(both == 0);
    CHECK(not_let_go > 5);
    CHECK(pads > 5);
}
