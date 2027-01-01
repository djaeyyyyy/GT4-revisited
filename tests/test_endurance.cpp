// Endurance races: the time limit's finish (DynamicsConductor::vf21 0x357B98, the limit 0x34C140 / 0x34C158), the
// events that carry one (the RACE row's +0x18).

#include "test_framework.h"
#include "race_field.h"

#include "gt4r/app/world_record.h"
#include "gt4r/sim/suspend_snapshot.h"
#include "gt4r/disc/disc.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/race/race_display.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/race/race_start.h"
#include "gt4r/race/split_lists.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/pit_stops.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"

#include <cmath>
#include <cstdio>
#include <map>

using namespace gt4r;

TEST(endurance_time_limited_events) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const auto read = test::reader(*disc);
    db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const db::RaceEvents events(db, read);
    std::map<std::string, std::pair<int, int>> timed; // label: minutes, laps
    for (const std::string& label : events.labels())
        if (const std::optional<db::RaceEvent> e = events.event(label); e && e->time_limit > 0) {
            timed[label] = {e->time_limit, e->laps};
            std::printf("  %-28s %-20s %5d min  laps %d\n", label.c_str(), e->course.c_str(), e->time_limit, e->laps);
        }
    CHECK(timed.size() == 8);
}

TEST(endurance_suspend_finish) {
    WorldRecord record;
    record.setup.course = "tsukuba";
    record.setup.entries.resize(1);
    record.setup.event_row.resize(0x97);
    record.setup.event_row[0x18] = 1;
    Field field({2.0f}, 2);
    race::FlowSetup setup;
    setup.start = race::StartType::None;
    setup.laps = 0;
    setup.lap_length = kLap;
    setup.limit_ms = 60000;
    race::RaceFlow live(setup, field.cars);
    for (int i = 0; i < 3000; ++i) field.step(), live.step(field.cars);

    // A cold resume has the event row in the world record and elapsed time in the snapshot.
    const auto saved = sim::suspend::capture_flow(live);
    const auto restored = WorldRecord::decode(record.encode());
    setup.limit_ms = race::row_time_limit_ms(restored.setup.event_row);
    race::RaceFlow resumed(setup, field.cars);
    sim::suspend::install_flow(resumed, saved);
    CHECK(race::total_time_display(resumed.setup().laps, resumed.setup().limit_ms));
    CHECK(resumed.time_ms() == 50000);
    for (int i = 0; i < 1200 && !live.everyone_finished(); ++i) {
        field.step();
        live.step(field.cars);
        resumed.step(field.cars);
    }
    CHECK(resumed.everyone_finished());
    CHECK(resumed.car(0).finish_units == live.car(0).finish_units);
}

