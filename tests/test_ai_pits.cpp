// The pit stops (sim/ai/pit_flow.h, pit_stops.h): the program's pit pass and stop timing against ours at every call in
// the program's own race (gt4r_diff, a car sent in by its pit request), and a stop on our session.

#include "test_framework.h"

#include "diff.h"
#include "gt4r/sim/ai/pit_stops.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/ground.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"

#include <cmath>
#include <cstdio>
#include <cstdlib>

using namespace gt4r;

TEST(ai_pits_pure) {
    // The service of a computer's car: tires (and fuel when counted); a stop's last steps.
    sim::ai::PitCar c;
    sim::ai::ServiceInputs s;
    s.pits_on = true, s.control = 2;
    CHECK(sim::ai::service_of(c, s) == 0xC0);
    s.fuel_on = true;
    CHECK(sim::ai::service_of(c, s) == 0x1C0);
    c.hold = 61, c.service = 0xC0;
    std::vector<gt3r::s8> axle{1, 1, -1, -1};
    sim::ai::HoldEvents e = sim::ai::pit_hold_step(c, axle);
    CHECK(c.hold == 60 && e.new_tires.size() == 4 && c.service == 0);
    e = sim::ai::pit_hold_step(c, axle);
    CHECK(c.hold == 59 && c.service == 0x200);
    // Refuelling holds the count at 90 until the tank is full.
    c.hold = 90, c.service = 0x100;
    sim::ai::pit_hold_step(c, axle);
    CHECK(c.hold == 90);
    gt3r::ee::F fuel(59.99f); // (2 a second: a step puts 0.033 in)
    sim::ai::pit_refuel(c, fuel, gt3r::ee::F(60.0f), gt3r::ee::F(1.0f / 60.0f), 20);
    CHECK(fuel.host() == 60.0f && c.service == 0 && c.hold == 90);
    // 0x343C20: laps done past half the lap: over (1); before half: the line just crossed (2); a backward crossing still to
    // take back (F +0x4B0): racing (0), the time limit passed or not.
    sim::ai::LapStateInputs ls;
    ls.laps = 3, ls.lap = 3, ls.lap_length = gt3r::ee::F(1000.0f), ls.d = gt3r::ee::F(800.0f);
    CHECK(sim::ai::lap_state(ls) == 1);
    ls.d = gt3r::ee::F(200.0f);
    CHECK(sim::ai::lap_state(ls) == 2);
    ls.back = 1;
    CHECK(sim::ai::lap_state(ls) == 0);
    ls.limit_minutes = 1, ls.clock_ms = 70000;
    CHECK(sim::ai::lap_state(ls) == 0);
    ls.back = 0;
    CHECK(sim::ai::lap_state(ls) == 1);
    // A timed pit message (9: the pit lane passed without service) holds for its time, a step at a time (0x35ACB0), then the
    // pass's message 0 takes it off the display; 0xFF holds.
    sim::ai::PitFlow flow;
    flow.message_time[9] = 120;
    sim::ai::PitCar m;
    flow.message(m, 9);
    sim::ai::PitInputs in; // (off the line, no driver lines: the pass's message 0 alone)
    sim::ai::PitLine line;
    std::vector<sim::ai::PitAction> out;
    const auto none = [] { return u16(0); };
    int shown = 0;
    for (int k = 0; k < 200; ++k) {
        sim::ai::PitFlow::count_down(m);
        flow.step(m, in, line, out, none);
        shown += m.status == 9;
    }
    CHECK(shown == 119 && m.status == 0 && m.status_time == 0);
    m.status_time = 0xFF, m.status = 13;
    sim::ai::PitFlow::count_down(m);
    flow.step(m, in, line, out, none);
    CHECK(m.status == 13 && m.status_time == 0xFF);
}

// The race display gets v1.01's message codes on every disc, whatever the disc's program stores.
TEST(ai_disc_pit_messages_for_the_display) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::ai::PitFlow flow(sim::Program::load(*disc));
    for (int code = 0; code <= 12; ++code) {
        sim::ai::PitCar car;
        flow.message(car, code);
        CHECK(flow.shown(car) == code);
        CHECK(int(car.status) == code + (test::online_test(*disc) && code ? 1 : 0));
        CHECK((car.status_time == 120) == ((code >= 6 && code <= 9) || code == 12));
    }
}

