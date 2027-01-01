// The race's flow (start hold, laps, finish, order, results) on made-up cars, and the start's camera
// motions on the courses of GT4R_DISC.

#include "test_framework.h"
#include "race_field.h"
#include "event_paint_fixture.h"
#include "gt4r/app/world_record.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/race/aspec_points.h"
#include "gt4r/race/race_fade.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/race/sections.h"
#include "gt4r/race/car_pose.h"
#include "gt4r/race/drive_camera.h"
#include "gt4r/race/start_camera.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/race/replay_script.h"
#include "gt4r/race/race_log.h"
#include "gt4r/race/replay_file.h"
#include "gt4r/race/replay_start.h"
#include "gt4r/race/gadgets.h"
#include "gt4r/race/gadget_bodies.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/race/picture_settings.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/menu/race_natives.h"

#include <cmath>
#include <span>
#include <set>
#include <limits>

using namespace gt4r;

TEST(race_offline_classification) {
    Field f({3.1f, 3.f, 2.9f}, 5);
    race::FlowSetup setup;
    setup.start = race::StartType::None, setup.laps = 2, setup.lap_length = kLap;
    race::RaceFlow flow(setup, f.cars);
    race::ResultBoard board;
    board.begin(3, 0);
    gt3r::rules::Book book;
    book.stops = 1;
    book.cars[1].penalty_s = 4;
    book.off_track_s = 3;
    book.contact_s = 2;
    std::array<race::RaceFlow::Condition, 3> conditions{};
    for (int tick = 0; tick < 2000 && !flow.everyone_finished(); ++tick) {
        f.step();
        if (tick > 120) conditions[1].services = conditions[2].services = 1;
        conditions[1].off = tick > 150 && tick < 180;
        f.cars[1].contact_kind = tick >= 52 && tick < 62 ? 2 : 0;
        const auto ev = flow.step(f.cars);
        flow.apply_event(book, f.cars, conditions);
        if (!ev.finished.empty()) board.reclassify(flow);
    }
    CHECK(flow.everyone_finished());
    CHECK(flow.car(0).steward && flow.car(0).steward->penalties == 60);
    CHECK(flow.car(1).steward && flow.car(1).steward->seconds(book, 1) == 9);
    CHECK(flow.order()[0] == 2 && flow.order()[1] == 1 && flow.order()[2] == 0);
    CHECK(board.player_row() == 2 && board.rows()[2].car == 0 && board.rows()[0].car == 2);
    CHECK(board.all_fixed() && flow.results()[0].car == 2);
    const auto total = flow.run_ms(0);
    flow.apply_event(book, f.cars, conditions);
    CHECK(flow.run_ms(0) == total);
    flow.begin(setup, f.cars);
    CHECK(!flow.car(0).steward && !flow.car(0).finished);
}

TEST(race_offline_world_record) {
    WorldRecord r;
    r.setup.course = "tsukuba";
    r.setup.entries.resize(3);
    const auto original = r.encode();
    CHECK(original[8] == WorldRecord::kVersion);
    CHECK(!WorldRecord::decode(original).setup.behavior);
    std::string error;
    r.setup.behavior = gt3r::rules::read(gt3r::IniDocument::parse(
        "[rules]\nrefuel_dl_s=43\n[car2]\nclass=Open\nballast_kg=15\n[corner1]\nfrom_m=10\nto_m=60\nspeed_pct=95\n"), "", error);
    CHECK(r.setup.behavior);
    const auto bytes = r.encode();
    CHECK(bytes[8] == 4);
    const auto replay = WorldRecord::decode(bytes);
    CHECK(replay.setup.behavior && replay.setup.behavior->refuel_dl_s == 43);
    CHECK(replay.setup.behavior && replay.setup.behavior->profile(1, 50, 0).speed == 95);
    CHECK(replay.encode() == bytes);
    r.setup.tire_wear = TireWearSetting::Two;
    r.setup.fuel_usage = FuelUsageSetting::Four;
    const auto scaled = r.encode();
    const auto combined = WorldRecord::decode(scaled);
    CHECK(scaled[8] == 4 && combined.encode() == scaled);
    CHECK(combined.setup.tire_wear == TireWearSetting::Two && combined.setup.fuel_usage == FuelUsageSetting::Four);
    CHECK(combined.setup.behavior && combined.setup.behavior->refuel_dl_s == 43);
    r.setup.lan_wear = 1;
    bool rejected = false;
    try { (void)WorldRecord::decode(r.encode()); } catch (const FormatError&) { rejected = true; }
    CHECK(rejected);
    r.setup.lan_wear = -1;
    r.setup.behavior.reset();
    CHECK(r.encode()[8] == 3);
    r.setup.tire_wear = TireWearSetting::Default;
    r.setup.fuel_usage = FuelUsageSetting::Default;
    CHECK(r.encode() == original);
}

TEST(race_world_record_pit_ghosting) {
    WorldRecord r;
    r.setup.entries.resize(6);
    const Bytes six = r.encode();
    CHECK(rd32(six, 8) == WorldRecord::kVersion);
    r.setup.entries.resize(7);
    const Bytes big = r.encode();
    CHECK(rd32(big, 8) == (WorldRecord::kVersion | WorldRecord::kPitGhosting));
    CHECK(WorldRecord::decode(big).setup.pit_ghosting);
    CHECK(WorldRecord::decode(big).encode() == big);
    r.setup.pit_ghosting = false;
    const Bytes legacy = r.encode();
    CHECK(rd32(legacy, 8) == WorldRecord::kVersion);
    CHECK(!WorldRecord::decode(legacy).setup.pit_ghosting);
    CHECK(WorldRecord::decode(legacy).encode() == legacy);
}

TEST(race_offline_world_record_liveries) {
    EventPaintFixture paints;
    WorldRecord r;
    r.setup.entries.resize(2);
    auto& car = r.setup.entries[1];
    car.label = "civic_sir2_92";
    car.paint = 4;
    r.overrides.resize(2);
    r.overrides[1] = car;
    r.overrides[1]->paint = 3;
    std::string error;
    const auto rules = gt3r::rules::read(gt3r::IniDocument::parse("[car2]\nballast_kg=25\n"), "", error);
    CHECK(rules);
    for (int hz : {50, 60}) {
        r.setup.rate.hz = hz;
        for (bool custom : {false, true}) {
            r.setup.behavior = custom ? rules : nullptr;
            paints.install(3, {"blue", "red"});
            const auto bytes = r.encode();
            CHECK(bytes[8] == (custom ? WorldRecord::kEventVersion : WorldRecord::kVersion));
            CHECK(WorldRecord::decode(bytes).encode() == bytes);
            auto check = [&](int initial, int replacement) {
                const auto w = WorldRecord::decode(bytes);
                CHECK(w.setup.rate.hz == hz);
                CHECK(bool(w.setup.behavior) == custom);
                if (custom) CHECK(w.setup.behavior && w.setup.behavior->cars[1].ballast_kg == 25);
                CHECK(w.setup.entries.size() == 2 && int(w.setup.entries[1].paint) == initial);
                CHECK(w.overrides.size() == 2 && w.overrides[1] && int(w.overrides[1]->paint) == replacement);
            };
            paints.install(3, {"red", "blue"});
            check(3, 4);
            paints.install(3, {"green"});
            check(1, 0);
        }
    }
}

TEST(race_grid_places) {
    const std::vector<int> p = race::grid_places(6, 0);
    CHECK(p == std::vector<int>({5, 0, 1, 2, 3, 4}));
    CHECK(race::grid_places(1, 0) == std::vector<int>({0}));
    CHECK(race::grid_places(3, 1) == std::vector<int>({0, 2, 1}));
    CHECK(race::start_hold_steps(race::StartType::Ten, 0) == 600);
    CHECK(race::start_hold_steps(race::StartType::Eight, 0) == 480);
    CHECK(race::start_hold_steps(race::StartType::Given, 3) == 180);
    CHECK(race::start_hold_steps(race::StartType::Rolling, 5) == 0);
    CHECK(race::start_hold_steps(race::StartType::None, 5) == 0);
}

TEST(race_flow_standing_start) {
    // Car 0 (the player) is the slowest; car 1 the fastest.
    Field f({1.0f, 2.0f, 1.5f}, 10);
    race::FlowSetup s;
    s.start = race::StartType::Ten, s.laps = 2, s.lap_length = kLap;
    race::RaceFlow flow(s, f.cars);
    CHECK(flow.holding() && flow.hold_left() == 600);
    // The hold: three beeps (180, 120 and 60 steps before the start), then the start; the clock stands.
    int beeps = 0, starts = 0, beep_at[3] = {};
    for (int i = 0; i < 600; ++i) {
        const race::RaceFlow::Events ev = flow.step(f.cars);
        if (ev.beep && beeps < 3) beep_at[beeps] = flow.hold_left();
        beeps += ev.beep, starts += ev.start;
    }
    CHECK(beeps == 3 && starts == 1 && !flow.holding() && flow.clock() == race::kClockPerStep); // (the step that counts the hold to 0 is the race's first)
    CHECK(beep_at[0] == 180 && beep_at[1] == 120 && beep_at[2] == 60);
    CHECK(flow.lap_shown(0) == 1);
    // The race: car 1 drives 2 laps first and finishes; the others finish as they next cross the line.
    std::vector<size_t> finish_order;
    for (int i = 0; i < 4000 && !flow.everyone_finished(); ++i) {
        f.step();
        const race::RaceFlow::Events ev = flow.step(f.cars);
        for (size_t c : ev.finished) finish_order.push_back(c);
    }
    CHECK(flow.everyone_finished());
    CHECK(finish_order == std::vector<size_t>({1, 0, 2}));
    // Car 1: 2010 m at 2 m a step = 1005 steps; the first lap from the start signal (1010 m incl. the
    // run to the line: 505 steps), the second 500 steps.
    const race::RaceFlow::CarRecord& r1 = flow.car(1);
    CHECK(r1.laps_done == 2);
    CHECK(std::llabs(r1.finish_units - 1005 * race::kClockPerStep) <= race::kClockPerStep);
    CHECK(std::llabs(r1.best_lap_ms - 500 * 1000 / 60) <= 17);
    // Car 0 crossed the line just after the leader finished: it finished there, a lap down; car 2
    // finished its second lap later and is placed ahead of it.
    CHECK(flow.car(0).finished && flow.car(0).laps_done == 1 && flow.car(2).laps_done == 2);
    const std::vector<race::RaceFlow::ResultRow> rows = flow.results();
    CHECK(rows.size() == 3 && rows[0].car == 1 && rows[2].car == 0 && rows[0].total_ms < rows[1].total_ms);
    CHECK(flow.place(0) == 3 && flow.place(1) == 1);
}

TEST(race_flow_leader_ends_the_race) {
    // A car a lap down finishes at its next crossing once the leader has finished.
    Field f({3.0f, 1.0f}, 5);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 3, s.lap_length = kLap;
    race::RaceFlow flow(s, f.cars);
    CHECK(!flow.holding() && flow.steps_since_start() == 0);
    for (int i = 0; i < 5000 && !flow.everyone_finished(); ++i) f.step(), flow.step(f.cars);
    CHECK(flow.car(0).finished && flow.car(0).laps_done == 3);
    CHECK(flow.car(1).finished && flow.car(1).laps_done == 1);
    const auto rows = flow.results();
    CHECK(rows[0].car == 0 && rows[1].car == 1);
}

TEST(race_flow_crossing_time) {
    // A crossing between two steps is timed at its share of the step.
    Field f({4.0f}, 2); // over the line half-way through the first step
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 1, s.lap_length = kLap;
    race::RaceFlow flow(s, f.cars);
    for (int i = 0; i < 400 && !flow.player_finished(); ++i) f.step(), flow.step(f.cars);
    // 1002 m at 4 m a step: 250.5 steps.
    CHECK(flow.player_finished());
    CHECK(flow.car(0).finish_units == 250 * race::kClockPerStep + race::kClockPerStep / 2);
    // A rolling start: the start signal is the player's first crossing.
    Field g({4.0f}, 6);
    s.start = race::StartType::Rolling;
    race::RaceFlow rolling(s, g.cars);
    bool started = false;
    for (int i = 0; i < 3; ++i) g.step(), started |= rolling.step(g.cars).start;
    CHECK(started && rolling.steps_since_start() >= 0);
}