TEST(endurance_time_limit_finish) {
    // No laps, a limit of 1 minute (3,600 steps): car 1 leads at 2 m a step (a lap every 500 steps), car 0 at 1.6, car 2 at 1.
    std::vector<u8> row(0x97, 0);
    row[0x18] = 1;
    CHECK(race::row_time_limit_ms(row) == 60000);
    row[0x18] = 0xA0, row[0x19] = 0x05; // (1440 minutes: the 24 hours)
    CHECK(race::row_time_limit_ms(row) == 1440LL * 60000);
    CHECK(race::row_time_limit_ms(std::vector<u8>(0x10, 0)) == 0);
    Field f({1.6f, 2.0f, 1.0f}, 2);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 0, s.lap_length = kLap, s.limit_ms = 60000;
    race::RaceFlow flow(s, f.cars);
    race::ResultBoard board;
    board.begin(3, 0, {}, true);
    std::vector<size_t> order;
    s64 leader_at = -1;
    for (int i = 0; i < 20000 && !flow.everyone_finished(); ++i) {
        f.step();
        const race::RaceFlow::Events ev = flow.step(f.cars);
        for (size_t c : ev.finished) order.push_back(c);
        board.finished(flow, ev.finished);
        if (!ev.finished.empty() && leader_at < 0) leader_at = race::clock_ms(flow.car(order[0]).finish_units);
    }
    // The leader's first crossing at or past 60 s: 7 laps at 500 steps (58.4 s) and the eighth's at 66.7 s.
    CHECK(flow.everyone_finished());
    CHECK(order.size() == 3 && order[0] == 1);
    CHECK(flow.car(1).laps_done == 8 && leader_at >= 60000 && leader_at < 60000 + 500 * 1000 / 60 + 20);
    // The others at their next crossings after it, by laps.
    CHECK(flow.car(0).laps_done == 7 && flow.car(2).laps_done == 4);
    const auto& rows = board.rows();
    CHECK(rows[0].car == 1 && rows[0].time == " 8Laps");
    CHECK(rows[1].car == 0 && rows[1].time == " 7Laps");
    CHECK(rows[2].car == 2 && rows[2].time == " 4Laps");
    // Two on the winner's laps: the second its gap.
    Field g({2.0f, 1.99f}, 2);
    race::RaceFlow flow2(s, g.cars);
    board.begin(2, 0, {}, true);
    for (int i = 0; i < 20000 && !flow2.everyone_finished(); ++i) {
        g.step();
        const race::RaceFlow::Events ev = flow2.step(g.cars);
        board.finished(flow2, ev.finished);
    }
    CHECK(board.rows()[0].time == " 8Laps" && board.rows()[1].time.rfind("+0'0", 0) == 0);
    // Without a limit the race runs on.
    s.limit_ms = 0;
    Field h({2.0f}, 2);
    race::RaceFlow open(s, h.cars);
    for (int i = 0; i < 20000; ++i) h.step(), open.step(h.cars);
    CHECK(!open.car(0).finished && open.car(0).laps_done > 30);
}

// The single race's display with the total time (0x6A09A8 + 0x6A08F0) in every release's program: the race's time at 550, 58
// and the best lap at 550, 110, no last lap; shown for 10 laps or more or a time limit (RaceDisplay::vf9).
TEST(endurance_total_time_display) {
    CHECK(race::total_time_display(10, 0) && race::total_time_display(0, 60000) && !race::total_time_display(9, 0) && !race::total_time_display(0, 0));
    int ran = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4 || test::online_test(*d)) continue;
        ++ran;
        const std::shared_ptr<const gt3r::CoreImage> image = d->program_image();
        const race::DisplayLayout l = race::read_total_race_layout(image->program, image->load_address);
        CHECK(l.valid());
        const race::DisplayPlace* total = l.find(race::element::kTotalTime);
        const race::DisplayPlace* best = l.find(race::element::kBestTime);
        CHECK(total && total->x == 550 && total->y == 58 && best && best->y == 110 && !l.find(race::element::kLastTime));
        CHECK(l.find(race::element::kPosition) && l.find(race::element::kLapCount) && l.find(race::element::kMap));
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// Free Qualify's grid (0x3EE808): by best laps, ties to the earlier entry, no time last.
TEST(endurance_qualify_places) {
    const std::vector<s64> best{65000, 62000, -1, 62000, 70000, 61000};
    CHECK(race::qualify_places(best) == std::vector<int>({3, 1, 5, 2, 4, 0}));
    const std::vector<s64> none{-1, -1, -1};
    CHECK(race::qualify_places(none) == std::vector<int>({0, 1, 2}));
    CHECK(race::qualify_start_distance(0) == -300 && race::qualify_start_distance(1) == -500 && race::qualify_start_distance(5) == -1300);
}