TEST(ai_pits_equal_to_the_program) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Car 0 asks for the pits at 20 s (as B-spec's command does): the program's whole stop and ours, call by call.
    setenv("GT4R_AI_PITCHECK", "1", 1);
    setenv("GT4R_AI_PIT", "0,20", 1);
    diff::AiRunOptions opt;
    opt.seconds = 190;
    const diff::AiRunResult r = diff::run_ai(*disc, false, "tsukuba", {"s500_63", "ka_01"}, 3, opt);
    unsetenv("GT4R_AI_PITCHECK");
    unsetenv("GT4R_AI_PIT");
    CHECK(r.ran);
    CHECK(r.pit_calls > 20000);
    CHECK(r.pit_equal == r.pit_calls);
    CHECK(r.pit_stops == 1);
    CHECK(r.hold_calls >= 721 && r.hold_equal == r.hold_calls);
}

TEST(ai_pits_asked_by_the_wear) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // The race's tire wear on with a limit above a new tire's tread: the wear phase asks the cars in, call by call as ours.
    setenv("GT4R_AI_PITCHECK", "1", 1);
    setenv("GT4R_AI_WEAR", "1.5", 1);
    diff::AiRunOptions opt;
    opt.seconds = 200;
    const diff::AiRunResult r = diff::run_ai(*disc, false, "tsukuba", {"s500_63", "ka_01"}, 3, opt);
    unsetenv("GT4R_AI_PITCHECK");
    unsetenv("GT4R_AI_WEAR");
    CHECK(r.ran);
    CHECK(r.request_calls > 20000 && r.request_equal == r.request_calls);
    CHECK(r.requests >= 2);
    CHECK(r.pit_equal == r.pit_calls && r.pit_stops >= 2);
    CHECK(r.hold_equal == r.hold_calls);
}

TEST(ai_pits_on_our_session) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Two cars at Tsukuba, car 0 sent in at 20 s: down the pit lane, the stop line, 12 s standing, back to racing.
    const std::vector<std::string> labels{"s500_63", "ka_01"};
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> computer{0, 1};
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
    const sim::Program program = sim::Program::load(*disc);
    sim::ai::PitStops pits(*field, program, 2, sim::ai::session_pit_hooks(*session));
    std::vector<race::CarInput> in(2);
    for (int k = 0; k < sim::Session::kHoldSteps; ++k) field->hold(in), session->hold_once(in);
    bool lane = false, stop_line = false, out = false;
    int held = 0, stood = 0;
    for (int step = 0; step < 60 * 200; ++step) {
        if (step == 20 * 60) pits.request(0);
        field->drive(in);
        pits.before(*field, in);
        session->step_once(in);
        pits.after(*session, *field);
        const int kind = field->kind(0);
        lane = lane || kind == 2, stop_line = stop_line || kind == 3;
        if (pits.car(0).hold > 0) ++held;
        if (pits.car(0).hold > 0 && std::fabs(session->cars()[0].speed) < 0.1f) ++stood;
        if (stop_line && kind == 0 && held > 0) out = true;
    }
    std::printf("  pit lane %d, stop line %d, held %d steps (%d standing), back out %d, stops %d\n", int(lane), int(stop_line), held, stood, int(out), pits.stops(0));
    CHECK(lane && stop_line && out);
    CHECK(pits.stops(0) == 1);
    CHECK(held >= 700 && held <= 730);
    CHECK(stood > 600);
}