TEST(race_flow_loaded_crossing_time) {
    Field f({4.0f}, 2);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 0, s.lap_length = kLap;
    race::RaceFlow flow(s, f.cars);
    // Take back an earlier reverse crossing first. It cannot mark a new lap or reset the clock.
    flow.resume(0, 1, 18000, 300000, kLap - 2.0f, 1);
    f.cars[0].course_v = 2.0f;
    flow.step(f.cars);
    CHECK(flow.car(0).back == 0 && flow.car(0).counter == 1 && flow.car(0).base_ms == 18000);
    // A forward crossing halfway through the step takes only half a step's time.
    flow.resume(0, 1, 18000, 300000, kLap - 2.0f);
    flow.step(f.cars);
    CHECK(flow.car(0).counter == 2 && flow.car(0).base_ms == 100008 && flow.car(0).last_lap_ms == 82008);
}

TEST(race_flow_mission_line_moments) {
    // A mission with other cars keeps no lap times, but each lap's crossing of the line is still timed (its gaps' moments).
    Field f({4.0f, 5.0f}, 2);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 2, s.lap_length = kLap, s.test_kind = 3, s.mission = true;
    race::RaceFlow flow(s, f.cars);
    for (int i = 0; i < 300 && flow.car(0).laps_done < 1; ++i) f.step(), flow.step(f.cars);
    CHECK(flow.car(0).laps_done == 1 && flow.car(1).laps_done == 1);
    CHECK(flow.car(0).last_lap_ms < 0 && flow.car(0).best_lap_ms < 0);
    // 1002 m at 4 m a step and at 5 m: 250.5 and 200.4 steps.
    CHECK(flow.car(0).line_ms == race::clock_ms(250 * race::kClockPerStep + race::kClockPerStep / 2));
    CHECK(flow.car(1).line_ms == race::clock_ms(200 * race::kClockPerStep + race::kClockPerStep * 2 / 5));
}

TEST(race_flow_rolling_clock) {
    // A rolling start: the clock stands until the first car takes the line, then runs; the player's own
    // crossing is his start signal, later; his first lap is timed from the clock's start.
    Field f({4.0f, 4.0f}, 10);
    f.at[1] = -2, f.publish(1); // car 1 ahead, 8 m before the player
    race::FlowSetup s;
    s.start = race::StartType::Rolling, s.laps = 2, s.lap_length = kLap;
    race::RaceFlow flow(s, f.cars);
    CHECK(!flow.clock_running());
    int clock_step = -1, start_step = -1;
    for (int i = 0; i < 10; ++i) {
        f.step();
        const race::RaceFlow::Events ev = flow.step(f.cars);
        if (ev.clock_started) clock_step = i;
        if (ev.start) start_step = i;
    }
    CHECK(clock_step == 0 && start_step == 2);
    CHECK(flow.clock_running() && flow.clock() == 10 * race::kClockPerStep); // (from the step of the crossing)
    CHECK(flow.lap_ms(0) == race::clock_ms(flow.clock()));
}

TEST(race_result_board) {
    // Three cars, the player (0) the slowest; the page up when the leader finishes.
    Field f({2.0f, 3.0f, 2.5f}, 5);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 1, s.lap_length = kLap;
    race::RaceFlow flow(s, f.cars);
    race::ResultBoard board;
    board.begin(3, 0, {"Lap", "Laps", "Running..."});
    // Every row starts as a running car's: no car, the running word, marked for the page.
    CHECK(board.rows().size() == 3 && board.rows()[0].car == -1 && board.rows()[2].time == "Running..." && board.take_changed(2));
    bool page = false;
    for (int i = 0; i < 2000 && !flow.everyone_finished(); ++i) {
        f.step();
        const race::RaceFlow::Events ev = flow.step(f.cars);
        if (!ev.finished.empty()) board.finished(flow, ev.finished), page = true;
        if (page) {
            board.follow(flow);
            // While car 2 and 0 run, their rows follow the order with the running word for a time.
            if (!flow.car(2).finished) {
                CHECK(board.rows()[1].car == 2 && board.rows()[1].time == "Running..." && !board.rows()[1].fixed);
                CHECK(board.rows()[2].car == 0 && board.player_row() == 2);
            }
        }
    }
    CHECK(board.all_fixed());
    const auto& r = board.rows();
    CHECK(r[0].car == 1 && r[1].car == 2 && r[2].car == 0);
    // The winner's whole time (" M'SS.mmm"), the others' gaps ("+M'SS.mmm").
    CHECK(r[0].time == race::result_time(race::clock_ms(flow.car(1).finish_units), false));
    CHECK(r[0].time[0] == ' ' && r[1].time[0] == '+' && r[2].time[0] == '+');
    CHECK(r[2].time == race::result_time(race::clock_ms(flow.car(0).finish_units) - race::clock_ms(flow.car(1).finish_units), true));
    // The changed mark is taken once.
    CHECK(board.take_changed(0) && !board.take_changed(0));
    CHECK(race::result_time(184462, false) == " 3'04.462" && race::result_time(491, true) == "+0'00.491");
    // A car a lap down: "+1Lap".
    Field g({3.0f, 1.0f}, 5);
    s.laps = 3;
    race::RaceFlow f2(s, g.cars);
    race::ResultBoard b2;
    b2.begin(2, 0);
    for (int i = 0; i < 5000 && !f2.everyone_finished(); ++i) {
        g.step();
        const auto ev = f2.step(g.cars);
        if (!ev.finished.empty()) b2.finished(f2, ev.finished);
    }
    CHECK(b2.rows()[1].time == "+2Laps");
    // Words given after the rows are made: the running rows take the running word, the finished keep their times.
    race::ResultBoard b3;
    b3.begin(2, 0);
    b3.set_words({"Lap", "Laps", "Running..."});
    CHECK(b3.rows()[0].time == "Running..." && b3.rows()[1].time == "Running...");
    b2.set_words({"Lap", "Laps", "Running..."});
    CHECK(b2.rows()[1].time == "+2Laps");
}

TEST(race_start_motion_curves) {
    race::MotionChannel c;
    c.first = 0;
    c.pieces = {{1, 2, 1, 3}, {3, 3, 2, 3}};
    CHECK(std::fabs(c.at(0) - 0) < 1e-5f && std::fabs(c.at(1) - 3) < 1e-5f);
    CHECK(std::fabs(c.at(0.5f) - 1.5f) < 1e-5f); // controls on the straight: linear
    CHECK(std::fabs(c.at(1.5f) - 3) < 1e-5f && std::fabs(c.at(9) - 3) < 1e-5f);
}

TEST(race_start_motion_disc) {
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    size_t courses = 0;
    for (const auto& disc : test::reference_discs()) {
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile file = course::CourseFile::parse(data);
            const ByteSpan a = file.section(data, race::kSlotStartMotion), b = file.section(data, race::kSlotReplayStartMotion);
            if (!race::CameraMotion::is_motion(a) || !race::CameraMotion::is_motion(b)) continue;
            ++courses;
            const race::CameraMotion start = race::CameraMotion::parse(a), replay = race::CameraMotion::parse(b);
            // The race's: a 7 s clip, then two of a second; the replay's: 7 s and four of a second.
            CHECK(start.clips.size() == 3 && replay.clips.size() == 5);
            if (start.clips.size() != 3) continue;
            CHECK(start.clips[0].name.rfind("start_jingle", 0) == 0 && start.clips[1].name == "start_countdown_B1" && start.clips[2].name == "start_countdown_A1");
            CHECK(std::fabs(start.clips[0].length - 7) < 0.01f);
            float sum = 0;
            for (const race::MotionClip& c : start.clips) {
                sum += c.length;
                CHECK(c.channels.size() == 10);
                const race::MotionPose p = race::motion_pose(c, c.length * 0.5f);
                const float up = std::sqrt(p.up.x * p.up.x + p.up.y * p.up.y + p.up.z * p.up.z);
                CHECK(std::fabs(up - 1) < 0.05f && p.fov > 0.2f && p.fov < 1.6f);
            }
            CHECK(std::fabs(sum - start.total) < 0.01f);
            // The camera: 9 s of a 10 s hold; the long clip at the grid, then the two short ones.
            race::StartCamera cam;
            race::CarState car;
            car.forward = {0, 0, 1};
            course::Runway::Place grid;
            cam.begin(&start, false, 600, grid, car);
            int steps = 0, clips[3] = {};
            race::ViewPose pose;
            while (cam.active()) {
                CHECK(cam.pose(pose));
                ++clips[std::clamp(cam.clip(), 0, 2)];
                cam.step(), ++steps;
            }
            CHECK(steps == 540 && std::abs(clips[0] - 420) <= 1 && clips[1] == 60 && std::abs(clips[2] - 60) <= 1);
            // The replay's: every clip, the long one too, at the followed car, wherever start place 0 is.
            race::StartCamera at_car, away;
            course::Runway::Place far;
            far.pos = {300, 0, -200}, far.heading = 1.0f;
            at_car.begin(&replay, true, 600, grid, car), away.begin(&replay, true, 600, far, car);
            steps = 0;
            race::ViewPose p1, p2;
            while (at_car.active()) {
                CHECK(at_car.pose(p1) && away.pose(p2));
                CHECK(std::fabs(p1.eye.x - p2.eye.x) < 1e-3f && std::fabs(p1.eye.y - p2.eye.y) < 1e-3f && std::fabs(p1.eye.z - p2.eye.z) < 1e-3f);
                at_car.step(), away.step(), ++steps;
            }
            CHECK(steps == 660);
            // An 8 s license hold (480 steps): a demonstration runs under replay_start_camera1 (480 + 60 = 540 steps), a live
            // run under start_camera1 (480 - 60 = 420 steps).
            race::StartCamera lic_live, lic_demo;
            lic_live.begin(&start, false, 480, grid, car);
            lic_demo.begin(&replay, true, 480, far, car);
            int live_steps = 0, demo_steps = 0;
            while (lic_live.active()) lic_live.step(), ++live_steps;
            while (lic_demo.active()) lic_demo.step(), ++demo_steps;
            CHECK(live_steps == 420 && demo_steps == 540);
        }
    }
    if (!courses) SKIP("no Gran Turismo 4 disc");
    CHECK(courses >= 20);
}

// --- The race's movies (STRB): the pause menu played with its scripts ---

#include "gt4r/race/pause_suspend.h"
#include "gt4r/race/strobe.h"

TEST(strobe_numeric_arguments) {
    using V = race::StrobePlayer::Value;
    CHECK(V::string("R1").to_int(-1) == -1); // the results movie's points key, not a row
    CHECK(V{}.to_int(-1) == -1);
    CHECK(V::number(std::numeric_limits<double>::infinity()).to_int(-1) == -1);
    CHECK(V::number(std::numeric_limits<double>::quiet_NaN()).to_int(-1) == -1);
    CHECK(V::number(double(std::numeric_limits<int>::max()) + 1).to_int(-1) == -1);
    CHECK(V::number(double(std::numeric_limits<int>::min()) - 1).to_int(-1) == -1);
    CHECK(V::number(0).to_int(-1) == 0);
    CHECK(V::string("3").to_int(-1) == 3);
    CHECK(V::number(-2.75).to_int() == -2);
}

