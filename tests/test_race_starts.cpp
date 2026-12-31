// Where a license test's cars start and where its clock starts (race/start_rule.h, race_start.h, RaceFlow), and the
// disc's demonstrations played by our own race.

#include "test_framework.h"

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/formats/db/race_events.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/demonstration_run.h"
#include "gt4r/race/license_rules.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/race/race_start.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/sim/ai/demo_driver.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/rules_start.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"
#include "gt4r/sim/start_grid.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace gt4r;

namespace {

void put16(std::vector<u8>& row, size_t o, int v) { row[o] = u8(v), row[o + 1] = u8(v >> 8); }

} // namespace

TEST(race_start_rows) {
    // A row of a moving test: 200 m before the section's start at 90 km/h.
    std::vector<u8> row(151, 0);
    put16(row, 0x14, -200), row[0x42] = 90;
    put16(row, 0x2E, 50), row[0x80] = 0; // (place 1: 50 m on, no speed of its own)
    const race::RowStart r = race::RowStart::from_row(row);
    CHECK(r.moving(race::Conductor::License) && r.moving(race::Conductor::Mission) && !r.moving(race::Conductor::Other));
    const race::CarStart a = race::car_start(r, race::Conductor::License, 0, 1900);
    CHECK(a.kind == 2 && a.distance == 1700 && a.speed == 90 && a.mark == 1);
    // The license's conductor reads place 0's for every car; a mission's the car's own, the speed of place 0 where it has none.
    CHECK(race::car_start(r, race::Conductor::License, 1, 1900).distance == 1700);
    const race::CarStart b = race::car_start(r, race::Conductor::Mission, 1, 1900);
    CHECK(b.kind == 1 && b.distance == 1950 && b.speed == 90 && b.mark == 2);
    // A place of 0 m is the grid's, with the speed all the same (0x34D0F8): the car's own, else place 0's.
    put16(row, 0x2E, 0);
    const race::CarStart still = race::car_start(race::RowStart::from_row(row), race::Conductor::Mission, 1, 1900);
    CHECK(still.kind == 0 && still.speed == 90 && still.mark == 0);
    row[0x80] = 65;
    CHECK(race::car_start(race::RowStart::from_row(row), race::Conductor::Mission, 1, 1900).speed == 65);
    // Without a section: from the line, no mark.
    const race::CarStart c = race::car_start(r, race::Conductor::License, 0, 0);
    CHECK(c.kind == 2 && c.distance == -200 && c.mark == 0);
    // No place of its own: the grid.
    const race::RowStart none = race::RowStart::from_row(std::vector<u8>(151, 0));
    CHECK(!race::car_start(none, race::Conductor::License, 0, 1900).on_line() && !none.moving(race::Conductor::License));
    CHECK(race::conductor_for("license", "l0b0005") == race::Conductor::Training && race::conductor_for("license", "lia0011") == race::Conductor::License &&
          race::conductor_for("mission", "m0001") == race::Conductor::Mission && race::conductor_for("single_race", "") == race::Conductor::Other);
    CHECK(race::section_start_metres(1900.7f, 3000) == 1900 && race::section_start_metres(0.5f, 3000) == 0 && race::section_start_metres(2999.5f, 3000) == 0);
}

// A section test that starts moving: its clock starts where the car passes the section's start, the run ends at the goal.
TEST(race_flow_section_test) {
    race::FlowSetup fs;
    fs.start = race::StartType::Moving, fs.laps = 1, fs.lap_length = 3000, fs.counted = true;
    fs.section_start = 1900, fs.goal = 2500, fs.test_kind = 2;
    fs.crossings = {1}, fs.marks = {1};
    std::vector<race::CarState> cars(1);
    cars[0].course_v = 1704;
    race::RaceFlow flow(fs, cars);
    int start_step = -1, end_step = -1;
    for (int i = 0; i < 400 && end_step < 0; ++i) {
        cars[0].course_v += 10;
        const race::RaceFlow::Events e = flow.step(cars);
        if (e.start) {
            start_step = i;
            CHECK(e.started.size() == 1 && e.started[0] == 0);
        }
        if (e.player_finished) end_step = i;
        if (start_step < 0) CHECK(flow.lap_ms(0) == 0);
    }
    // 1704 .. 1904 passes 1900 in step 19, six tenths in; 2494 .. 2504 passes 2500 in step 79, six tenths in: 60 steps.
    CHECK(start_step == 19 && end_step == 79);
    CHECK(flow.run_ms(0) == 1000);
    // A test of kind 3 is not ended by the goal; a car going backwards over the line does not count it.
    fs.test_kind = 3, fs.marks = {0}, fs.goal = -1, fs.section_start = -1, fs.crossings = {0};
    cars[0].course_v = 2990;
    race::RaceFlow lap(fs, cars);
    cars[0].course_v = 4, lap.step(cars);
    CHECK(lap.car(0).counter == 1 && lap.steps_since_start() == 0);
    cars[0].course_v = 2996, lap.step(cars);
    CHECK(lap.car(0).counter == 1 && lap.car(0).back == 1);
    cars[0].course_v = 8, lap.step(cars);
    CHECK(lap.car(0).counter == 1 && lap.car(0).back == 0 && !lap.player_finished());
    for (int i = 0; i < 300 && !lap.player_finished(); ++i) {
        cars[0].course_v += 11;
        if (cars[0].course_v >= 3000) cars[0].course_v -= 3000;
        lap.step(cars);
    }
    CHECK(lap.player_finished() && lap.car(0).counter == 2);
}