TEST(ai_pits_bspec_stop_as_the_reference) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // The reference's Family Car Cup stop (26-endurance, fc_pitwindow): the B-spec car asked in, the pit menu's choice waited
    // for 300 steps at the hold's 721, then made for it (both tires, fuel), 721 steps more; out on the pit lane.
    const std::vector<std::string> labels{"ka_01", "s500_63"};
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> computer{0, 1};
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
    field->set_bspec(0);
    const sim::Program program = sim::Program::load(*disc);
    sim::ai::PitStops pits(*field, program, 2, sim::ai::session_pit_hooks(*session));
    std::vector<race::CarInput> in(2);
    for (int k = 0; k < sim::Session::kHoldSteps; ++k) field->hold(in), session->hold_once(in);
    int held = 0, at_721 = 0;
    u16 served = 0;
    bool asked_menu = false, out = false;
    for (int step = 0; step < 60 * 200; ++step) {
        if (step == 20 * 60) pits.request(0);
        field->drive(in);
        pits.before(*field, in);
        session->step_once(in);
        pits.after(*session, *field);
        const sim::ai::PitCar& c = pits.car(0);
        asked_menu = asked_menu || (c.service & 0x10);
        if (c.hold > 0) ++held;
        if (c.hold == 721) ++at_721;
        served |= c.service;
        if (held > 0 && field->kind(0) == 4) out = true;
    }
    std::printf("  asked %d, held %d steps (%d at 721), service bits %04X, out %d\n", int(asked_menu), held, at_721, served, int(out));
    CHECK(asked_menu);
    CHECK(at_721 >= 300 && at_721 <= 302);
    CHECK(held >= 1020 && held <= 1023);
    CHECK((served & 0xC0) == 0xC0);
    CHECK(out);
}

// The pit notice (event 1) is for every car. START (event 6) follows the driver leaving the pits, including
// a switch from B-spec to A-spec in the pit menu.
TEST(ai_pits_exit_start) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const sim::Program program = sim::Program::load(*disc);
    const std::vector<std::string> labels{"ka_01"};
    const std::vector<size_t> computer{0};
    for (int control : {0, 1, 2}) {
        auto session = sim::Session::open(*disc, "tsukuba", labels);
        auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
        if (control != 2) field->set_bspec(0);
        std::vector<int> events;
        sim::ai::PitHooks hooks = sim::ai::session_pit_hooks(*session);
        hooks.display_event = [&](size_t, int event) { events.push_back(event); };
        sim::ai::PitStops pits(*field, program, 1, hooks);
        std::vector<race::CarInput> in(1);
        bool left = false;
        for (int step = 0; step < 60 * 200 && !left; ++step) {
            if (step == 20 * 60) pits.request(0);
            if (pits.car(0).service & 0x10) {
                field->set_control(0, control);
                pits.choose(0, 0xFE, 0xFE, 0xFE);
            }
            const bool leaving = field->kind(0) == 4;
            pits.before(*field, in);
            field->step(*session, in);
            pits.after(*session, *field);
            left = leaving && field->kind(0) == 0;
        }
        CHECK(left && pits.stops(0) == 1);
        CHECK(field->control(0) == control);
        if (control == 0) CHECK((events == std::vector<int>{1, 6}));
        else CHECK(events == std::vector<int>{1});
    }
}

TEST(ai_pits_online_boxes) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Two machines of an online race at Tsukuba: each its own car 0, the other car 1. By their number both own cars would
    // take one box; by their places on the race's grid each machine gives each car the same box, and the two differ.
    const std::vector<std::string> labels{"s500_63", "ka_01"};
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> computer{0, 1};
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
    const sim::Program program = sim::Program::load(*disc);
    sim::ai::PitStops by_number(*field, program, 2);
    sim::ai::PitRace first, second;
    first.box_places = {0, 1}, second.box_places = {1, 0}; // (the pole's machine, the second's)
    sim::ai::PitStops pole(*field, program, 2, {}, first), behind(*field, program, 2, {}, second);
    std::printf("  boxes by number %d / %d; the pole's machine %d / %d, the second's %d / %d\n", int(by_number.car(0).box), int(by_number.car(1).box),
                int(pole.car(0).box), int(pole.car(1).box), int(behind.car(0).box), int(behind.car(1).box));
    CHECK(by_number.car(0).box == 8 && by_number.car(1).box == 7);
    CHECK(pole.car(0).box == behind.car(1).box && pole.car(1).box == behind.car(0).box);
    CHECK(pole.car(0).box != behind.car(0).box);
}