// The arcade's "Passing pit lane" penalty: F +0x62E is one byte for the hits' penalty and the pit flow; the session's mark is
// the pit flow's pad visit (0x35FE18 sets it, 0x35B060 drives it), kept the same both ways.
TEST(endurance_pit_lane_penalty_mark) {
    Disc* disc = test::last_known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const std::vector<std::string> labels{"s500_63", "ka_01"};
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> computer{0, 1};
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, computer);
    const sim::Program program = sim::Program::load(*disc);
    sim::ai::PitStops pits(*field, program, 2, sim::ai::session_pit_hooks(*session));
    std::vector<race::CarInput> in(2);
    for (int k = 0; k < sim::Session::kHoldSteps; ++k) field->hold(in), session->hold_once(in);
    auto step = [&] {
        field->drive(in);
        pits.before(*field, in);
        session->step_once(in);
        pits.after(*session, *field);
    };
    step();
    CHECK(session->pit_mark(0) == 0 && pits.car(0).pad_state == 0);
    session->set_pit_mark(0, 1); // (the penalty given)
    step();
    CHECK(pits.car(0).pad_state == 1 && session->pit_mark(0) == 1);
    session->set_pit_mark(0, 0);
    step();
    CHECK(pits.car(0).pad_state == 0);
}

// A free practice (DynamicsConductorFreePractice): the player's pit start (kind 6, 0x36437C) behind the line takes its first
// crossing back (F + 0x4B0 = 1, crossings 0), so its laps count from its second; a car's times from its counted start (vf20
// 0x3F50F0); no lap time shown before it (0x357830); the places by best laps from the grid's order (vf2 / vf3).
TEST(endurance_free_practice_flow) {
    race::StartRace r;
    course::Runway road;
    road.length = kLap;
    r.road = &road;
    race::PlannedStart pit;
    pit.start.kind = 6;
    CHECK(!pit.start.on_line());
    CHECK(race::planned_crossings(r, pit, 990) == 0 && race::planned_back(r, pit, 990) == 1);
    CHECK(race::planned_crossings(r, pit, 10) == 0 && race::planned_back(r, pit, 10) == 0);
    race::PlannedStart grid;
    CHECK(race::planned_back(r, grid, 990) == 0);
    for (int k = 1; k <= 5; ++k) CHECK(race::CarStart{k}.on_line());
    CHECK(!race::CarStart{7}.on_line() && !race::CarStart{8}.on_line());

    // Car 0 (the player, grid place 2) 10 m behind the line at 2 m a step; car 1 (place 0) 300 m behind at 2.5; car 2 (place 1)
    // 324 m behind at 1.
    Field f({2.0f, 2.5f, 1.0f}, 10);
    f.at[1] = -300, f.at[2] = -324;
    for (size_t i = 0; i < 3; ++i) f.publish(i);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 0, s.lap_length = kLap;
    s.back = {1, 0, 0};
    s.crossings = {0, 0, 0};
    s.practice_grid = {2, 0, 1};
    race::RaceFlow flow(s, f.cars);
    CHECK(flow.place(1) == 1 && flow.place(2) == 2 && flow.place(0) == 3); // (the grid's order while nobody has a time)
    int steps = 0;
    for (; steps < 20 && flow.car(0).back != 0; ++steps) f.step(), flow.step(f.cars);
    CHECK(flow.car(0).back == 0 && flow.car(0).counter == 0); // (the first crossing taken back)
    for (int i = 0; i < 200; ++i) f.step(), flow.step(f.cars);
    CHECK(flow.lap_ms(0) == 0); // (its out lap: no time)
    while (flow.car(0).counter == 0) f.step(), flow.step(f.cars);
    const s64 start0 = flow.car(0).base_ms;
    CHECK(start0 > 0 && flow.car(1).base_ms > 0 && flow.car(1).base_ms < start0); // (car 1's from its own crossing)
    while (flow.car(0).laps_done == 0) f.step(), flow.step(f.cars);
    // 500 steps of 1/60 s a lap: 8,333 ms within a step.
    CHECK(std::llabs(flow.car(0).best_lap_ms - 8333) <= 17);
    CHECK(flow.car(1).best_lap_ms > 0 && flow.car(1).best_lap_ms < flow.car(0).best_lap_ms);
    // Places by the bests: car 1 (fastest), car 0, then car 2 with no time yet.
    CHECK(flow.car(2).best_lap_ms < 0);
    CHECK(flow.place(1) == 1 && flow.place(0) == 2 && flow.place(2) == 3);

    // Rolled in from behind the line (a course without pits): the clock runs from the first step, the lap from the line.
    Field in({2.0f, 2.5f, 1.0f}, 100);
    s.start = race::StartType::Rolling, s.back = {0, 0, 0};
    race::RaceFlow rolled(s, in.cars);
    CHECK(rolled.clock_running());
    while (rolled.car(0).counter == 0) in.step(), rolled.step(in.cars);
    CHECK(rolled.car(0).base_ms > 0);
    for (int i = 0; i < 60; ++i) in.step(), rolled.step(in.cars);
    CHECK(std::llabs(rolled.lap_ms(0) - 1000) <= 34);
}