// Demonstrations played by our own race end on their recorded times: a stop in the box (B-1), a section with cones passed at speed (B-4),
// moving section starts, before the section (A-1) and by its driver up to it (A-14).
TEST(race_demonstrations_disc) {
    if (test::reference_discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::reference_discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        ran = true;
        gt3r::Volume* vol = &disc->volume();
        db::SpecDb sdb([vol](const std::string& p) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(p);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        }, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
        for (const char* label : {"usl0b0001", "usl0b0004", "usl0a0001", "usl0a0014"}) {
            const race::DemonstrationRun r = race::run_demonstration(*disc, sdb, label);
            std::printf("  %s: recorded %d ms, ours %d ms (failed %d) %s\n", label, r.recorded_ms, r.ended_ms, r.fail, r.error.c_str());
            CHECK(r.ran && r.fail == 0 && r.ended_ms > 0 && (r.recorded_ms == 0 || r.exact())); // (B-3's recording keeps no time)
        }
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// Coffee Break 2, 3 and 5 end on the final cone, 1 and 4 require avoiding cones.
TEST(race_coffee_break_cone_judging) {
    Disc* disc = test::known_gt4_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb sdb = sim::ai::open_specdb(*disc);
    for (const char* label : {"usl0c0001", "usl0c0002", "usl0c0003", "usl0c0004", "usl0c0005"}) {
        const auto r = race::run_demonstration(*disc, sdb, label);
        CHECK(r.ran && r.fail == 0 && r.recorded_ms > 0 && r.exact());
    }

    // Keep each recorded start, then go straight through the cones. A wall or pit
    // marking later on can also fail the run, so compare when judging stops.
    const sim::Program program = sim::Program::load(*disc);
    for (const char* label : {"usl0b0001", "usl0c0001", "usl0c0004"}) {
        auto run = sim::ai::DemoRun::load(*disc, program, label);
        CHECK(run && run->steps() > 500 && run->pads.size() == run->steps());
        if (!run || run->steps() <= 500 || run->pads.size() != run->steps()) continue;
        for (size_t i = 500; i < run->steps(); ++i) {
            auto& p = run->pads[i].bytes;
            p[4] = p[5] = p[10] = p[11] = 0; // straight ahead, no brake
            p[8] = 0, p[9] = 16; // throttle 4096
            run->demo.streams[0].frames[i].bytes = p;
        }
        race::DemonstrationOptions o;
        o.run = &*run;
        const auto hit = race::run_demonstration(*disc, sdb, label, o);
        o.cones = false;
        const auto clear = race::run_demonstration(*disc, sdb, label, o);
        CHECK(hit.ran && clear.ran && hit.fail == int(race::LicenseFail::Hit) && hit.steps < clear.steps);
    }
}

TEST(race_driving_mode_changed_in_the_race) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // The PIT STOP menu's driving mode (0x3F19E0 command 10): a pad's car standing on its brake, given to the B-spec driver, drives
    // on along the road; given back, it stops on its pad's brake.
    const std::vector<std::string> labels{"ka_01", "s500_63"};
    auto session = sim::Session::open(*disc, "tsukuba", labels);
    std::vector<size_t> cars{0, 1};
    auto field = sim::ai::Field::open(*disc, "tsukuba", *session, cars);
    field->set_shadow(0);
    std::vector<race::CarInput> in(2);
    for (int k = 0; k < sim::Session::kHoldSteps; ++k) field->step(*session, in, -1, u32(sim::Session::kHoldSteps - k));
    auto run = [&](int steps) {
        float run_m = 0;
        for (int k = 0; k < steps; ++k) {
            in[0] = {}, in[0].brake = 1;
            field->step(*session, in, -1, 0);
            run_m += session->cars()[0].speed * sim::Session::kStep;
        }
        return run_m;
    };
    CHECK(std::fabs(run(300)) < 1);
    CHECK(field->control(0) == 0);
    field->set_control(0, 1);
    const float driven = run(900);
    CHECK(driven > 150 && session->cars()[0].speed > 10);
    field->set_control(0, 0);
    run(600);
    CHECK(std::fabs(session->cars()[0].speed) < 0.1f);
    std::printf("  %.1f m driven by the B-spec driver\n", double(driven));
}

TEST(race_mission_rival_moves_from_the_grid) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Missions 2 .. 5 and 8: the rival's place is 0 m, the section's grid, and it moves from there at its own speed or the
    // player's, driven by its driver from the first step; the player comes from behind at the row's.
    gt3r::Volume* vol = &disc->volume();
    const auto read = [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
    db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const sim::Program program = sim::Program::load(*disc);
    const db::RaceEvents events(db, read);
    const std::pair<const char*, int> kRivals[] = {{"usl0m0002", 80}, {"usl0m0003", 70}, {"usl0m0004", 100}, {"usl0m0005", 90}, {"usl0m0008", 65}};
    for (const auto& [label, kmh] : kRivals) {
        const std::optional<db::RaceEvent> ev = events.event(label);
        CHECK(ev.has_value());
        if (!ev) continue;
        const std::optional<Bytes> data = read("crs/" + ev->course);
        CHECK(data.has_value());
        if (!data) continue;
        const course::CourseFile file = course::CourseFile::parse(*data);
        const std::optional<course::Runway> road = course::course_road(file, *data);
        CHECK(road.has_value());
        if (!road) continue;
        race::StartCourse starts(*road, file.section(*data, course::kSlotRunway), race::course_start(db, ev->course).way);
        const race::StartRace& r = starts.set_race(race::Conductor::Mission, ev->bytes, race::LicenseRules::from_row(ev->bytes).section);
        CHECK(starts.may_need_lines(2));
        if (const std::optional<course::AiData> ad = sim::ai::Field::read(*disc, ev->course)) starts.add_lines(*ad, sim::ai::Tables::load(program));
        const std::vector<db::Opponent> pool = events.pool(*ev);
        std::vector<sim::Entry> entries(2);
        bool cars = pool.size() == 2;
        for (size_t i = 0; i < 2 && cars; ++i) {
            cars = sim::stock_car(db, program, pool[i].car, entries[i].equipment);
            entries[i].grid_place = i == 0 ? 1 : 0, entries[i].control = i == 0 ? 0 : 2;
            race::put_start(entries[i], r, race::plan_start(r, i, entries[i].grid_place), i == 0, entries[i].grid_place, program);
        }
        CHECK(cars);
        if (!cars) continue;
        sim::Session session(db, program, std::make_shared<const course::Runway>(*road), entries, sim::course_row(db, ev->course));
        const race::CarState &me = session.cars()[0], &rival = session.cars()[1];
        std::printf("  %s: the rival %.1f km/h at %.1f m, the player %.1f km/h at %.1f m\n", label, double(rival.speed * 3.6f), double(rival.course_v),
                    double(me.speed * 3.6f), double(me.course_v));
        CHECK(std::fabs(rival.speed * 3.6f - float(kmh)) < 0.5f && !rival.rolling);
        CHECK(std::fabs(me.speed * 3.6f - float(ev->bytes[0x42])) < 0.5f && me.rolling);
        float ahead = rival.course_v - me.course_v;
        if (ahead < -road->length / 2) ahead += road->length;
        CHECK(ahead > 5 && ahead < 120);
    }
}

// The photo drive (RaceGTmode on the single player's conductor): its RACE row puts the player's car 30 m before the line at
// 30 km/h (vf30 0x347618: kind 2); no hold, the clock from the first step (the course's rolling speed cleared, vf28 0x34D490, so
// vf27 0x3477C8 holds nothing), the first lap timed from it.
TEST(race_photo_drive_start) {
    for (Disc* d : test::reference_discs()) {
        if (d->info().game != Game::GT4) continue;
        gt3r::Volume* vol = &d->volume();
        const auto read = [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        };
        db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
        const std::optional<db::RaceEvent> ev = db::RaceEvents(db, read).event("photo_drive");
        CHECK(ev.has_value());
        if (!ev) continue;
        const race::RowStart r = race::RowStart::from_row(ev->bytes);
        CHECK(r.distance[0] == -30 && r.speed[0] == 30);
        std::printf("  %s: %d m, %d km/h\n", d->info().product.c_str(), r.distance[0], r.speed[0]);
    }
    race::FlowSetup fs;
    fs.start = race::StartType::Moving, fs.laps = 0, fs.lap_length = 1000, fs.counted = true, fs.timed_from_start = true;
    std::vector<race::CarState> cars(1);
    cars[0].course_v = 970;
    race::RaceFlow flow(fs, cars);
    CHECK(flow.clock_running());
    int start_step = -1;
    for (int i = 0; i < 120; ++i) {
        cars[0].course_v += 0.5f;
        if (cars[0].course_v >= 1000) cars[0].course_v -= 1000;
        const race::RaceFlow::Events e = flow.step(cars);
        if (e.start) start_step = i;
        if (i == 10) CHECK(flow.lap_ms(0) > 0); // (the clock shown before the line)
    }
    CHECK(start_step == 59);           // 970 + 60 x 0.5 = 1000
    CHECK(flow.lap_ms(0) == race::clock_ms(flow.clock())); // (the first lap from the clock's start)
}

// The online public test's free practice on a course without pits: everybody rolls in, the player where the free run's run-up starts.
TEST(race_free_practice_without_pits) {
    race::CourseStart s;
    const auto at = [&](size_t cars) {
        std::vector<int> d;
        for (const race::PracticeStart& p : race::practice_starts(s, cars)) d.push_back(int(p.distance_m));
        return d;
    };
    CHECK((at(6) == std::vector<int>{-700, -200, -300, -400, -500, -600})); // no run-up: the player last, at 120 km/h
    CHECK(race::practice_starts(s, 2)[0].kind == 3 && race::practice_starts(s, 2)[1].kind == 5 && race::practice_starts(s, 2)[1].speed_kmh == 120);
    s.free_distance_m = 400, s.free_speed_kmh = 80;
    CHECK((at(6) == std::vector<int>{-400, -300, -200, -100, 0, -500})); // ahead of the player but the last
    CHECK((at(2) == std::vector<int>{-400, -300}) && race::practice_starts(s, 2)[1].speed_kmh == 80);
    s.practice_distance_m = 600;
    CHECK((at(1) == std::vector<int>{-600}));
}

// A free practice (a championship's Free Qualify): the player's car a pit start (kind 6, vf30 0x3F4F10) stands in its box, the
// stop line's point 8 less its index (0x46BEC0), facing the box; the others roll from (300 + 200 x their number) m behind the line.
TEST(race_free_practice_pit_start) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (!disc && d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    CHECK(race::qualify_start_distance(1) == -500 && race::qualify_start_distance(5) == -1300);
    gt3r::Volume* vol = &disc->volume();
    const auto read = [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
    db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const sim::Program program = sim::Program::load(*disc);
    for (const char* name : {"r_apricot", "suzuka"}) {
        const std::optional<Bytes> data = read(std::string("crs/") + name);
        CHECK(data.has_value());
        if (!data) continue;
        const course::CourseFile file = course::CourseFile::parse(*data);
        const std::optional<course::Runway> road = course::course_road(file, *data);
        CHECK(road.has_value());
        if (!road) continue;
        race::StartCourse starts(*road, file.section(*data, course::kSlotRunway), race::course_start(db, name).way);
        const race::StartRace& r = starts.set_race(race::Conductor::Other, {}, -1);
        const std::optional<course::AiData> ad = sim::ai::Field::read(*disc, name);
        CHECK(ad.has_value());
        if (!ad) continue;
        starts.add_lines(*ad, sim::ai::Tables::load(program));
        const auto& stop = r.lines->line(sim::ai::CourseLines::kPitStop);
        CHECK(stop.size() > 8);
        if (stop.size() <= 8) continue;
        race::CarStart pit;
        pit.kind = 6;
        const race::PlannedStart p = race::plan_start(r, 0, 5, pit);
        CHECK(p.line.has_value());
        if (!p.line) continue;
        CHECK(p.line->kind == 6 && p.line->speed == 0);
        CHECK(std::fabs(p.line->x.host() - stop[8].x) < 1e-3f && std::fabs(p.line->y.host() - stop[8].y) < 1e-3f);
        CHECK(std::fabs(p.line->heading.host() - stop[8].heading) < 1e-5f);
        // In the session: the car stands there, on the pit lane, held for its two seconds.
        std::vector<sim::Entry> entries(2);
        bool cars = sim::stock_car(db, program, "nsx_r_02", entries[0].equipment) && sim::stock_car(db, program, "civic_r_98", entries[1].equipment);
        CHECK(cars);
        if (!cars) continue;
        entries[0].control = 0, entries[1].control = 2;
        race::put_start(entries[0], r, p, true, 5, program);
        race::CarStart rolling;
        rolling.kind = 5, rolling.distance = int(race::qualify_start_distance(1)), rolling.speed = int(race::kQualifyStartKmh);
        const race::PlannedStart q = race::plan_start(r, 1, 0, rolling);
        CHECK(q.line.has_value());
        race::put_start(entries[1], r, q, false, 0, program);
        sim::Session session(db, program, std::make_shared<const course::Runway>(*road), entries, sim::course_row(db, name));
        const race::CarState& me = session.cars()[0];
        const float dx = me.position.x - stop[8].x, dz = -me.position.z - stop[8].y;
        float behind = session.cars()[1].course_v;
        if (behind > road->length / 2) behind -= road->length;
        std::printf("  %s: the box %.1f m from the car's place, %.1f km/h; car 1 %.0f m from the line at %.1f km/h\n", name, double(std::hypot(dx, dz)),
                    double(me.speed * 3.6f), double(behind), double(session.cars()[1].speed * 3.6f));
        CHECK(std::hypot(dx, dz) < 0.5f && me.speed < 0.1f);
        CHECK(session.start_hold_of(0) == 120);
        CHECK(std::fabs(behind + 500) < 10 && std::fabs(session.cars()[1].speed * 3.6f - 120) < 1);
    }
}

TEST(race_rolling_start_offset_wide_fields) {
    CHECK(sim::rules::rolling_start_offset(-400, 20, 2) == -400);
    CHECK(sim::rules::rolling_start_offset(-400, 20, 6) == -400);
    CHECK(sim::rules::rolling_start_offset(-400, 20, 32) == -920);
    CHECK(sim::rules::rolling_start_distance(sim::rules::rolling_start_offset(-400, 20, 32), 20, 32, 0) == -300);
    CHECK(sim::rules::rolling_start_distance(sim::rules::rolling_start_offset(-400, 20, 32), 20, 32, 31) == -920);
}

TEST(race_standing_start_adaptive_grid_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    gt3r::Volume* vol = &disc->volume();
    const db::Labels* labels = db.labels("COURSE");
    CHECK(labels != nullptr);
    if (!labels) return;
    bool ran = false;
    for (const auto& [label, id] : labels->entries) {
        if (!vol->find("crs/" + label) || !vol->find("crs/" + label + ".ad")) continue;
        const race::CourseStart cs = race::course_start(db, label);
        if (cs.rolling) continue;
        const Bytes data = vol->read(*vol->find("crs/" + label));
        const course::CourseFile file = course::CourseFile::parse(data);
        const auto road = course::course_road(file, data);
        if (!road || road->grid.empty()) continue;
        sim::RoadGround ground(*road);
        sim::GroundHit start_hit;
        int material = 0;
        bool have = false;
        for (const auto& p : road->grid) if (ground.at_place(p.pos, start_hit)) { material = start_hit.material; have = true; break; }
        if (!have) continue;
        const sim::StartGridResult capacity_grid = sim::build_start_grid(
            {&ground, &*road, material, cs.way, 32, sim::kGridCapacityCarHalfWidth, sim::kGridCapacityCarLength});
        const int cars = std::min(32, int(capacity_grid.places.size()));
        if (cars <= 0) continue;
        ran = true;
        const std::vector<std::string> names(size_t(cars), "ka_01");
        // No hold countdown: the test checks the placed poses, not where the hold's collisions move them.
        sim::Session::Options no_hold;
        no_hold.hold_steps = 0;
        const std::unique_ptr<sim::Session> s = sim::Session::open(*disc, label, names, &no_hold);
        CHECK(s && s->cars().size() == size_t(cars));
        if (!s || s->cars().size() != size_t(cars)) continue;
        for (size_t i = 0; i < s->cars().size(); ++i) {
            const course::Vec3 p = s->cars()[i].position;
            sim::GroundHit h;
            CHECK(s->ground().cast_down({p.x, p.y + 3.0f, p.z}, h));
            CHECK(std::fabs(h.point.y - p.y) < 0.25f);
            if (i >= road->grid.size()) {
                for (size_t j = 0; j < i; ++j) {
                    const course::Vec3 q = s->cars()[j].position;
                    CHECK(std::hypot(p.x - q.x, p.z - q.z) >= 2.0f);
                }
                sim::RoadGround::WallHit wall;
                CHECK(!ground.nearest_wall(p, s->record(i).p.body_width.host() * 0.5f + sim::kGridWallMargin, wall));
            }
        }
        for (size_t i = 0; i < road->grid.size() && i < s->cars().size(); ++i) {
            const auto& r = s->record(i);
            const float front = r.p.body_front.host(), heading = road->grid[i].heading;
            CHECK(std::fabs(r.pos.x.host() - (road->grid[i].pos.x - front * std::sin(heading))) < 0.1f);
            CHECK(std::fabs(-r.pos.y.host() - (road->grid[i].pos.z - front * std::cos(heading))) < 0.1f);
        }
    }
    CHECK(ran);
}

// The online public test and Spec II wrap a start place past the road's count onto its first places (0x210380); a larger
// field extends behind the grid instead, every car on the road and no two in the same spot.
TEST(race_standing_start_extension_online_test_disc) {
    test::each_online_test_disc([](Disc* disc) {
        const std::vector<std::string> names(11, "ka_01");
        sim::Session::Options no_hold;
        no_hold.hold_steps = 0;
        const std::unique_ptr<sim::Session> s = sim::Session::open(*disc, "grandvalley_east", names, &no_hold);
        CHECK(s && s->cars().size() == names.size());
        if (!s || s->cars().size() != names.size()) return;
        for (size_t i = 0; i < s->cars().size(); ++i) {
            const course::Vec3 p = s->cars()[i].position;
            for (size_t j = 0; j < i; ++j) {
                const course::Vec3 q = s->cars()[j].position;
                CHECK(std::hypot(p.x - q.x, p.z - q.z) > 2.0f);
            }
            if (i >= 6) {
                sim::GroundHit h;
                CHECK(s->ground().cast_down({p.x, p.y + 3.0f, p.z}, h));
                CHECK(std::fabs(h.point.y - p.y) < 0.25f);
            }
        }
    });
}

TEST(race_rolling_start_many_cars_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (!disc && d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    const auto read = [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
    db::SpecDb db(read, [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
    const sim::Program program = sim::Program::load(*disc);
    const std::optional<Bytes> data = read("crs/tsukuba");
    CHECK(data.has_value());
    if (!data) return;
    const course::CourseFile file = course::CourseFile::parse(*data);
    const std::optional<course::Runway> road = course::course_road(file, *data);
    CHECK(road.has_value());
    if (!road) return;
    std::vector<sim::Entry> entries(32);
    const int offset = sim::rules::rolling_start_offset(-400, 20, 32);
    for (size_t i = 0; i < entries.size(); ++i) {
        CHECK(sim::stock_car(db, program, "ka_01", entries[i].equipment));
        entries[i].grid_place = int(i), entries[i].control = 2;
        entries[i].start_speed = 80.0f / 3.6f;
        entries[i].start_distance = float(sim::rules::rolling_start_distance(offset, 20, 32, int(i)));
    }
    sim::Session s(db, program, std::make_shared<const course::Runway>(*road), entries, sim::course_row(db, "tsukuba"));
    CHECK(s.cars().size() == 32);
    for (size_t i = 0; i < 32; ++i) {
        sim::GroundHit h;
        CHECK(s.ground().cast_down({s.cars()[i].position.x, s.cars()[i].position.y + 3.0f, s.cars()[i].position.z}, h));
        CHECK(std::fabs(h.point.y - s.cars()[i].position.y) < 0.25f);
        const float want = float(sim::rules::rolling_start_distance(offset, 20, 32, int(i)));
        float want_wrapped = std::fmod(want, road->length);
        if (want_wrapped < 0) want_wrapped += road->length;
        const float d0 = std::fabs(s.cars()[i].course_v - want_wrapped);
        CHECK(std::min(d0, road->length - d0) < 2.0f);
    }
}

// A rolling start wider than the course's standing grid (Hong Kong, Assisi, Paris, Seoul and their reversals hold fewer
// than 32 places): the cars stand on the course's driving line at their rolling distances (start kind 2, 0x363B10), so
// the set-up succeeds and every car is on the road at its distance.
TEST(race_rolling_start_beyond_grid_places_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const sim::ai::Tables tables = sim::ai::Tables::load(program);
    int ran = 0;
    for (const char* course : {"assisi", "hongkong", "paris_tarmac", "r_hongkong", "r_paris_tarmac", "seoul"}) {
        const gt3r::Volume::Entry* f = vol->find(std::string("crs/") + course);
        if (!f) continue;
        const Bytes data = vol->read(*f);
        const course::CourseFile file = course::CourseFile::parse(data);
        const std::optional<course::Runway> road = course::course_road(file, data);
        if (!road) continue;
        const race::CourseStart cs = race::course_start(db, course);
        if (!cs.rolling) continue;
        const std::optional<course::AiData> ai = sim::ai::Field::read(*disc, course);
        if (!ai) continue;
        sim::RoadGround ground(*road);
        const sim::ai::CourseLines lines(*ai, ground, tables);
        constexpr int kCars = 32;
        const int spacing = int(std::lround(cs.spacing_m));
        const int offset = sim::rules::rolling_start_offset(-int(std::lround(cs.distance_m)), spacing, kCars);
        std::vector<sim::Entry> entries(kCars);
        for (int i = 0; i < kCars; ++i) {
            const int place = i == 0 ? kCars - 1 : i - 1; // (the player last, the opponents in front: race::grid_places)
            sim::Entry& e = entries[size_t(i)];
            CHECK(sim::stock_car(db, program, "nsx_r_02", e.equipment));
            e.grid_place = place;
            e.start_speed = cs.speed();
            const int distance = sim::rules::rolling_start_distance(offset, spacing, kCars, place);
            sim::ai::CourseLines::StartPlace at;
            if (lines.start_place(sim::ai::CourseLines::kMain, gt3r::ee::F(float(distance)), false, at)) {
                sim::Entry::LineStart l;
                l.kind = 2, l.x = at.x, l.y = at.y, l.z = at.h, l.heading = at.heading, l.hint = at.hint;
                l.speed = int(std::lround(cs.speed() * 3.6f));
                e.line_start = std::move(l);
            } else {
                e.start_distance = float(distance);
            }
        }
        sim::Session::Options no_hold;
        no_hold.hold_steps = 0;
        std::unique_ptr<sim::Session> s;
        try {
            s = std::make_unique<sim::Session>(db, program, std::make_shared<const course::Runway>(*road), entries,
                                               sim::course_row(db, course), &no_hold);
        } catch (const std::exception& ex) {
            std::printf("  %s: %s\n", course, ex.what());
            CHECK(false);
            continue;
        }
        CHECK(s->cars().size() == size_t(kCars));
        if (s->cars().size() != size_t(kCars)) continue;
        ++ran;
        for (int i = 0; i < kCars; ++i) {
            const race::CarState& c = s->cars()[size_t(i)];
            sim::GroundHit h;
            CHECK(s->ground().cast_down({c.position.x, c.position.y + 3.0f, c.position.z}, h));
            CHECK(std::fabs(h.point.y - c.position.y) < 0.25f);
            const sim::Entry& e = entries[size_t(i)];
            if (e.line_start) { // (the car stands on the line's place: the set-up's distance, not the grid's)
                const auto& r = s->record(size_t(i));
                CHECK(std::fabs(r.pos.x.host() - e.line_start->x.host()) < 0.2f);
                CHECK(std::fabs(-r.pos.y.host() + e.line_start->y.host()) < 0.2f);
            } else {
                float want = float(sim::rules::rolling_start_distance(offset, spacing, kCars, i == 0 ? kCars - 1 : i - 1));
                if (want < 0) want += road->length;
                const float d0 = std::fabs(c.course_v - want);
                CHECK(std::min(d0, road->length - d0) < 2.0f);
            }
            for (int j = 0; j < i; ++j) {
                const course::Vec3 q = s->cars()[size_t(j)].position;
                CHECK(std::hypot(c.position.x - q.x, c.position.z - q.z) >= 2.0f);
            }
        }
    }
    CHECK(ran > 0);
}

TEST(race_first_line_extension_nearest_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const std::vector<std::string> names(32, "ka_01");
    std::unique_ptr<sim::Session> s = sim::Session::open(*disc, "highspeedring", names);
    CHECK(s && s->cars().size() == 32);
    if (!s || s->cars().size() != 32) return;
    const std::optional<Bytes> data = disc->volume().read(*disc->volume().find("crs/highspeedring"));
    const course::CourseFile file = course::CourseFile::parse(*data);
    const auto road = course::course_road(file, *data);
    CHECK(road.has_value());
    if (!road) return;
    db::SpecDb db = sim::ai::open_specdb(*disc);
    race::StartCourse starts(*road, file.section(*data, course::kSlotRunway), race::course_start(db, "highspeedring").way);
    const race::StartRace& r = starts.set_race(race::Conductor::Other, {}, -1);
    const std::optional<course::AiData> ai = sim::ai::Field::read(*disc, "highspeedring");
    CHECK(ai.has_value());
    if (!ai) return;
    const sim::Program program = sim::Program::load(*disc);
    starts.add_lines(*ai, sim::ai::Tables::load(program));
    CHECK(r.lines != nullptr);
    for (size_t i = 0; i < s->cars().size(); ++i) {
        const int place = int(i);
        const course::Vec3 pos = s->cars()[i].position;
        const float v = s->cars()[i].course_v;
        const race::PlannedStart p;
        const int line = race::first_line(r, p, false, place, program, v, &pos);
        if (i < road->grid.size()) {
            CHECK(line == race::first_line(r, p, false, place, program)); // original places unchanged
        } else {
            CHECK(r.lines->has(line)); // extension starts on an existing line
            CHECK(race::first_line(r, p, true, place, program, v, &pos) == 7); // pad car unchanged
        }
    }
}

TEST(race_standing_start_ai_grid_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    for (const char* course : {"highspeedring", "akasaka", "r_akasaka", "yosemite_dirt", "nursnow", "icerace", "apricot", "r_grandcanyon", "smtsouth"}) {
        if (!disc->volume().find(std::string("crs/") + course + ".ad")) continue;
        const std::vector<std::string> six(6, "ka_01");
        // Use the same conservative capacity query as the race when a listed course cannot hold 32 cars.
        const gt3r::Volume::Entry* file = disc->volume().find(std::string("crs/") + course);
        const Bytes data = disc->volume().read(*file);
        const course::CourseFile parsed = course::CourseFile::parse(data);
        const auto road = course::course_road(parsed, data);
        if (!road || road->grid.empty()) continue;
        sim::RoadGround ground(*road);
        sim::GroundHit start_hit;
        int material = 0;
        bool have = false;
        for (const auto& p : road->grid) if (ground.at_place(p.pos, start_hit)) { material = start_hit.material; have = true; break; }
        if (!have) continue;
        db::SpecDb db = sim::ai::open_specdb(*disc);
        const sim::StartGridResult capacity = sim::build_start_grid(
            {&ground, &*road, material, race::course_start(db, course).way, 32,
             sim::kGridCapacityCarHalfWidth, sim::kGridCapacityCarLength});
        const int wide_count = std::min(32, int(capacity.places.size()));
        if (wide_count <= 6) continue;
        const std::vector<std::string> wide(size_t(wide_count), "ka_01");
        const sim::ai::FieldRun base = sim::ai::run_field(*disc, course, six, 1, {}, 3.0);
        const sim::ai::FieldRun big = sim::ai::run_field(*disc, course, wide, 1, {}, 3.0);
        CHECK(big.cars.size() == size_t(wide_count));
        if (big.cars.size() != size_t(wide_count)) continue;
        int base_walls = 0, base_off = 0, base_spins = 0, big_walls = 0, big_off = 0, big_spins = 0;
        for (const auto& c : base.cars) base_walls += c.incidents.wall_hits, base_off += c.incidents.off_road, base_spins += c.incidents.spins;
        for (const auto& c : big.cars) big_walls += c.incidents.wall_hits, big_off += c.incidents.off_road, big_spins += c.incidents.spins;
        CHECK(big_walls <= base_walls);
        CHECK(big_off <= base_off);
        CHECK(big_spins <= base_spins);
    }
}

// Apricot Hill's grid extends alongside the pit entry, whose apron widens the road's run on the pit side. A 32-car field's
// rear rows must launch along the straight without hitting the pit wall or reaching the pit lane.
TEST(race_standing_start_apricot_pit_entry_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb db = sim::ai::open_specdb(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const gt3r::Volume* vol = &disc->volume();
    const auto read = [vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    };
    const std::string course = "apricot";
    const std::optional<Bytes> data = read("crs/" + course);
    CHECK(data.has_value());
    if (!data) return;
    const course::CourseFile file = course::CourseFile::parse(*data);
    const std::optional<course::Runway> road = course::course_road(file, *data);
    CHECK(road.has_value());
    if (!road) return;
    const race::CourseStart cs = race::course_start(db, course);
    race::StartCourse starts(*road, file.section(*data, course::kSlotRunway), cs.way);
    const std::vector<u8> row(151, 0);
    starts.set_race(race::Conductor::Other, row, -1);
    const std::optional<course::AiData> ai = sim::ai::Field::read(read, course);
    CHECK(ai.has_value());
    if (!ai) return;
    starts.add_lines(*ai, sim::ai::Tables::load(program));
    const race::StartRace& r = starts.race();
    std::vector<sim::Entry> entries(32);
    std::vector<race::PlannedStart> plans;
    for (size_t i = 0; i < entries.size(); ++i) {
        CHECK(sim::stock_car(db, program, "ka_01", entries[i].equipment));
        entries[i].grid_place = int(i), entries[i].control = 2, entries[i].driver = 1;
        plans.push_back(race::plan_start(r, i, int(i)));
        race::put_start(entries[i], r, plans.back(), false, int(i), program);
    }
    sim::Session::Options options;
    options.hold_steps = 0;
    const std::unique_ptr<sim::Session> session =
        std::make_unique<sim::Session>(db, program, std::make_shared<const course::Runway>(*road), entries, sim::course_row(db, course), &options);
    std::vector<size_t> computer(entries.size());
    for (size_t i = 0; i < computer.size(); ++i) computer[i] = i;
    const std::unique_ptr<sim::ai::Field> field = sim::ai::Field::open(*disc, course, *session, computer, sim::ai::Pace{});
    for (size_t i = 0; i < entries.size(); ++i) {
        field->start_line(i, race::first_line(r, plans[i], false, int(i), program, session->cars()[i].course_v, &session->cars()[i].position));
        session->set_driver_aids(i, field->params(i).aids, field->params(i).grip);
    }
    field->apply_start_delays(*session);
    std::vector<race::CarInput> inputs(entries.size());
    for (u32 left = 120; left > 0; --left) field->step(*session, inputs, -1, left);
    bool on_pit_lane = false;
    for (int step = 0; step < 360; ++step) { // 6 s
        field->step(*session, inputs);
        for (size_t i = 0; i < entries.size(); ++i) {
            const int kind = field->kind(i);
            if ((kind >= 2 && kind <= 4) || (session->record(i).x535 & 0x10)) on_pit_lane = true;
        }
    }
    CHECK(!on_pit_lane);
    for (size_t i = 0; i < entries.size(); ++i) CHECK(field->incidents(i).wall_hits == 0);
}

// A course whose road grid has one place: its extension places still choose the nearest line to their start.
TEST(race_first_line_one_place_grid_disc) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs()) if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    const std::optional<Bytes> data = disc->volume().read(*disc->volume().find("crs/testcourse_200m"));
    const course::CourseFile file = course::CourseFile::parse(*data);
    const auto road = course::course_road(file, *data);
    CHECK(road.has_value());
    if (!road) return;
    CHECK(road->grid.size() == 1);
    if (road->grid.size() != 1) return;
    db::SpecDb db = sim::ai::open_specdb(*disc);
    race::StartCourse starts(*road, file.section(*data, course::kSlotRunway), race::course_start(db, "testcourse_200m").way);
    const race::StartRace& r = starts.set_race(race::Conductor::Other, {}, -1);
    const std::optional<course::AiData> ai = sim::ai::Field::read(*disc, "testcourse_200m");
    CHECK(ai.has_value());
    if (!ai) return;
    const sim::Program program = sim::Program::load(*disc);
    starts.add_lines(*ai, sim::ai::Tables::load(program));
    CHECK(r.lines != nullptr);
    if (!r.lines) return;
    const race::PlannedStart p;
    bool checked = false;
    for (const sim::ai::LinePoint& point : r.lines->line(1)) {
        float x1 = 0, y1 = 0, h1 = 0, xm = 0, ym = 0, hm = 0;
        if (!r.lines->evaluate(1, 0, point.dist, x1, y1, h1)) continue;
        if (!r.lines->evaluate(sim::ai::CourseLines::kMain, 0, point.dist, xm, ym, hm)) continue;
        if (std::hypot(x1 - xm, y1 - ym) < 1.0f) continue;
        const course::Vec3 pos{x1, 0.0f, -y1};
        CHECK(race::first_line(r, p, false, 1, program, point.dist, &pos) == 1);
        checked = true;
        break;
    }
    CHECK(checked);
}