// Every car of a field of 32 has one of the line's six boxes; the program's six cars keep theirs.
TEST(ai_pits_big_field_boxes) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const std::vector<std::string> labels{"s500_63", "ka_01"};
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> computer{0, 1};
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
    const sim::Program program = sim::Program::load(*disc);
    sim::ai::PitStops pits(*field, program, 32);
    std::vector<int> used(9, 0);
    for (int i = 0; i < 32; ++i) {
        const int box = pits.car(size_t(i)).box;
        CHECK(box >= 3 && box <= 8);
        if (i < 6) CHECK(box == 8 - i);
        else CHECK(box != 8); // (the player's own)
        if (box >= 3 && box <= 8) ++used[size_t(box)];
    }
    for (int box = 3; box < 8; ++box) CHECK(used[size_t(box)] == 6 || used[size_t(box)] == 7);
}

TEST(ai_pits_extended_grid) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // At Tsukuba the back rows start around the bend beside pit entry.
    // Let the rear rows clear the pit entry before asking all cars for service together.
    constexpr size_t count = 32;
    static constexpr int opponent_boxes[] = {7, 6, 5, 4, 3};
    const std::vector<std::string> labels(count, "ka_01");
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> computer;
    for (size_t i = 0; i < count; ++i) computer.push_back(i);
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
    auto hooks = sim::ai::session_pit_hooks(*session);
    std::array<int, count> tires{}, held{};
    hooks.new_tire = [&, fit = hooks.new_tire](size_t i, int wheel) {
        tires[i] |= 1 << wheel;
        fit(i, wheel);
    };
    sim::ai::PitStops pits(*field, sim::Program::load(*disc), count, hooks);
    const auto expected_box = [](size_t i) { return i == 0 ? 8 : opponent_boxes[(i - 1) % 5]; };
    for (size_t i : computer) CHECK(pits.car(i).box == expected_box(i));
    std::vector<race::CarInput> inputs(count);
    for (int left = sim::Session::kHoldSteps; left > 0; --left) field->step(*session, inputs, -1, u32(left));
    int contacts = 0, done_at = 0;
    bool shared = false;
    for (int step = 0; step < 60 * 240; ++step) {
        if (step == 40 * 60)
            for (size_t i : computer) {
                CHECK(field->kind(i) == 0);
                pits.request(i);
            }
        pits.before(*field, inputs);
        field->step(*session, inputs);
        for (const auto& hit : session->car_contacts())
            if ((session->record(size_t(hit.struck)).x535 & 0x10) || (session->record(size_t(hit.striker)).x535 & 0x10) ||
                field->kind(size_t(hit.struck)) == 3 || field->kind(size_t(hit.striker)) == 3) ++contacts;
        pits.after(*session, *field);
        bool done = true;
        unsigned occupied = 0;
        for (size_t i : computer) {
            if (pits.car(i).hold) {
                ++held[i];
                const unsigned box = 1u << expected_box(i);
                if (occupied & box) shared = true;
                occupied |= box;
            }
            if (!held[i] || field->kind(i) != 0) done = false;
        }
        if (done) {
            done_at = step + 1;
            break;
        }
    }
    std::printf("  32 cars at Tsukuba: %d contacts, all left at %d steps, shared %d\n", contacts, done_at, int(shared));
    CHECK(shared && contacts == 0 && done_at > 0);
    for (size_t i : computer) {
        CHECK(pits.car(i).box == expected_box(i));
        CHECK(pits.stops(i) == 1 && held[i] == 721);
        CHECK(tires[i] == 15 && field->kind(i) == 0);
    }
}

TEST(pit_collision_release) {
    using namespace sim::collide;
    course::Runway road;
    sim::RoadGround ground(road);
    Walls walls(road, ground);
    std::vector<Body> bodies(2);
    std::vector<CarIn> inputs(2);
    for (size_t i = 0; i < 2; ++i) {
        build(bodies[i], int(i), F(2.f), F(2.f), F(2.f), F(1200.f), F(1600.f));
        inputs[i].dt = F(1.f / 60);
    }
    pair_tables(bodies);
    // Car 0 has a point held against car 1 as car 1 enters the lane.
    auto& point = bodies[0].p[0];
    point.flags = 2, point.other = 1;
    inputs[1].pit_lane = true;
    step_all(bodies, inputs, walls);
    CHECK(!(point.flags & 2));
    CHECK(bodies[0].enabled && !bodies[1].enabled);
    // Still inside the other car at exit. A crossing at right angles also overlaps.
    inputs[1].pit_lane = false;
    step_all(bodies, inputs, walls);
    CHECK(!bodies[1].enabled && bodies[1].pit_ghost);
    bodies[1].have_points = 0, bodies[1].heading = F(1.5707963f), bodies[1].cx = F(2.5f);
    step_all(bodies, inputs, walls);
    CHECK(!bodies[1].enabled);
    // Just clear of the other car, even though the bounding circles still overlap.
    bodies[1].have_points = 0, bodies[1].cx = F(3.1f);
    step_all(bodies, inputs, walls);
    CHECK(bodies[1].enabled && !bodies[1].pit_ghost);
    inputs[1].ghost = true;
    step_all(bodies, inputs, walls);
    CHECK(!bodies[1].enabled && !bodies[1].pit_ghost);
}