TEST(strobe_pause_movie_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/pause.strb");
        if (!e) continue;
        ++movies;
        auto movie = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(disc->volume().read(*e)));
        CHECK(movie->fps == 30 && movie->width == 640 && movie->height == 480);
        CHECK(movie->sprites.size() >= 20 && !movie->textures.empty() && !movie->fonts.empty());
        CHECK(movie->sprites[0].label("menu_normal") >= 0 && movie->sprites[0].label("CONFIRM") >= 0);
        size_t triangles = 0;
        for (const auto& s : movie->shapes)
            for (const auto& g : s.groups) triangles += g.triangles.size();
        CHECK(triangles > 0 && triangles % 3 == 0);
        // The single race's pause: no retry, no confirmation, the screen settings.
        for (int retry = 0; retry < 3; ++retry) {
            const bool confirm = retry == 2; // (Gran Turismo mode's: EXIT asks first)
            std::vector<std::string> calls;
            std::string exit;
            race::StrobePlayer* self = nullptr;
            auto host = [&](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
                using V = race::StrobePlayer::Value;
                std::string n = name;
                for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
                calls.push_back(n);
                if (n == "RETRYENABLE") return V::number(retry == 1);
                if (n == "SCREENSETTINGENABLE") return V::number(1);
                if (n == "CONFIRMEXIT") return V::number(confirm);
                if (n == "EXIT_MENU" && !args.empty()) exit = args[0].to_string();
                if (n == "NAVIGATEVERTICAL" && self) self->navigate(true, false);
                if (n == "NAVIGATEALL" && self) self->navigate(true, true);
                if (n == "DEFAULTVAL") return V::number(2);
                return V{};
            };
            race::StrobePlayer p(movie, host);
            self = &p;
            p.restart();
            p.advance(10.0f / 30);
            CHECK(p.state() == (retry == 1 ? "MENU_RETRY" : "MENU_NORMAL"));
            CHECK(p.focus() == "DEFAULT");
            const size_t drawn = p.draw_list().size();
            CHECK(drawn > 10);
            // Down to EXIT (the second row), accept: the row's animation, then EXIT_MENU("exit").
            p.key(0x28);
            if (retry == 1) p.key(0x28);
            CHECK(p.focus() != "DEFAULT");
            p.key(0x20);
            // The press switches the rows off (inactivateButton): while the chosen row plays, no
            // other row takes the focus (it would light up), and another press does nothing.
            p.advance(2.0f / 30);
            CHECK(p.focus().empty());
            p.key(0x20);
            p.key(0x26);
            CHECK(p.focus().empty());
            if (confirm) { // "Exit Sure?": its own CONTINUE has the focus, EXIT below it
                for (int i = 0; i < 30; ++i) p.advance(1.0f / 30);
                CHECK(p.state() == "CONFIRM" && exit.empty());
                CHECK(p.focus() == "DEFAULT");
                p.key(0x28);
                CHECK(!p.focus().empty() && p.focus() != "DEFAULT");
                p.key(0x20);
            }
            for (int i = 0; i < 20 && exit.empty(); ++i) p.advance(1.0f / 30);
            CHECK(exit == "exit");
            if (!retry) {
                // Screen Setting: its page, the brightness slider from its stored value, right steps it.
                exit.clear();
                p.restart();
                p.advance(10.0f / 30);
                p.key(0x28), p.key(0x28), p.key(0x20);
                for (int i = 0; i < 20; ++i) p.advance(1.0f / 30);
                CHECK(p.state() == "SCREEN_SETTING");
                CHECK(p.variable("BRIGHTNESS.v").to_number() == 2);
                p.key(0x27);
                CHECK(p.variable("BRIGHTNESS.v").to_number() == 3);
                CHECK(std::find(calls.begin(), calls.end(), "SETVAL") != calls.end());
                // OK (two rows down): back to the menu, whose rows take the focus again.
                p.key(0x28), p.key(0x28), p.key(0x20);
                for (int i = 0; i < 30; ++i) p.advance(1.0f / 30);
                CHECK(p.state() == "MENU_NORMAL");
                CHECK(p.focus() == "DEFAULT");
                p.key(0x28);
                CHECK(!p.focus().empty() && p.focus() != "DEFAULT");
            }
        }
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

// Taps and clicks on the pause's rows (as GT3R's pause takes them): a tap on a row not focused
// focuses it, a tap on the focused row chooses it; a hover focuses; off the rows nothing.
TEST(strobe_pause_movie_taps_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/pause.strb");
        if (!e) continue;
        ++movies;
        auto movie = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(disc->volume().read(*e)));
        std::string exit;
        race::StrobePlayer* self = nullptr;
        auto host = [&](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
            using V = race::StrobePlayer::Value;
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            if (n == "SCREENSETTINGENABLE") return V::number(1);
            if (n == "EXIT_MENU" && !args.empty()) exit = args[0].to_string();
            if (n == "NAVIGATEALL" && self) self->navigate(true, true);
            return V{};
        };
        race::StrobePlayer p(movie, host);
        self = &p;
        p.advance(10.0f / 30);
        CHECK(p.focus() == "DEFAULT");
        float cont[4], exit_box[4];
        CHECK(p.button_box("DEFAULT", cont));
        p.key(0x28); // (EXIT's box: the focused one's)
        const std::string exit_row = p.focus();
        CHECK(p.button_box("", exit_box));
        p.key(0x26);
        // The rows' hit areas: 142 x 20 about their centers, 30 apart (strobe.md "A row").
        CHECK(std::fabs((cont[2] - cont[0]) - 142) < 2 && std::fabs((cont[3] - cont[1]) - 20) < 2);
        CHECK(std::fabs((exit_box[1] + exit_box[3]) / 2 - (cont[1] + cont[3]) / 2 - 30) < 1);
        const float ex = (exit_box[0] + exit_box[2]) / 2, ey = (exit_box[1] + exit_box[3]) / 2;
        CHECK(!p.point(10, 10, true) && p.focus() == "DEFAULT");
        CHECK(p.point(ex, ey, false) && p.focus() == exit_row); // a hover
        CHECK(p.point((cont[0] + cont[2]) / 2, (cont[1] + cont[3]) / 2, true) && p.focus() == "DEFAULT"); // a first tap: the focus
        p.advance(20.0f / 30);
        CHECK(exit.empty());
        CHECK(p.point(ex, ey, true) && p.focus() == exit_row);
        CHECK(p.point(ex, ey, true)); // on the focused row: chosen
        for (int i = 0; i < 20 && exit.empty(); ++i) p.advance(1.0f / 30);
        CHECK(exit == "exit");
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

TEST(pause_suspend_words) {
    CHECK(std::string(race::suspend_word("JP", "SUSPEND")) == "中断セーブ");
    CHECK(std::string(race::suspend_word("TW", "SUSPEND")) == "存檔點");
    CHECK(std::string(race::suspend_word("CN", "SUSPEND")) == "存档点");
    for (const char* language : {"JP", "TW", "CN"})
        for (const char* key : {race::kSuspendQuestion, race::kReplaceQuestion, "CANCEL"}) CHECK(race::suspend_word(language, key) != nullptr);
    CHECK(std::string(race::suspend_word("ES", "SUSPEND")) == "SUSPENDER");
    // Other languages already have their own labels and need no extra disc reads.
    for (const char* language : {"JP", "TW", "CN", "US", "GB"})
        race::read_disc_words([](const std::string&) -> std::optional<Bytes> { CHECK(false); return {}; }, language);
    // A disc with incomplete translations still has localized fallback labels.
    for (const char* language : {"ES", "FR", "DE", "IT"}) CHECK(race::suspend_word(language, race::kSuspendQuestion) && race::suspend_word(language, "CANCEL") && race::suspend_word(language, race::kReplaceQuestion));
    CHECK(!race::suspend_word("US", "SUSPEND") && !race::suspend_word("JP", "EXIT"));
}

// The suspend page's CANCEL and replace question in the words of the disc's own menus, in each language it has.
TEST(pause_suspend_disc_words) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t found = 0;
    for (const auto& disc : test::discs()) {
        const auto read = [&](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = disc->volume().find(path);
            return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
        };
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/pause.strb");
        if (!e) continue;
        const race::StrobeMovie plain = race::StrobeMovie::parse(disc->volume().read(*e));
        for (const char* language : {"ES", "FR", "DE", "IT"}) {
            if (!disc->volume().find("projects/cursor/" + std::string(language) + "/rtext.rt2")) continue;
            const race::DiscWords w = race::read_disc_words(read, language);
            if (!test::spec_ii(*disc)) CHECK(!w.cancel.empty() && w.cancel != "CANCEL" && !w.replace.empty() && w.replace.back() == '?');
            const auto made = race::with_suspend_row(plain, race::kReplaceQuestion, language, w);
            CHECK(made.has_value());
            if (!made) continue;
            const std::string cancel = w.cancel.empty() ? race::suspend_word(language, "CANCEL") : w.cancel;
            const std::string replace = w.replace.empty() ? race::suspend_word(language, race::kReplaceQuestion) : w.replace;
            for (const std::string& words : {cancel, replace, std::string(race::suspend_word(language, "SUSPEND"))})
                CHECK(std::any_of(made->texts.begin(), made->texts.end(), [&](const auto& field) { return field.text == words; }));
            ++found;
        }
        const race::DiscWords english = race::read_disc_words(read, "GB");
        CHECK(english.cancel.empty() && english.replace.empty());
    }
    if (!found) SKIP("no disc with these languages");
}