// Power & Speed (DynamicsConductorMachineTest): the goal and split points by the test's kind from the program's distances
// (0x622490: vf39, vf42, vf43), the run ended at the goal with its time as the car's best, nothing at the line.
TEST(endurance_machine_test) {
    Field f({2.0f}, 10);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 0, s.lap_length = kLap, s.machine_test = 1, s.goal = 400;
    race::RaceFlow flow(s, f.cars);
    int steps = 0;
    for (; steps < 1000 && !flow.player_finished(); ++steps) f.step(), flow.step(f.cars);
    // 410 m at 2 m a step: 205 steps, the line crossed on the 5th and the goal 200 steps after it (3,416.7 ms).
    CHECK(flow.player_finished() && steps == 205);
    CHECK(flow.car(0).best_lap_ms == flow.run_ms(0) && std::llabs(flow.run_ms(0) - 3417) <= 1);
    CHECK(flow.car(0).laps_done == 0);
    int ran = 0;
    for (const std::unique_ptr<Disc>& d : test::discs()) {
        if (d->info().game != Game::GT4) continue;
        ++ran;
        const sim::Program program = sim::Program::load(*d);
        const race::MachineTestCourse a = race::machine_test_course(program, 1), b = race::machine_test_course(program, 2),
                                      c = race::machine_test_course(program, 3), z = race::machine_test_course(program, 0);
        CHECK(a.goal == 400 && a.splits.empty());
        CHECK(b.goal == 1000 && b.splits == std::vector<float>({400}));
        CHECK(c.goal == 6845 && c.splits == std::vector<float>({400, 1000}));
        CHECK(z.goal == 400 && z.splits.empty());
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

// The lists of the cars through each section's end (vf18 0x3578B0) and the Race Monitor's pace-up mark (0x3FA508).
TEST(endurance_pace_up_mark) {
    race::SplitLists l(3); // (two split points and the line)
    // Round 1: car 1 leads; car 0 passes split 0 2.0 s behind, split 1 1.5 s behind: gaining.
    l.pass(1, 1, 0, 10'000), l.pass(0, 1, 0, 12'000);
    l.pass(1, 1, 1, 20'000), l.pass(0, 1, 1, 21'500);
    CHECK(l.time(1, 0) == 21'500 && l.time(1, 1) == 20'000);
    CHECK(l.pace_up(0, 1, 2, 1));      // (in section 2: the last end passed 1, the one before 0)
    CHECK(!l.pace_up(1, 0, 2, 1));     // (the car ahead: not behind)
    CHECK(!l.pace_up(0, 1, 2, 0));     // (no crossing yet)
    CHECK(!l.pace_up(0, 1, 0, 1));     // (crossings 1 in section 0)
    // Losing: at the line 3 s behind.
    l.pass(1, 1, 2, 30'000), l.pass(0, 1, 2, 33'000);
    CHECK(!l.pace_up(0, 1, 0, 2));
    // A new round at split 0 starts the list afresh: car 1 alone there, car 0 not listed: no mark.
    l.pass(1, 2, 0, 40'000);
    CHECK(l.time(0, 0) < 0 && !l.pace_up(0, 1, 1, 2));
    // In time order: a car through earlier than the one listed goes before it; an earlier round's car is not listed.
    l.pass(2, 2, 0, 39'000), l.pass(3, 1, 0, 41'000);
    CHECK(l.time(0, 2) == 39'000 && l.time(0, 3) < 0);
}

// The top speed test's line (0x3A12A0 → 0x3B0230): three digits, a point, the tenth, the unit joined.
TEST(endurance_machine_speed_line) {
    using gt3r::ee::F;
    CHECK(race::machine_speed_line(F(88.967f), true) == "199.0mph");
    CHECK(race::machine_speed_line(F(88.967f), false) == "320.2km/h"); // (320.28 kept as 3202 tenths)
    CHECK(race::machine_speed_line(F(23.706f), false) == "085.3km/h");
    CHECK(race::machine_speed_line(F(0.0f), false) == "\x7F\x7F\x7F.\x7Fkm/h");
    CHECK(race::machine_speed_line(F(400.0f), false) == "999.9km/h"); // (x 10 kept at most 9,999)
}

// The Race Monitor's sector bars (0x3DC7B0): each car's best time through each section (vf18 0x3578B0), ranked among the field.
TEST(endurance_sector_bars) {
    race::SplitLists l(3);
    l.pass(0, 1, 0, 20'000), l.pass(1, 1, 0, 21'000); // (from the clock's 0)
    l.pass(0, 1, 1, 50'000), l.pass(1, 1, 1, 49'000); // (30 s and 28 s)
    l.pass(0, 1, 2, 70'000);
    CHECK(l.best(0, 0) == 20'000 && l.best(1, 0) == 21'000 && l.best(0, 1) == 30'000 && l.best(1, 1) == 28'000);
    CHECK(l.best(0, 2) == 20'000 && l.best(1, 2) < 0 && l.best_round(0, 1) == 1);
    l.pass(0, 2, 0, 88'000); // (18 s: a new best, round 2)
    CHECK(l.best(0, 0) == 18'000 && l.best_round(0, 0) == 2);
    l.pass(0, 2, 1, 120'000); // (32 s: the best kept)
    CHECK(l.best(0, 1) == 30'000 && l.best_round(0, 1) == 1);
    std::printf("  colours: fastest %08X, middle %08X, slowest %08X\n", race::sector_color(0, true, 0, 3), race::sector_color(0, true, 1, 3),
                race::sector_color(0, true, 2, 3));
    CHECK(race::sector_color(0, false, 0, 3) == 0x80282828u && race::sector_color(1, false, 0, 3) == 0x80181818u);
    CHECK(race::sector_color(0, true, 0, 3) == 0x803232FFu);
    CHECK(race::sector_color(0, true, 2, 3) == 0x80650000u && race::sector_color(0, true, 1, 3) == 0x804C197Fu);
}

// The 1000 km races run their rows' laps (+0x43, past 99): the Suzuka 1000km 172, the Fuji 1000km 228, as the race screen sets
// them up from the event (db::find_event, db::event_laps).
TEST(endurance_event_laps_range) {
    CHECK(db::event_laps(0) == 1);
    CHECK(db::event_laps(99) == 99);
    CHECK(db::event_laps(172) == 172);
    CHECK(db::event_laps(255) == 255);
    CHECK(db::event_laps(300) == 255);
}

TEST(endurance_long_events_laps) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && d->info().region == "us") disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 US disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const auto read = test::reader(*disc);
    db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const db::RaceEvents events(db, read);
    const std::optional<db::RaceEvent> suzuka = db::find_event(events, "en_suzuka1000_0001", disc->info().region);
    const std::optional<db::RaceEvent> fuji = db::find_event(events, "en_fuji1000_0001", disc->info().region);
    CHECK(suzuka && fuji);
    if (!suzuka || !fuji) return;
    CHECK(db::event_laps(suzuka->laps) == 172);
    CHECK(db::event_laps(fuji->laps) == 228);
}