TEST(pit_collision_keeps_walls) {
    using namespace sim::collide;
    course::Runway road;
    road.wall_vertices = {{{1.1f, 2, 10}, 2}, {{1.1f, 2, -10}, 0xffff}};
    road.wall_indices = {0};
    road.triangles.resize(1);
    road.triangles[0].flags = 1u << 24;
    sim::RoadGround ground(road);
    Walls walls(road, ground);
    std::vector<Body> bodies(1);
    Body& b = bodies[0];
    build(b, 0, F(2.f), F(2.f), F(2.f), F(1200.f), F(1600.f));
    b.hint = 0, b.cz = F(2.5f), b.cvx = F(10.f), b.cvy = F(30.f);
    std::vector<CarIn> inputs(1);
    inputs[0].dt = F(1.f / 60), inputs[0].pit_lane = true;
    std::vector<Hit> hits;
    step_all(bodies, inputs, walls, &hits);
    CHECK(!b.enabled && !hits.empty() && hits.front().kind == 0);
}

// The pit mark is on the car, including a remote pose. A request or the AI's approach alone is still solid.
TEST(ai_pits_contact_scope) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    for (size_t count : {6u, 7u}) {
        const std::vector<std::string> labels(count, "ka_01");
        for (bool current : {false, true}) {
            sim::Session::Options options;
            options.pit_ghosting = current;
            auto session = sim::Session::open(*disc, "tsukuba", labels, &options);
            const bool ghost = current && count > 6;
            auto remote = session->solo(1);
            session->set_posed(1, true);
            const auto mark = [](sim::Session& s, size_t i, size_t wheels, u8 kind) {
                auto c = s.record(i);
                c.x535 = u8((wheels ? 0x10 : 0) | (kind == 2 ? 8 : 0)), c.driver_kind = kind;
                for (size_t w = 0; w < c.g.size(); ++w) {
                    c.g[w].flags = w < wheels ? 3 : 0; // wet pit pavement
                    c.g[w].miss = 0;
                }
                s.load_state(i, c, s.gt4_record(i));
            };
            for (size_t wheels = 0; wheels < 4; ++wheels) {
                mark(*session, 0, wheels, 0);
                CHECK(!session->in_ghost_zone(0));
            }
            mark(*session, 0, 4, 0); // the player on the pit surface
            mark(*remote, 0, 4, 4); // a remote car leaving
            mark(*session, 2, 2, 2); // requested and straddling the edge, still solid
            mark(*session, 3, 0, 3); // lifted off the surface for service
            mark(*session, 4, 4, 0);
            auto missed = session->record(4);
            missed.g[2].miss = 1; // a missed query can retain the previous flags
            session->load_state(4, missed, session->gt4_record(4));
            session->pose(1, *remote);
            session->step_once({});
            for (size_t i : {0u, 1u, 3u}) {
                CHECK(session->body(i).pit_ghost == ghost);
                CHECK(bool(session->body(i).enabled) != ghost);
                CHECK(!session->record(i).ghost);
            }
            CHECK(session->body(2).enabled && session->body(4).enabled);
            mark(*remote, 0, 1, 4);
            session->pose(1, *remote);
            session->step_once({});
            CHECK(session->body(1).pit_ghost == ghost); // keep the last wheel on exit
            mark(*remote, 0, 0, 0);
            session->pose(1, *remote);
            session->step_once({});
            CHECK(!session->body(1).pit_ghost && session->body(1).enabled);
        }
    }
}