// Ours: SUSPEND above EXIT in the pause menu, its question's OK and CANCEL; the other rows as they were.
TEST(strobe_pause_suspend_row_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/pause.strb");
        if (!e) continue;
        ++movies;
        const race::StrobeMovie plain = race::StrobeMovie::parse(disc->volume().read(*e));
        auto made = race::with_suspend_row(plain, "Suspend and Exit?");
        CHECK(made.has_value());
        if (!made) continue;
        // A label drawn as a picture has no text to replace. The original
        // confirmation buttons must never acquire a suspension action.
        const int confirm = plain.sprites[0].label("CONFIRM");
        int buttons = 0;
        for (const auto& t : plain.sprites[0].tracks) {
            if (t.first < confirm || t.kind != race::StrobeMovie::kSprite) continue;
            auto graphical = plain;
            graphical.sprites.at(t.index).tracks.clear();
            CHECK(!race::with_suspend_row(graphical, race::kSuspendQuestion));
            ++buttons;
        }
        CHECK(buttons == 2);
        const auto japanese = race::with_suspend_row(plain, race::kReplaceQuestion, "JP");
        CHECK(japanese.has_value());
        if (japanese) {
            for (const char* key : {"SUSPEND", race::kReplaceQuestion, "CANCEL"})
                CHECK(std::any_of(japanese->texts.begin(), japanese->texts.end(), [&](const auto& field) {
                    return field.text == race::suspend_word("JP", key);
                }));
        }
        auto movie = std::make_shared<const race::StrobeMovie>(std::move(*made));
        for (int menu = 0; menu < 4; ++menu) { // (retry, screen settings)
            const bool retry = menu & 1, settings = menu & 2;
            std::string result;
            race::StrobePlayer* self = nullptr;
            auto host = [&](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
                using V = race::StrobePlayer::Value;
                std::string n = name;
                for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
                if (n == "RETRYENABLE") return V::number(retry);
                if (n == "SCREENSETTINGENABLE") return V::number(settings);
                if (n == "CONFIRMEXIT") return V::number(1);
                if (n == "EXIT_MENU" && !args.empty()) result = args[0].to_string();
                if (n == "NAVIGATEALL" && self) self->navigate(true, true);
                return V{};
            };
            race::StrobePlayer p(movie, host);
            self = &p;
            const auto wait = [&](int frames) { for (int i = 0; i < frames; ++i) p.advance(1.0f / 30); };
            const auto down = [&](int n) { for (int i = 0; i < n; ++i) p.key(0x28); };
            const auto shows = [&](const char* words) {
                for (const auto& d : p.draw_list())
                    if (d.text && d.words == words) return true;
                return false;
            };
            const auto y = [&] { float b[4] = {}; CHECK(p.button_box("", b)); return (b[1] + b[3]) / 2; };
            p.restart();
            wait(10);
            const std::string first = p.state();
            CHECK(first == (retry ? settings ? "MENU_RETRY" : "MENU_NO_SCREEN" : settings ? "MENU_NORMAL" : "MENU_NO_SCREEN_NO_RETRY"));
            CHECK(shows("SUSPEND") && shows("EXIT") && p.focus() == "DEFAULT");
            // The rows 30 apart, and round to the first.
            const int rows = 3 + retry + settings;
            const float top = y();
            for (int i = 1; i < rows; ++i) {
                down(1);
                CHECK(std::fabs(y() - top - 30 * float(i)) < 1);
            }
            down(1);
            CHECK(p.focus() == "DEFAULT");
            // SUSPEND asks; CANCEL is back in the same menu, OK suspends.
            down(1 + retry), p.key(0x20), wait(30);
            CHECK(p.state() == race::kSuspendPage && shows("Suspend and Exit?") && shows("OK") && shows("CANCEL"));
            CHECK(result.empty() && p.focus() == "DEFAULT");
            down(1), p.key(0x20), wait(30);
            CHECK(p.state() == first && result.empty() && p.focus() == "DEFAULT");
            down(1 + retry), p.key(0x20), wait(30);
            p.key(0x20), wait(20);
            CHECK(result == "suspend");
            // EXIT, a row lower, still asks its own question.
            result.clear(), p.restart(), wait(10);
            down(2 + retry), p.key(0x20), wait(30);
            CHECK(p.state() == "CONFIRM" && shows("EXIT") && !shows("CANCEL") && result.empty());
            down(1), p.key(0x20), wait(20);
            CHECK(result == "exit");
        }
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

// The pause rows' words: their fields' whole boxes in whole units, no margin inside (the program's 0x479CA0), the box's
// top 10.9 above the row's center (strobe.md "A row": y -10.9 .. 12.7), its middle across on the row's.
TEST(strobe_pause_row_text_boxes_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/pause.strb");
        if (!e) continue;
        ++movies;
        auto movie = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(disc->volume().read(*e)));
        auto host = [&](const std::string& name, const std::vector<race::StrobePlayer::Value>&) {
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            return n == "SCREENSETTINGENABLE" ? race::StrobePlayer::Value::number(1) : race::StrobePlayer::Value{};
        };
        race::StrobePlayer p(movie, host);
        p.advance(20.0f / 30);
        float row[4];
        CHECK(p.button_box("DEFAULT", row));
        const float cx = (row[0] + row[2]) / 2, cy = (row[1] + row[3]) / 2;
        size_t rows = 0;
        for (const race::StrobePlayer::Draw& d : p.draw_list()) {
            if (!d.text) continue;
            const std::array<float, 4> b = race::text_field_box(d);
            for (float v : b) CHECK(v == std::trunc(v));
            if (std::fabs(b[1] + 10.9f - cy) > 1.5f) continue; // (the CONTINUE row's)
            ++rows;
            CHECK(b[1] == std::trunc(cy - 10.9f));
            CHECK(std::fabs(b[0] + b[2] / 2 - cx) <= 1);
            CHECK(std::fabs(b[3] - 23) <= 1); // (-10.9 .. 12.7)
        }
        CHECK(rows >= 1);
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

// The PIT STOP menu: its rows from OK (DEFAULT) down, round to OK; a press on OK switches the
// menu off (no row has the focus while its row plays, a second press does nothing) and makes the
// choice (EXIT) once. The choice comes back row by row before EXIT (RETURNVAL), each row by its
// number from the top (0 front tires .. 3 driving mode), not by the name DEFAULTVAL asks with.
TEST(strobe_pit_menu_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/pitmenu.strb");
        if (!e) continue;
        ++movies;
        auto movie = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(disc->volume().read(*e)));
        int exits = 0;
        std::vector<std::string> defaults, returned;
        auto host = [&](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
            using V = race::StrobePlayer::Value;
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            if (n == "NITEM") return V::number(2);
            if (n == "DEFAULTVAL") return defaults.push_back(args.empty() ? std::string() : args[0].to_string()), V::number(0);
            if (n == "RETURNVAL" && !args.empty()) returned.push_back(args[0].to_string());
            if (n == "ITEM") return V::string("x");
            if (n == "EXIT") ++exits;
            return V{};
        };
        race::StrobePlayer p(movie, host);
        p.navigate(true, false);
        p.advance(20.0f / 30);
        CHECK(p.focus() == "DEFAULT");
        // The Japanese movie goes straight from refuelling to OK, without the driving mode row.
        std::vector<std::string> rows{"FTIRE", "RTIRE", "FEED"};
        if (disc->info().serial != "SCPS_170.01") rows.push_back("DMODE");
        for (const std::string& row : rows) {
            p.key(0x28);
            CHECK(p.focus() == row);
        }
        p.key(0x28);
        CHECK(p.focus() == "DEFAULT");
        // A tap on a row focuses it (its button's hit area), on the focused one chooses it.
        float feed[4], ok[4];
        CHECK(p.button_box("FEED", feed) && p.button_box("DEFAULT", ok));
        CHECK(p.point((feed[0] + feed[2]) / 2, (feed[1] + feed[3]) / 2, true) && p.focus() == "FEED");
        CHECK(p.point((ok[0] + ok[2]) / 2, (ok[1] + ok[3]) / 2, true) && p.focus() == "DEFAULT" && exits == 0);
        p.key(0x20);
        p.advance(2.0f / 30);
        CHECK(p.focus().empty());
        p.key(0x20);
        for (int k = 0; k < 30; ++k) p.advance(1.0f / 30);
        CHECK(exits == 1);
        CHECK(defaults == rows);
        CHECK(returned.size() == rows.size());
        for (size_t i = 0; i < returned.size(); ++i) CHECK(returned[i] == std::to_string(i));
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

TEST(strobe_result_movie_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/result.strb");
        if (!e) continue;
        ++movies;
        auto movie = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(disc->volume().read(*e)));
        bool exit = false;
        // Six rows; the first three finished.
        auto host = [&](const std::string& name, const std::vector<race::StrobePlayer::Value>& args) {
            using V = race::StrobePlayer::Value;
            std::string n = name;
            for (char& c : n) c = char(std::toupper(static_cast<unsigned char>(c)));
            const int i = args.empty() ? -1 : args[0].to_int(-1);
            if (n == "CB_ISVISIBLE") return V::boolean(i >= 0 && i < 6);
            if (n == "CB_STABLE") return V::boolean(i >= 0 && i < 3);
            if (n == "CB_PLAYERRANK") return V::number(1);
            if (n == "CB_GETNAME") return V::string("Car " + std::to_string(i + 1));
            if (n == "CB_GETTIME") return V::string("1'0" + std::to_string(i) + ".000");
            if (n == "CB_ENABLEEXIT") return V::number(1);
            if (n == "CB_RACEEXIT") exit = true;
            return V::number(0);
        };
        // The page as the program puts it up (at frame 0): the root waits there for its sprite 1 (40 frames at 12 a second),
        // so for its first 3 s no row and no title is drawn (the race display's FINISH is seen); then the rows.
        race::StrobePlayer p(movie, host);
        CHECK(movie->fps > 11.9f && movie->fps < 12.1f);
        p.advance(3.0f);
        CHECK(p.frame() == 0);
        for (const race::StrobePlayer::Draw& d : p.draw_list()) CHECK(!d.text && d.external.empty());
        p.advance(2.5f);
        CHECK(p.frame() > 0);
        std::vector<std::string> words;
        for (const race::StrobePlayer::Draw& d : p.draw_list())
            if (d.text) words.push_back(d.words);
        if (std::getenv("GT4R_TEST_VERBOSE")) {
            for (const std::string& w : words) std::printf("  text [%s]\n", w.c_str());
        }
        CHECK(std::find(words.begin(), words.end(), "Car 1") != words.end());
        CHECK(std::find(words.begin(), words.end(), "1'02.000") != words.end());
        CHECK(std::find(words.begin(), words.end(), "Car 5") == words.end()); // not finished: its row not filled
        // The car icons are the program's pictures (kind 7), one per visible row, not shapes.
        size_t icons = 0;
        for (const race::StrobePlayer::Draw& d : p.draw_list())
            if (d.external.rfind("_EXT_CARICON", 0) == 0) ++icons;
        CHECK(icons == 6);
        // Drawn between frames: while the rows come on, a 60 Hz display shows a new picture more often than the
        // movie's 12 frames a second, on the same frames as the stepped player.
        {
            race::StrobePlayer stepped(movie, host), smooth(movie, host);
            smooth.smooth(true);
            stepped.advance(3.3f), smooth.advance(3.3f);
            auto look = [](const race::StrobePlayer& q) {
                std::string s;
                for (const race::StrobePlayer::Draw& d : q.draw_list()) {
                    char b[160];
                    std::snprintf(b, sizeof b, "%.2f %.2f %.2f %.2f %.1f %.1f %.3f|", d.m[0], d.m[1], d.m[2], d.m[3], d.m[4], d.m[5], d.mul[3]);
                    s += b;
                }
                return s;
            };
            int changes_stepped = 0, changes_smooth = 0;
            std::string was_stepped = look(stepped), was_smooth = look(smooth);
            for (int i = 0; i < 60; ++i) {
                stepped.advance(1.0f / 60), smooth.advance(1.0f / 60);
                CHECK(stepped.frame() == smooth.frame());
                const std::string a = look(stepped), b = look(smooth);
                changes_stepped += a != was_stepped, changes_smooth += b != was_smooth;
                was_stepped = a, was_smooth = b;
            }
            if (std::getenv("GT4R_TEST_VERBOSE")) std::printf("  pictures in 1 s: stepped %d, smooth %d\n", changes_stepped, changes_smooth);
            CHECK(changes_stepped <= 13);
            CHECK(changes_smooth > changes_stepped * 2);
        }
        // Accept leaves the page.
        p.key(0x20);
        for (int i = 0; i < 90 && !exit; ++i) p.advance(1.0f / 30);
        CHECK(exit);

        // Only the first championship race exits from Drivers Point. Later races have the movie's own fade after Point Ranking.
        for (bool first : {true, false}) {
            exit = false;
            bool points = false, ranking = false;
            race::StrobePlayer championship(movie, [&](const std::string& name, const auto& args) {
                using V = race::StrobePlayer::Value;
                if (name == "isChampionship") return V::boolean(true);
                if (name == "isStage1") return V::boolean(first);
                if (name == "toPointDisp") points = true;
                if (name == "toPointRankingPhase") ranking = true;
                return host(name, args);
            });
            championship.advance(6);
            championship.key(0x20);
            championship.advance(2);
            CHECK(points && !ranking && !exit);
            championship.key(0x20);
            for (int i = 0; i < 240 && !exit; ++i) championship.advance(1.0f / movie->fps);
            CHECK(exit == first && ranking == !first);
            if (!first) {
                championship.key(0x20);
                for (int i = 0; i < 20 && !exit; ++i) championship.advance(1.0f / movie->fps);
            }
            CHECK(exit && championship.frame() == (first ? 66 : 141));
        }
        // The pages a bigger field's places are shown on in turn (race::kResultPages): each stops where the table has it, asks its
        // rows from there when put back to its first frame, and goes on with the button.
        for (bool championship : {false, true}) {
            exit = false;
            std::set<int> asked;
            race::StrobePlayer pages(movie, [&](const std::string& name, const auto& args) {
                using V = race::StrobePlayer::Value;
                if (name == "isChampionship") return V::boolean(championship);
                if (name == "isStage1") return V::boolean(false);
                if (name == "cb_stable" || name == "getPoint") asked.insert(args.empty() ? -1 : name == "getPoint" ? std::atoi(args[0].to_string().c_str() + 1) - 1 : args[0].to_int(-1));
                return host(name, args);
            });
            for (const race::ResultPage& page : championship ? std::span(race::kResultPages).subspan(1) : std::span(race::kResultPages).first(1)) {
                // (it waits there some 10 s, then goes on by itself; from the times to the ranking some 22 s)
                for (int i = 0; i < 60 * 30 && pages.frame() != page.wait; ++i) pages.advance(1.0f / 60);
                CHECK(pages.frame() == page.wait && !exit);
                asked.clear();
                pages.go_to(page.rows), pages.play();
                pages.advance(3);
                CHECK(pages.frame() == page.wait && asked.size() == 6);
                pages.key(0x20);
            }
            pages.advance(3);
            CHECK(exit);
        }
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

TEST(quick_race_start_choice) {
    using race::StartChoice;
    for (auto choice : {StartChoice::Default, StartChoice::Standing, StartChoice::Rolling})
        CHECK(race::start_choice(race::start_key(choice)) == choice);
    CHECK(race::start_choice("") == StartChoice::Default);
    CHECK(race::start_choice("invalid") == StartChoice::Default);
    race::CourseStart course;
    CHECK(course.can_choose_start());
    course.way = 1;
    CHECK(!course.can_choose_start());
    course.way = 2;
    CHECK(!course.can_choose_start());
}

TEST(race_course_start_disc) {
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    CHECK(race::start_code_digit("1ff0", 0) == 1 && race::start_code_digit("1ff0", 1) == 15 && race::start_code_digit("x", 0) == -1);
    size_t ran = 0;
    for (const auto& disc : test::reference_discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume* vol = &disc->volume();
        db::SpecDb sdb(
            [vol](const std::string& path) -> std::optional<Bytes> {
                const gt3r::Volume::Entry* e = vol->find(path);
                return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
            },
            [vol](const std::string& dir) { return vol->list_dir(dir); });
        // The original's arcade races: Tsukuba and Route 5 start rolling at 50 mph, Grand Canyon from a
        // standing count.
        const race::CourseStart ts = race::course_start(sdb, "tsukuba"), r5 = race::course_start(sdb, "route5"), gc = race::course_start(sdb, "grandcanyon");
        CHECK(ts.known && ts.rolling && ts.code == "1ff0");
        CHECK(r5.known && r5.rolling);
        CHECK(ts.can_choose_start() && gc.can_choose_start());
        CHECK(!race::race_start_override(sdb, "sample_entry_6"));
        CHECK(race::race_start_override(sdb, "sample_entry_6", race::StartChoice::Standing) == race::StartType::Ten);
        CHECK(race::race_start_override(sdb, "sample_entry_6", race::StartChoice::Rolling) == race::StartType::Rolling);
        CHECK(gc.known && !gc.rolling && gc.code == "0000");
        CHECK(std::fabs(ts.speed() * 2.23694f - 49.7f) < 0.1f); // 80 km/h
        CHECK(!race::course_start(sdb, "no_such_course").known);
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

TEST(race_picture_settings) {
    race::PictureSettings p;
    CHECK(p.v[0] == 3 && p.v[1] == 0 && p.v[2] == 0 && p.v[3] == 0);
    // Brightness +3: a gamma of 2^0.3 on every channel.
    race::PictureSettings::Correction c = p.correction();
    CHECK(std::fabs(c.gamma[1] - std::pow(2.0f, 0.3f)) < 1e-5f && c.gamma[0] == c.gamma[1] && c.gamma[2] == c.gamma[1]);
    CHECK(c.contrast == 1 && c.saturation == 1);
    auto g = p.grade();
    // GT4's own tables (PostGrade::own_table): level i of 255 to trunc(255 t^(1 / gamma)).
    CHECK(g.on && g.own_table && g.white == 1 && g.black == 0);
    CHECK(g.table == race::correction_levels(c.gamma, 0, 1, 255));
    CHECK(g.table[128][1] == u8(int(255 * std::pow(128.0f / 255, 1 / std::pow(2.0f, 0.3f)))) && g.table[128][1] > 128 && g.table[255][1] == 255);
    // All zero: no correction.
    race::PictureSettings z{race::PictureSettings::kReplayDefault};
    CHECK(!z.grade().on);
    // Balance +5: 6500 K; red down, blue up by 0.1. Contrast +5: the term 0.7. Saturation -5: 0.5.
    race::PictureSettings q;
    q.v = {0, 5, -5, 5};
    c = q.correction();
    CHECK(std::fabs(c.gamma[0] - 0.9f) < 1e-5f && std::fabs(c.gamma[2] - 1.1f) < 1e-5f);
    CHECK(std::fabs(c.contrast - 0.7f) < 1e-5f && std::fabs(c.saturation - 0.5f) < 1e-5f);
    g = q.grade();
    CHECK(g.own_table && g.black == 0 && std::fabs(g.white - 0.7f) < 1e-5f && g.table == race::correction_levels(c.gamma, 0, c.contrast, 255));
    CHECK(g.table[100][0] < g.table[100][1] && g.table[100][1] < g.table[100][2] && g.table[179][1] == 255); // (white at 0.7 of 255)
    // The program's numbers bit for bit (0x3EFDF0 in the interpreter: gt4r_diff grade): its pow gives 2^0.5 four steps under
    // the nearest float, its white level 0.7 one over.
    race::PictureSettings h;
    h.v = {5, 5, 0, 0};
    c = h.correction();
    u32 gb, wb;
    std::memcpy(&gb, &c.gamma[1], 4), std::memcpy(&wb, &c.contrast, 4);
    CHECK(gb == 0x3FB504EFu && wb == 0x3F333334u);
    // Brightness 0 with a balance: green through a gamma of 1, the plain levels' (as it is or one under).
    q.v = {0, 0, 0, 5};
    g = q.grade();
    const float plain[3] = {1, 1, 1};
    const auto id = race::correction_levels(plain, 0, 1, 255);
    int same = 0;
    for (size_t i = 0; i < 256; ++i) same += g.table[i][1] == id[i][1];
    CHECK(g.on && same == 256 && g.table[35][1] == 34);
}

TEST(replay_camera_springs) {
    // A spring settles on its target; the lens spring may fall 150 degrees a second, rise 100.
    race::CameraSpring s{100, 20, 0, -150, 100};
    s.reset(30);
    for (int i = 0; i < 600; ++i) s.step(10);
    CHECK(std::fabs(s.x - 10) < 1e-3f);
    // The slew: the wanted value moves at most 2 a second.
    race::CameraSpring o{70, 20, 2, -150, 150};
    o.reset(0);
    o.step(1);
    CHECK(std::fabs(o.want - 2.0f / 60) < 1e-6f);
    // The aim damper: starts on its target, follows a turning target a frame behind, wraps at 360.
    race::AimDamper d;
    d.reset(350, 7);
    CHECK(d.value() == 350);
    float target = 350;
    for (int i = 0; i < 240; ++i) {
        target = std::fmod(target + 0.5f, 360.0f);
        d.step(target, 2.0f); // follow over 1: no noise
    }
    float err = std::fabs(d.value() - target);
    err = std::min(err, 360 - err);
    CHECK(err < 1.0f);
    // A follow of 0 holds the aim where it is.
    race::AimDamper h;
    h.reset(100, 3);
    for (int i = 0; i < 60; ++i) h.step(140, 0.0f);
    CHECK(std::fabs(h.value() - 100) < 1e-3f);
}

TEST(race_replay_file) {
    race::ReplayFile f;
    f.course = "tsukuba", f.sequence = "single_race", f.race = "", f.laps = 2;
    f.cars = {{"_117_coupe_68", 3}, {"nsx_r_02", 0}};
    f.other.emplace_back(race::ReplayFile::kWorldRecord, Bytes{1, 2, 3, 4});
    const Bytes b = f.encode();
    CHECK(race::ReplayFile::is_replay(b));
    CHECK(std::string(reinterpret_cast<const char*>(b.data()), 8) == "GT4RRPL2");
    const race::ReplayFile g = race::ReplayFile::decode(b);
    CHECK(g.course == "tsukuba" && g.sequence == "single_race" && g.laps == 2 && g.cars.size() == 2 && g.cars[0].paint == 3 && g.cars[1].label == "nsx_r_02");
    CHECK(g.world_record() && *g.world_record() == (Bytes{1, 2, 3, 4}) && !g.recording());
    // A cut file.
    bool threw = false;
    try {
        race::ReplayFile::decode(ByteSpan(b).first(b.size() / 2));
    } catch (const std::exception&) {
        threw = true;
    }
    CHECK(threw);
    // A file of the states' layout: known as a replay, refused as too old.
    Bytes old = b;
    old[7] = '1';
    CHECK(race::ReplayFile::is_replay(old));
    bool too_old = false;
    try {
        race::ReplayFile::decode(old);
    } catch (const race::ReplayTooOld&) {
        too_old = true;
    }
    CHECK(too_old);
}

// A replay's first bytes (ReplayFile::decode_start) say what the whole file does: for every way a file tells its game, and for cut
// and changed files, where they never say what the whole file denies.
TEST(race_replay_file_start) {
    u32 seed = 1;
    const auto random = [&seed] { return seed = seed * 1664525 + 1013904223, seed >> 8; };
    const auto says = [](const race::ReplayFile& a, const race::ReplayFile& b) {
        return a.course == b.course && a.sequence == b.sequence && a.race == b.race && a.laps == b.laps && a.game == b.game && a.title == b.title && a.mode == b.mode &&
               a.submode == b.submode && a.time_ms == b.time_ms && a.bspec == b.bspec && a.of_prologue() == b.of_prologue() && a.cars.size() == b.cars.size() &&
               std::equal(a.cars.begin(), a.cars.end(), b.cars.begin(), [](const auto& x, const auto& y) { return x.label == y.label && x.paint == y.paint; });
    };
    // 0 the start says what the whole file does, 1 it leaves it to the whole file, 2 both refuse it, 3 only the whole file refuses it (damaged further on), 4 they differ.
    const auto compare = [&says](const Bytes& file) {
        std::optional<race::ReplayFile> start, whole;
        bool refused = false;
        try {
            start = race::ReplayFile::decode_start(ByteSpan(file).first(std::min(file.size(), race::ReplayFile::kStartBytes)), file.size());
        } catch (const std::exception&) {
            refused = true;
        }
        try {
            whole = race::ReplayFile::decode(file);
        } catch (const std::exception&) {
        }
        if (refused) return whole ? 4 : 2;
        if (!start) return 1;
        return !whole ? 3 : says(*start, *whole) ? 0 : 4;
    };
    int seen[5] = {};
    for (const char* game : {"", race::ReplayFile::kGt4, race::ReplayFile::kPrologue})
        for (const char* title : {"", "A lap"})
            for (const char* mode : {"", "ARCADE_TIME_TRIAL"})
                for (const int sections : {0, 1, 2, 3}) { // (1: the race's record, 2: the program's recording)
                    race::ReplayFile f;
                    f.course = "tsukuba", f.sequence = "single_race", f.race = "am_sunday_0002", f.laps = 5, f.game = game, f.title = title, f.mode = mode;
                    for (u32 i = 0; i < 6; ++i) f.cars.push_back({"nsx_r_0" + std::to_string(i), i});
                    if (sections) for (int i = 0; i < 64 * 64; ++i) f.picture.push_back(random());
                    Bytes record(60000);
                    for (u8& b : record) b = u8(random() % 24);
                    if (sections & 1) f.other.emplace_back(race::ReplayFile::kWorldRecord, record);
                    if (sections & 2) f.other.emplace_back(race::ReplayFile::kRecording, record);
                    const Bytes file = f.encode();
                    // Only the file that may be Prologue's for want of a recording needs more than its first bytes.
                    const bool unsaid = !*game && !*title && *mode && sections;
                    CHECK(compare(file) == (unsaid ? 1 : 0));
                    for (int i = 0; i < 60; ++i) {
                        const Bytes cut(file.begin(), file.begin() + std::ptrdiff_t(random() % file.size()));
                        CHECK(compare(cut) == 2);
                        Bytes changed = file;
                        changed[random() % (i % 2 ? changed.size() : std::min<size_t>(changed.size(), 700))] ^= u8(1 + random() % 255);
                        ++seen[compare(changed)];
                    }
                }
    std::printf("  changed files: %d the same, %d left to the whole file, %d refused, %d damaged further on, %d different\n", seen[0], seen[1], seen[2], seen[3], seen[4]);
    CHECK(seen[4] == 0 && seen[0] && seen[1] && seen[2] && seen[3]);
    // A file of the states' layout, one that is no replay, an empty one.
    Bytes other = race::ReplayFile{}.encode();
    other[7] = '1';
    CHECK(compare(other) == 2);
    other[0] = 'X';
    CHECK(compare(other) == 2 && compare({}) == 2);
}

// A race's log (race/race_log.h): the steps' inputs, only the changed ones written, read back bit for bit with their pad
// frames; the operations between them in their order with their bytes.
TEST(race_log_round_trip) {
    race::LogWriter w;
    race::PadRecord pad;
    for (size_t k = 0; k < pad.bytes.size(); ++k) pad.bytes[k] = u8(k * 7);
    std::vector<std::vector<race::CarInput>> steps;
    for (int s = 0; s < 50; ++s) {
        std::vector<race::CarInput> in(3);
        in[0].steer = float(s % 7) * 0.1f - 0.3f, in[0].throttle = s > 10 ? 1.0f : 0.0f, in[0].shift_up = s == 20;
        in[0].pad = &pad;
        pad.bytes[0] = u8(s / 5);
        in[2].computer = true, in[2].steer_angle = s < 25 ? std::numeric_limits<float>::quiet_NaN() : 0.25f, in[2].shift_lock = 3;
        w.step(in, s < 5, true, u32(s < 5 ? 5 - s : 0));
        steps.push_back(in);
        if (s == 30) {
            race::ByteWriter b;
            b.s32v(1), b.s32v(-4);
            w.op(race::LogOp::SetCrossings, b);
        }
    }
    CHECK(w.steps() == 50);
    race::LogReader r(w.bytes());
    int s = 0, crossings = 0;
    pad.bytes[0] = 0;
    while (!r.done()) {
        race::ByteReader p;
        const race::LogOp op = r.next(p);
        if (op == race::LogOp::SetCrossings) {
            CHECK(s == 31 && p.s32v() == 1 && p.s32v() == -4);
            ++crossings;
            continue;
        }
        CHECK(op == race::LogOp::Step);
        const race::LoggedStep& st = r.step(p);
        CHECK(st.inputs.size() == 3 && st.hold == (s < 5) && st.player_by_computer && st.hold_left == u32(s < 5 ? 5 - s : 0));
        CHECK(st.inputs[0].steer == steps[size_t(s)][0].steer && st.inputs[0].throttle == steps[size_t(s)][0].throttle);
        CHECK(st.inputs[0].shift_up == (s == 20) && st.inputs[0].pad && st.inputs[0].pad->bytes[0] == u8(s / 5) && st.inputs[0].pad->bytes[5] == 35);
        CHECK(!st.inputs[1].pad && st.inputs[1].throttle == 0 && !st.inputs[1].computer);
        CHECK(st.inputs[2].computer && st.inputs[2].shift_lock == 3 && (s < 25 ? std::isnan(st.inputs[2].steer_angle) : st.inputs[2].steer_angle == 0.25f));
        ++s;
    }
    CHECK(s == 50 && crossings == 1);
    // Unchanged inputs are not written again: a log of a still race is a few bytes a step.
    race::LogWriter still;
    std::vector<race::CarInput> none(6);
    for (int k = 0; k < 100; ++k) still.step(none, false, true, 0);
    CHECK(still.bytes().size() < 100 * 16);
    // A cut log.
    bool threw = false;
    try {
        race::LogReader cut(ByteSpan(w.bytes()).first(w.bytes().size() - 3));
        race::ByteReader p;
        while (!cut.done())
            if (cut.next(p) == race::LogOp::Step) cut.step(p);
    } catch (const FormatError&) {
        threw = true;
    }
    CHECK(threw);
}

// A saved replay's start, read back from its log: the hold's whole length from its first step, else a start on the move by the
// conductor, with the step the player's car was let go in.
TEST(race_replay_start_from_log) {
    // `hold` steps of hold as the race logs them (the step's count already taken), then the race; the player's car let go after
    // step `released` (0: never), another car before it.
    const auto log = [](int hold, int released) {
        race::LogWriter w;
        const std::vector<race::CarInput> in(2);
        const auto release = [&](int car) {
            race::ByteWriter b;
            b.s32v(car);
            w.op(race::LogOp::ReleaseStart, b);
        };
        for (int k = 1; k <= 700; ++k) {
            const int left = std::max(0, hold - k + 1); // (RaceFlow::hold_left before the step)
            w.step(in, left > 1, true, u32(std::max(0, left - 1)));
            if (k == released - 1) release(1);
            if (k == released) release(0);
        }
        return w.bytes();
    };
    using race::Conductor;
    using race::StartType;
    CHECK(race::replay_start(log(600, 0), Conductor::Other, 0, 0).type == StartType::Ten);
    CHECK(race::replay_start(log(480, 0), Conductor::License, 0, 0).type == StartType::Eight);
    CHECK(race::replay_start(log(500, 0), Conductor::Other, 0, 0, 50).type == StartType::Ten); // (a recording of 50 steps a second)
    CHECK(race::replay_start(log(400, 0), Conductor::Other, 0, 0, 50).type == StartType::Eight);
    const race::ReplayStart given = race::replay_start(log(420, 0), Conductor::Other, 0, 0);
    CHECK(given.type == StartType::Given && given.seconds == 7);
    const race::ReplayStart rolling = race::replay_start(log(0, 300), Conductor::Other, 22, 0);
    CHECK(rolling.type == StartType::Rolling && rolling.release_step == 300 && rolling.hand_over_step == -1);
    const race::ReplayStart free = race::replay_start(log(0, 180), Conductor::Other, 22, 3);
    CHECK(free.type == StartType::Rolling && free.hand_over_step == 180);
    const race::ReplayStart moving = race::replay_start(log(0, 120), Conductor::Mission, 22, 0);
    CHECK(moving.type == StartType::Moving && moving.release_step == 120);
    CHECK(race::replay_start(log(0, 0), Conductor::Other, 0, 0).type == StartType::None);
    CHECK(race::replay_start(log(0, 0), Conductor::Other, 22, 6).type == StartType::None); // (a pit start)
    CHECK(race::replay_start({}, Conductor::Other, 0, 0).type == StartType::None);
}

TEST(race_gadgets_disc) {
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0, courses = 0, placed = 0;
    for (const auto& disc : test::reference_discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile file = course::CourseFile::parse(data);
            const race::Gadgets g = race::Gadgets::parse(file.section(data, course::kSlotGadgets), file.section(data, course::kSlotRunway));
            ++courses, placed += g.placements.size();
            for (const race::Gadgets::Placement& p : g.placements) CHECK(p.kind >= 0 && size_t(p.kind) < std::max<size_t>(g.kinds.size(), 1));
            // Every course with gadgets has their models, where the header's +0x10 says.
            if (!g.kinds.empty() && !g.placements.empty()) CHECK(!g.models.empty());
            if (e.path == "crs/testcourse_100m") {
                // The stopping box's row of cones: one kind, its models at +0xC0 (after the single kind).
                CHECK(g.kinds.size() == 1 && g.placements.size() == 12 && !g.models.empty());
            }
            if (e.path == "crs/tsukuba") {
                // Tsukuba: 18 cones along its pit lane's ends; six kinds, the cone's a five-point hull.
                CHECK(g.kinds.size() == 6 && g.placements.size() == 18);
                CHECK(g.kinds[5].hull_points == 5 && std::fabs(g.kinds[5].radius - 0.593f) < 1e-3f && g.kinds[5].mass == 15);
                CHECK(g.placements[0].kind == 5 && std::fabs(g.placements[0].position.x + 243.2f) < 0.1f);
                CHECK(!g.models.empty());
                ++ran;
            }
        }
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
    CHECK(courses > 100 && placed > 18);
}

TEST(race_next_license_test) {
    // NEXT_RACE in the license sequence (0x10FCD0): the next number, the coffee break test after test 8,
    // the license's test 9 after its coffee break test, none after test 16.
    CHECK(menu::next_license_test("l0b0001") == "l0b0002");
    CHECK(menu::next_license_test("usl0a0015") == "usl0a0016");
    CHECK(menu::next_license_test("l0b0016").empty());
    CHECK(menu::next_license_test("l0b0008") == "l0c0001");
    CHECK(menu::next_license_test("lia0008") == "l0c0004");
    CHECK(menu::next_license_test("usl0s0008") == "usl0c0005");
    CHECK(menu::next_license_test("l0c0003") == "lib0009");
    CHECK(menu::next_license_test("l0c0005") == "l0s0009");
    CHECK(menu::next_license_test("l0c0006").empty());
    CHECK(menu::next_license_test("am_sunday_0001").empty());
    CHECK(menu::next_license_test("usl0m0025").empty()); // a mission
}

TEST(race_frame_blend) {
    // A frame between two steps: the car halfway, its axes square; the camera halfway, a cut not blended.
    race::CarState a, b;
    a.position = {0, 0, 0}, b.position = {2, 0, 4};
    const float c = std::cos(0.2f), s = std::sin(0.2f);
    b.forward = {s, 0, c}, b.right = {c, 0, -s};
    a.wheels[0].spin = 1, b.wheels[0].spin = 3;
    const race::CarState m = race::blend_states(a, b, 0.5f);
    CHECK(std::fabs(m.position.x - 1) < 1e-5f && std::fabs(m.position.z - 2) < 1e-5f && std::fabs(m.wheels[0].spin - 2) < 1e-5f);
    CHECK(std::fabs(m.forward.x * m.forward.x + m.forward.z * m.forward.z - 1) < 1e-4f && std::fabs(m.forward.x * m.right.x + m.forward.z * m.right.z) < 1e-4f);
    CHECK(m.right.x > 0.9f && m.up.y > 0.99f);
    race::ViewPose p, q;
    p.view = gt3r::render::Mat4::identity(), q.view = gt3r::render::Mat4::identity();
    p.eye = {0, 1, 0}, q.eye = {1, 1, 0};
    q.view.at(0, 3) = -1; // the eye at x 1
    const race::ViewPose h = race::blend_poses(p, q, 0.5f);
    CHECK(std::fabs(h.eye.x - 0.5f) < 1e-5f && std::fabs(h.view.at(0, 3) + 0.5f) < 1e-5f && std::fabs(h.view.at(0, 0) - 1) < 1e-5f);
    q.eye = {10, 1, 0};
    CHECK(race::blend_poses(p, q, 0.5f).eye.x == 10); // a cut
}

TEST(race_gadget_roof_contact) {
    course::Runway road;
    race::Gadgets g;
    auto& k = g.kinds.emplace_back();
    k.hull_points = 3, k.mass = 1, k.radius = 0.65f;
    k.inertia = {1, 1, 1};
    k.hull = {{0, -0.65f, 0}, {0, 0, 0.2f}, {0.2f, 0, 0}};
    // The low point is on the roof. Subtracting the two centers first rounds the gap up.
    g.placements.push_back({0, {0, 16.6504002f, 0}, {}});
    race::GadgetBodies bodies;
    bodies.reset(g);
    race::GadgetBodies::Car car;
    car.pos.y = 14.5003996f, car.vel.y = 1;
    constexpr float dt = 1.0f / 60;
    bodies.step(g, road, {}, dt);
    const auto start = bodies.bodies();
    CHECK(bodies.step(g, road, {&car, 1}, dt) == 1);
    CHECK(bodies.contacts()[0] == 1 && bodies.impulses()[0] == 1.01f);
    // Installing a checkpoint of the same size must discard the old resting points.
    bodies.set_bodies(start);
    bodies.step(g, road, {}, dt);
    auto shifted = start;
    shifted[0].pos.x = car.pos.x = 20;
    bodies.set_bodies(shifted);
    CHECK(bodies.step(g, road, {&car, 1}, dt) == 1);
    CHECK(bodies.contacts()[0] == 1 && bodies.impulses()[0] == 1.01f);
}

TEST(race_gadget_wall_order) {
    course::Runway road;
    road.wall_vertices = {{{32, 0, 16}, 0}, {{32, 0, 40}, 0xffff}, {{0, 0, 16}, 0}, {{40, 0, 16}, 0xffff}};
    road.index_walls();
    std::vector<u32> scratch;
    // Horizontal wall comes first in grid traversal, vertical wall first in the file.
    const auto both = road.wall_grid.candidates(0, 0, 40, 40, scratch);
    CHECK(both.size() == 2 && both[0] == 0 && both[1] == 1);
    const auto corner = road.wall_grid.candidates(32, 16, 32, 16, scratch);
    CHECK(corner.size() == 2 && corner[0] == 0 && corner[1] == 1);

    // Both walls overlap the moving body. Only the first pushes it, in +x.
    race::Gadgets g;
    auto& k = g.kinds.emplace_back();
    k.hull_points = 1, k.mass = 1, k.radius = 0.5f;
    k.inertia = {1, 1, 1};
    k.hull = {{0, 0, 0}};
    g.placements.push_back({0, {32.25f, 0, 16.25f}, {}});
    for (int pass = 0; pass < 2; ++pass) {
        race::GadgetBodies bodies;
        bodies.reset(g);
        bodies.step(g, road, {}, 1.0f / 60);
        const auto& b = bodies.bodies()[0];
        CHECK(b.pos.x == 32.5f && b.pos.z == 16.25f);
        road.wall_grid = {}; // same contact without the index
    }
}

TEST(race_gadget_bodies_disc) {
    // A car driven through Tsukuba's first cone at 15 m/s knocks it away (into the pit wall beside it);
    // it settles on the floor (the program's rest rule seldom puts a knocked body back to rest: it stays
    // awake, all but still); the cones left alone rest where they stand.
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::reference_discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("crs/tsukuba");
        if (!e) continue;
        const Bytes data = disc->volume().read(*e);
        const course::CourseFile file = course::CourseFile::parse(data);
        const std::optional<course::Runway> road = course::course_road(file, data);
        const race::Gadgets g = race::Gadgets::parse(file.section(data, course::kSlotGadgets), file.section(data, course::kSlotRunway));
        if (!road || g.placements.size() < 2) continue;
        ran = true;
        race::GadgetBodies bodies;
        bodies.reset(g, *road);
        const course::Vec3 cone = g.placements[0].position;
        race::GadgetBodies::Car car;
        car.forward = {1, 0, 0}, car.right = {0, 0, -1}, car.vel = {15, 0, 0};
        // (The car's center half a metre over the cone's foot: the cone stands on the road file's surface.)
        const float h = bodies.bodies()[0].pos.y - 0.11f + 0.5f;
        car.pos = {cone.x - 5, h, cone.z};
        unsigned hits = 0;
        for (int i = 0; i < 60; ++i) {
            hits |= bodies.step(g, *road, std::span<const race::GadgetBodies::Car>(&car, 1), 1.0f / 60);
            car.pos.x += car.vel.x / 60;
        }
        const race::GadgetBodies::Body& b = bodies.bodies()[0];
        CHECK(hits == 1 && bodies.moved());
        CHECK(b.removed || std::hypot(b.pos.x - cone.x, b.pos.z - cone.z) > 0.5f);
        for (int i = 0; i < 600; ++i) bodies.step(g, *road, {}, 1.0f / 60);
        float under = 0;
        const bool found = road->height_at(b.pos.x, b.pos.z, b.pos.y, under);
        CHECK(b.removed || (std::sqrt(b.vel.x * b.vel.x + b.vel.y * b.vel.y + b.vel.z * b.vel.z) < 0.5f && found && std::fabs(b.pos.y - under) < 0.8f));
        const race::GadgetBodies::Body& other = bodies.bodies().back();
        CHECK(!other.awake && std::fabs(other.pos.x - g.placements.back().position.x) < 1e-4f);
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

TEST(race_gadgets_stand_on_the_road_disc) {
    // Set up (0x3E2710), every cone and board stands on the road file's first surface straight down from 1 m above
    // its record, whatever height the record gives: Laguna Seca's two boards placed at 0 drop about 16 m, Tsukuba's
    // pit cones about 1.5 m (the program's bodies in the reference's saved states sit there, within 5 mm).
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::reference_discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        for (const char* name : {"crs/laguna", "crs/tsukuba", "crs/infineon"}) {
            const gt3r::Volume::Entry* e = disc->volume().find(name);
            if (!e) continue;
            const Bytes data = disc->volume().read(*e);
            const course::CourseFile file = course::CourseFile::parse(data);
            const std::optional<course::Runway> road = course::course_road(file, data);
            const race::Gadgets g = race::Gadgets::parse(file.section(data, course::kSlotGadgets), file.section(data, course::kSlotRunway));
            if (!road || g.placements.empty()) continue;
            ran = true;
            race::GadgetBodies bodies;
            bodies.reset(g, *road);
            int on = 0;
            for (size_t i = 0; i < g.placements.size(); ++i) {
                const race::GadgetBodies::Body& b = bodies.bodies()[i];
                const race::Gadgets::Placement& p = g.placements[i];
                float under = 0;
                if (!road->height_at(p.position.x, p.position.z, p.position.y + 1, under)) continue;
                // Hull point 0 (the foot) on the plane there.
                const std::array<float, 9>& r = b.rot;
                const course::Vec3& h0 = g.kinds[size_t(p.kind)].hull[0];
                const float foot = b.pos.y + r[3] * h0.x + r[4] * h0.y + r[5] * h0.z;
                const float plane = -(b.plane[0] * (b.pos.x + r[0] * h0.x + r[1] * h0.y + r[2] * h0.z) + b.plane[2] * (b.pos.z + r[6] * h0.x + r[7] * h0.y + r[8] * h0.z) + b.plane[3]) / b.plane[1];
                on += std::fabs(foot - plane) < 1e-3f && std::fabs(plane - under) < 0.05f;
            }
            std::printf("  %s: %d of %zu gadgets on the road under them\n", name, on, g.placements.size());
            CHECK(on == int(g.placements.size()));
            if (std::string(name) == "crs/laguna" && g.placements.size() == 34)
                CHECK(g.placements[32].position.y == 0 && bodies.bodies()[32].pos.y < -15.5f && bodies.bodies()[32].pos.y > -17);
        }
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

TEST(race_license_stop_box_disc) {
    // B-1's road (the 100 m test course) has its stopping box: triangles flagged bit 2, past the line.
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::reference_discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("crs/testcourse_100m");
        if (!e) continue;
        const Bytes data = disc->volume().read(*e);
        const std::optional<course::Runway> road = course::course_road(course::CourseFile::parse(data), data);
        if (!road) continue;
        ran = true;
        size_t box = 0;
        for (const course::Runway::Triangle& t : road->triangles) box += (t.kind & 4) != 0;
        std::printf("  testcourse_100m: %zu of %zu triangles in the stopping box\n", box, road->triangles.size());
        CHECK(box > 0 && box < road->triangles.size());
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

TEST(race_flow_finish_now) {
    // A run ended by its own rule: finished at the clock, a share of the step in.
    Field f({10.0f}, 5);
    race::FlowSetup fs;
    fs.start = race::StartType::None, fs.laps = 1, fs.lap_length = kLap;
    race::RaceFlow flow(fs, f.cars);
    for (int i = 0; i < 60; ++i) f.step(), flow.step(f.cars);
    flow.finish_now(0, 0.5f);
    CHECK(flow.player_finished() && flow.car(0).finish_units == 60 * race::kClockPerStep - race::kClockPerStep / 2);
}

TEST(strobe_race_monitor_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t movies = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("menu/common/racemonitor.strb");
        if (!e) continue;
        ++movies;
        auto movie = std::make_shared<const race::StrobeMovie>(race::StrobeMovie::parse(disc->volume().read(*e)));
        race::StrobePlayer p(movie, [](const std::string&, const std::vector<race::StrobePlayer::Value>&) { return race::StrobePlayer::Value{}; });
        p.restart();
        // The instances the program fills by name: six rows, the current car, the total, the lap, the pace.
        const std::vector<std::string> tree = p.tree();
        auto has = [&](const std::string& path) {
            for (const std::string& l : tree)
                if (l.rfind(path + "  ", 0) == 0) return true;
            return false;
        };
        for (const char* path : {"BAR1.NAME", "BAR6.DIFF", "BAR3.GRID", "CURRENTCAR", "TOTAL", "LAP", "PACEPANEL.PACETEXT", "CARPOS_F.GRID", "GAP5.TEXT"}) CHECK(has(path));
        // Set by path: a text and a row's frame (the lit row is its second).
        CHECK(p.set("BAR2.NAME", "text", race::StrobePlayer::Value::string("Ford Ka")));
        CHECK(p.variable("BAR2.NAME").kind == race::StrobePlayer::Value::ClipRef);
        p.call("BAR2", "gotoAndStop", {race::StrobePlayer::Value::number(2)});
        bool named = false, lit = false;
        for (const std::string& l : p.tree()) {
            // Text symbol ids vary by movie (15 in Japan, 17 in the US).
            named = named || (l.starts_with("BAR2.NAME  text ") && l.ends_with(" frame 0 \"Ford Ka\""));
            lit = lit || l.rfind("BAR2  sprite 26 frame 1", 0) == 0;
        }
        CHECK(named && lit);
        CHECK(!p.set("NO_SUCH", "text", race::StrobePlayer::Value::string("x")));
    }
    if (!movies) SKIP("no Gran Turismo 4 disc");
}

// Where the cars' crossings of the line start (0x363B10): 0 only in the lap's last sector, past the goal and half the lap.
TEST(race_flow_start_crossings) {
    const std::vector<float> tsukuba{505.883f, 1072.191f};
    CHECK(race::start_crossings(1872.7f, 2115.1f, tsukuba, -1) == 0); // the rolling run-up, behind the line
    CHECK(race::start_crossings(20.6f, 2115.1f, tsukuba, -1) == 1);   // past the line
    CHECK(race::start_crossings(800.0f, 2115.1f, tsukuba, -1) == 1);  // the second sector
    CHECK(race::start_crossings(1080.0f, 2115.1f, tsukuba, -1) == 0); // the last sector, past half the lap
    CHECK(race::start_crossings(1060.0f, 2115.1f, std::vector<float>{300.0f, 1000.0f}, -1) == 0);
    CHECK(race::start_crossings(1010.0f, 2115.1f, std::vector<float>{300.0f, 1000.0f}, -1) == 1); // ... in the lap's first half
    CHECK(race::start_crossings(3505.5f, 3576.6f, {}, 659.3f) == 0); // B-3: a section, one sector, past its goal
    CHECK(race::start_crossings(400.0f, 3576.6f, {}, 659.3f) == 1);
    // A standing grid past the line (Fuji, 200 m): the first crossing completes a lap; one behind it is the start line.
    for (const bool past : {true, false}) {
        race::FlowSetup fs;
        fs.start = race::StartType::None, fs.laps = 1, fs.lap_length = 1000, fs.counted = true, fs.sectors = {300, 600};
        std::vector<race::CarState> cars(1);
        cars[0].course_v = past ? 200.0f : 950.0f, cars[0].lap = 0;
        race::RaceFlow flow;
        flow.begin(fs, cars);
        int crossings = 0;
        for (int step = 0; step < 400 && !flow.car(0).finished; ++step) {
            float v = cars[0].course_v + 10;
            if (v >= 1000) v -= 1000, ++cars[0].lap, ++crossings;
            cars[0].course_v = v;
            flow.step(cars);
        }
        CHECK(flow.car(0).finished && crossings == (past ? 1 : 2));
    }
}

TEST(race_aspec_points) {
    using gt3r::ee::F;
    const std::vector<F> equal{F(0.5f), F(0.5f), F(0.5f)};
    CHECK(race::aspec_points(equal, 0, false, false) == 60);  // 0.03 x 200 x 10
    CHECK(race::aspec_points(equal, 0, false, true) == 140);  // (0.07)
    CHECK(race::aspec_points(equal, 0, true, false) == 250 && race::aspec_points({equal.data(), 1}, 0, false, false) == 0);
    const std::vector<F> stronger{F(0.6f), F(0.5f)}, strongest{F(0.9f), F(0.1f)}, weaker{F(0.2f), F(0.9f)};
    CHECK(race::aspec_points(stronger, 0, false, false) == 3); // (-0.07 x 10 + 1) x 10
    CHECK(race::aspec_points(strongest, 0, false, false) == 1 && race::aspec_points(weaker, 0, false, false) == 200);
}

TEST(race_flow_goal_places_and_laps) {
    // A test with another car that ends at its goal: the finished car is placed ahead of the one still running, and a lap on the
    // way keeps no time.
    Field f({2.0f, 2.5f}, 5);
    race::FlowSetup s;
    s.start = race::StartType::None, s.laps = 1, s.lap_length = kLap;
    s.test_kind = 2, s.goal = kLap * 0.6f;
    race::RaceFlow flow(s, f.cars);
    for (int i = 0; i < 4000 && !flow.car(0).finished; ++i) f.step(), flow.step(f.cars);
    CHECK(flow.car(0).finished && flow.car(1).finished);
    CHECK(flow.place(1) == 1 && flow.place(0) == 2);
    Field g({2.5f, 2.0f}, 5);
    race::RaceFlow first(s, g.cars);
    for (int i = 0; i < 4000 && !first.car(0).finished; ++i) g.step(), first.step(g.cars);
    CHECK(first.car(0).finished && !first.car(1).finished && first.place(0) == 1);
    CHECK(first.car(0).last_lap_ms < 0);
}

TEST(race_flow_goal_ends_a_race_without_a_lap) {
    // A race on a course without a lap (Las Vegas's drag strip; the base conductor's virtual 23, 0x357D00): each car finishes
    // at the goal whatever the race's laps (0 or 2), its time kept as its best; on a course with a lap the goal is nothing.
    for (const int laps : {0, 2}) {
        Field f({2.5f, 2.0f}, 5);
        race::FlowSetup s;
        s.start = race::StartType::None, s.laps = laps, s.lap_length = kLap, s.goal = kLap * 0.6f, s.no_lap = true;
        race::RaceFlow flow(s, f.cars);
        for (int i = 0; i < 4000 && !(flow.car(0).finished && flow.car(1).finished); ++i) f.step(), flow.step(f.cars);
        CHECK(flow.car(0).finished && flow.car(1).finished && flow.car(0).laps_done == 0);
        CHECK(flow.place(0) == 1 && flow.place(1) == 2);
        CHECK(flow.car(0).best_lap_ms > 0 && flow.car(0).best_lap_ms == flow.run_ms(0) && flow.car(1).best_lap_ms > flow.car(0).best_lap_ms);
        s.no_lap = false;
        Field g({2.5f, 2.0f}, 5);
        race::RaceFlow lapped(s, g.cars);
        for (int i = 0; i < 300; ++i) g.step(), lapped.step(g.cars);
        CHECK(!lapped.car(0).finished);
    }
}

TEST(race_best_run_record) {
    race::BestRunRecord best;
    // First attempt (1'50.000): no prior best to compare against.
    best.begin_run();
    CHECK(!best.section_diff(0, 35000).has_value());
    best.record_section(0, 35000);
    CHECK(!best.section_diff(1, 72000).has_value());
    best.record_section(1, 72000);
    CHECK(!best.finish_diff(110000).has_value());
    CHECK(best.finish(110000));
    CHECK(best.total_ms == 110000 && best.sections.size() == 2 && best.sections[0] == 35000 && best.sections[1] == 72000);

    // Second attempt (1'49.000): improves at T1, T2, and finish (-0'01.000), becoming the new best.
    best.begin_run();
    CHECK(best.section_diff(0, 34500) == -500);
    best.record_section(0, 34500);
    CHECK(best.section_diff(1, 71200) == -800);
    best.record_section(1, 71200);
    CHECK(best.finish_diff(109000) == -1000);
    CHECK(best.finish(109000));
    CHECK(best.total_ms == 109000 && best.sections[0] == 34500 && best.sections[1] == 71200);

    // Third attempt (1'52.000): slower run shows positive diffs and keeps the 1'49.000 record intact.
    best.begin_run();
    CHECK(best.section_diff(0, 35100) == 600);
    best.record_section(0, 35100);
    CHECK(best.finish_diff(112000) == 3000);
    CHECK(!best.finish(112000));
    CHECK(best.total_ms == 109000 && best.sections[0] == 34500 && best.sections[1] == 71200);

    // Out-of-range section (>= 16) is ignored, and clear_all resets the visit's best.
    best.record_section(race::BestRunRecord::kMaxSections, 10000);
    CHECK(!best.section_diff(race::BestRunRecord::kMaxSections, 10000).has_value());
    best.load(95000, {30000, 62000});
    CHECK(best.total_ms == 95000 && best.section_diff(1, 61500) == -500);
    best.clear_all();
    CHECK(best.total_ms == -1 && best.sections.empty() && !best.finish_diff(95000).has_value());
}

TEST(race_session_best_lap_splits) {
    // Free Qualify and Practice (DynamicsConductorFreePractice 0x3F5028 / 0x3F5150, 0x3C0C60 / 0x3C0CC8):
    // no gap before any car completes a lap; once a lap finishes, its lap time and section times become the
    // session's reference, and only a faster completed lap replaces both.
    race::SessionBestLap best;
    CHECK(!best.section_gap(0, 20000) && !best.lap_gap(60000));
    // Car 1 (an opponent rolling out ahead of the player's pit start) records section times and finishes lap 1.
    best.section_crossed(1, 0, 20000);
    best.section_crossed(1, 1, 42000);
    CHECK(!best.section_gap(0, 21000)); // still no completed lap yet
    CHECK(best.lap_finished(1, 65000));
    // Car 0 (the player on its first timed lap) sees signed gaps to car 1's best lap, never a wall-clock offset.
    CHECK(best.section_gap(0, 20500) == 500);
    CHECK(best.section_gap(1, 41200) == -800);
    best.section_crossed(0, 0, 20500);
    best.section_crossed(0, 1, 41200);
    // Player beats the session best: lap gap is computed against the previous best before lap_finished updates it.
    CHECK(best.lap_gap(64000) == -1000);
    CHECK(best.lap_finished(0, 64000));
    // Now the player's lap (20500 / 41200 / 64000) is the reference; a slower lap by car 1 does not replace it.
    best.section_crossed(1, 0, 19500);
    best.section_crossed(1, 1, 43000);
    CHECK(!best.lap_finished(1, 66000));
    CHECK(best.section_gap(0, 20500) == 0 && best.section_gap(1, 41200) == 0 && best.lap_gap(64000) == 0);
    best.reset();
    CHECK(!best.section_gap(0, 20500) && !best.lap_gap(64000));
}

TEST(race_picture_fades) {
    for (int hz : {50, 60}) {
        CHECK(race::start_cover(0) == 1);
        CHECK(race::start_cover(float(hz / 2 - 1) / float(hz)) > 0);
        CHECK(race::start_cover(0.25f) == 0.25f);
        CHECK(race::start_cover(0.5f) == 0 && race::start_cover(10) == 0);
        CHECK(race::start_cover(0.5f, 1) == 0.25f); // 2 Player Battle

        // The last second plays out. A seek back from the end restores the picture.
        const auto cover = [hz](int step) { return race::replay_end_cover(float(10 * hz - step) / float(hz)); };
        CHECK(cover(9 * hz) == 0 && cover(9 * hz + 1) > 0);
        CHECK(cover(10 * hz - hz / 2) == 0.875f);
        CHECK(cover(10 * hz) == 1 && cover(10 * hz + 1) == 1);
        CHECK(cover(2 * hz) == 0);

        // Start exits in half a second. Show the fully black picture once before handing back to the menus.
        race::ExitFade exit;
        CHECK(!exit.active() && !exit.advance(1) && exit.replay_cover() == 0);
        exit.begin();
        CHECK(exit.active() && exit.replay_cover() == 0);
        for (int i = 0; i < hz / 2; ++i) CHECK(!exit.advance(1.0 / hz));
        CHECK(exit.replay_cover() == 1 && exit.advance(1.0 / hz));
        CHECK(!exit.active() && exit.replay_cover() == 0);
        exit.begin();
        CHECK(!exit.advance(0.25) && exit.replay_cover() == 0.875f);
        CHECK(!exit.advance(0.6) && exit.replay_cover() == 1);
        CHECK(exit.advance(0.01));

        // After Drivers Point the track stays put for half a second, through one fully black frame.
        exit.begin();
        CHECK(exit.points_cover() == 0);
        for (int i = 0; i < hz / 2; ++i) {
            const float before = exit.points_cover();
            CHECK(!exit.advance(1.0 / hz));
            CHECK(exit.points_cover() > before);
        }
        CHECK(exit.points_cover() == 1 && exit.advance(1.0 / hz));
        CHECK(exit.points_cover() == 0);
    }
}

TEST(race_middle_message_fades) {
    for (int hz : {50, 60}) {
        const auto digit = [hz](int n, int step) {
            return race::countdown_message(n * hz + 1 - step, 10 * hz, true, -1, true, hz).opacity;
        };
        const int end = hz * 4 / 5;
        CHECK(digit(4, end) == 1 && digit(4, hz - 1) == 1);
        CHECK(race::countdown_message(3 * hz + 1, 10 * hz, true, -1, true, hz).seconds == 3);
        for (int n : {3, 2, 1}) {
            CHECK(digit(n, hz * 6 / 10) == 1);
            CHECK(std::fabs(digit(n, hz * 7 / 10) - 2.0f / 3) < 1e-5f);
            CHECK(digit(n, end - 1) > 0 && digit(n, end) == 0);
        }
        const auto start = [hz](int step) { return race::countdown_message(0, 10 * hz, true, step, true, hz).opacity; };
        CHECK(start(-1) == 0 && start(0) == 1);
        CHECK(std::fabs(start(hz * 9 / 10) - 2.0f / 3) < 1e-5f);
        CHECK(start(hz - 1) > 0 && start(hz) == 0 && start(hz + 1) == 0);
        CHECK(race::start_message_opacity(-1, hz) == 0);
        const int finish = hz * 37 / 10;
        CHECK(race::finish_message_opacity(0, hz) == 1);
        CHECK(std::fabs(race::finish_message_opacity(hz * 35 / 10, hz) - 2.0f / 3) < 1e-5f);
        CHECK(race::finish_message_opacity(finish - 1, hz) > 0 && race::finish_message_opacity(finish, hz) == 0);
    }
}

// The start's middle message (0x39D390, 0x39E9B0) counted by the car's own release: the race's count and the car's own
// start count together (a mission's car waiting on after the race's count).
TEST(race_countdown_with_car_start_count) {
    // A 10 s standing start (600 steps) with no wait of the car's own: 4 shows once the display is full and the opening
    // shots are over. It stays up for the whole second without a fade.
    const race::CountdownMessage four = race::countdown_message(241, 600, true, -1, true);
    CHECK(!four.start && four.seconds == 4 && four.steps == 0 && four.opacity == 1);
    CHECK(race::countdown_message(241, 600, false, -1, true).seconds == 0);
    CHECK(race::countdown_message(301, 600, true, -1, true).seconds == 5);
    // The last three digits fade within their 0.8 s even with the display hidden.
    const race::CountdownMessage three = race::countdown_message(181 - 52, 600, false, -1, true);
    CHECK(!three.start && three.seconds == 3 && three.steps == 52 && three.opacity == 0);
    // Not before its second comes up: 9 is not written in a 600-step count's first step.
    CHECK(race::countdown_message(600, 600, true, -1, true).seconds == 0);
    // START at the release.
    const race::CountdownMessage go = race::countdown_message(0, 600, true, 0, true);
    CHECK(go.start && go.steps == 0 && go.opacity == 1);
    CHECK(!race::countdown_message(1, 600, true, -1, true).start && !race::countdown_message(0, 0, true, 0, false).start);

    // A car waiting 123 s of its own after a 10 s count (7,380 + 600 steps): its seconds count on past the race's count,
    // with no START until its own release.
    constexpr int kTotal = 600 + 7380;
    CHECK(race::countdown_message(181 + 7380, kTotal, false, -1, true).seconds == 0); // (the opening shots still on)
    const race::CountdownMessage m126 = race::countdown_message(181 + 7380, kTotal, true, -1, true);
    CHECK(!m126.start && m126.seconds == 126 && m126.steps == 0);
    const race::CountdownMessage m123 = race::countdown_message(7381, kTotal, true, -1, true); // (the race's count at 1)
    const race::CountdownMessage m123b = race::countdown_message(7379, kTotal, true, -1, true); // (run out: the car's own)
    CHECK(m123.seconds == 123 && m123.steps == 0 && m123b.seconds == 123 && m123b.steps == 2 && !m123b.start);
    CHECK(race::countdown_message(241, kTotal, true, -1, true).seconds == 4);
    const race::CountdownMessage m3 = race::countdown_message(181, kTotal, true, -1, true);
    CHECK(m3.seconds == 3 && m3.opacity == 1);
    CHECK(!race::countdown_message(1, kTotal, true, -1, true).start && race::countdown_message(0, kTotal, true, 0, true).start);
}

TEST(scenic_camera_hides_cars) {
    // No car is drawn under the scenic shots (CameraDesigner +0x16D, read by vf30 0x37CA2C).
    race::ReplayScript empty;
    race::ScenicCamera cam;
    cam.reset(&empty);
    race::ViewPose out;
    CHECK(!cam.pose(out) && !out.cars_hidden);

    race::ReplayScript script;
    race::ReplayRecord r;
    r.kind = 0, r.end = 5.0f;
    r.eye[0].keys = {{0.0f, 10.0f}};
    r.eye[1].keys = {{0.0f, 5.0f}};
    r.eye[2].keys = {{0.0f, 20.0f}};
    r.look[0].keys = {{0.0f, 0.0f}};
    r.look[1].keys = {{0.0f, 1.0f}};
    r.look[2].keys = {{0.0f, 0.0f}};
    r.lens.keys = {{0.0f, 45.0f}};
    script.records.push_back(r);
    cam.reset(&script);
    CHECK(cam.pose(out) && out.cars_hidden);

    // blend_poses treats a change in cars_hidden as a camera cut.
    race::ViewPose shown = out;
    shown.cars_hidden = false;
    shown.eye = {11.0f, 5.0f, 20.0f};
    const race::ViewPose blended = race::blend_poses(out, shown, 0.5f);
    CHECK(!blended.cars_hidden && std::fabs(blended.eye.x - 11.0f) < 1e-4f);
}

TEST(race_flow_last_and_best_lap_per_car) {
    // B-spec Race Monitor BARn.TIME shows each car's latest completed lap (0x3DAA9C: entry +0x11DC)
    // while BARn.BEST shows its best lap (0x3DAD04: 0x35E3F0). Verify both stay distinct on slower laps.
    Field field({20.0f, 18.0f}, 10.0f);
    race::RaceFlow flow;
    race::FlowSetup s;
    s.lap_length = kLap, s.laps = 3;
    flow.begin(s, field.cars);
    CHECK(flow.car(0).last_lap_ms < 0 && flow.car(0).best_lap_ms < 0);
    // Complete lap 1 (fast), then slow car 0 down for lap 2.
    while (flow.car(0).laps_done < 1) {
        field.step();
        flow.step(field.cars);
    }
    const s64 lap1_car0 = flow.car(0).last_lap_ms;
    CHECK(lap1_car0 > 0 && flow.car(0).best_lap_ms == lap1_car0);
    field.speed[0] = 15.0f;
    while (flow.car(0).laps_done < 2) {
        field.step();
        flow.step(field.cars);
    }
    const s64 lap2_car0 = flow.car(0).last_lap_ms;
    CHECK(lap2_car0 > lap1_car0);
    CHECK(flow.car(0).best_lap_ms == lap1_car0);
    // Car 1 also tracks its own latest and best lap independently.
    while (flow.car(1).laps_done < 1) {
        field.step();
        flow.step(field.cars);
    }
    CHECK(flow.car(1).last_lap_ms > 0 && flow.car(1).best_lap_ms == flow.car(1).last_lap_ms);
}

TEST(race_place_text_and_results_pages) {
    CHECK(race::place_text(1) == "1");
    CHECK(race::place_text(9) == "9");
    CHECK(race::place_text(10) == "10");
    CHECK(race::place_text(32) == "32");
    CHECK((race::results_page_range(6, 0) == std::pair<size_t, size_t>{0, 6}));
    CHECK((race::results_page_range(16, 1) == std::pair<size_t, size_t>{0, 16}));
    CHECK((race::results_page_range(17, 1) == std::pair<size_t, size_t>{16, 17}));
    CHECK((race::results_page_range(32, 0) == std::pair<size_t, size_t>{0, 16}));
    CHECK((race::results_page_range(32, 1) == std::pair<size_t, size_t>{16, 32}));
    CHECK((race::results_page_range(32, 5) == std::pair<size_t, size_t>{16, 32})); // (a page past the last is the last)
    CHECK((race::results_page_range(0, 0) == std::pair<size_t, size_t>{0, 0}));
}
