// A license test's rules (the RACE row's bytes the race keeps) and the judge that ends the test, on
// made-up steps and on the events of GT4R_DISC.

#include "test_framework.h"

#include "gt4r/formats/db/race_events.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/license_rules.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/race/start_rule.h"
#include "gt4r/race/sections.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/formats/model/mdls.h"

#include <cmath>
#include <cstdio>

using namespace gt4r;

namespace {

race::LicenseRules rules(int kind, int pylons, int wall, int car) {
    race::LicenseRules r;
    r.kind = kind, r.pylons = pylons, r.wall_limit = wall, r.car_limit = car;
    return r;
}

} // namespace

TEST(race_license_hit_limits) {
    // 0x35FC10: 0 any hit fails, 255 none, else the truncated value at or over the limit.
    CHECK(race::hit_over(0, 0.01f));
    CHECK(!race::hit_over(255, 1e6f));
    CHECK(race::hit_over(8, 8.0f) && !race::hit_over(8, 7.99f));
    CHECK(race::hit_over(40, 40.5f) && !race::hit_over(40, 39.9f));
}

TEST(race_license_judge) {
    // A wall hit under the limit runs on; at the limit it fails with kind 4.
    {
        race::LicenseJudge j(rules(2, 0, 8, 40));
        race::LicenseStep s;
        s.wall_hit = 7.5f;
        CHECK(j.step(s) == race::LicenseFail::None);
        s.wall_hit = 8.2f;
        CHECK(j.step(s) == race::LicenseFail::Hit && j.bits() == 1);
        CHECK(j.step(s) == race::LicenseFail::None); // reported once
    }
    // A car hit: its strength x 100 against the car limit.
    {
        race::LicenseJudge j(rules(2, 0, 8, 40));
        race::LicenseStep s;
        s.car_hit = 0.39f;
        CHECK(j.step(s) == race::LicenseFail::None);
        s.car_hit = 0.41f;
        CHECK(j.step(s) == race::LicenseFail::Hit);
    }
    // A cone where the test counts none fails; where it counts them, they are counted and the count ends it.
    {
        race::LicenseJudge j(rules(1, 0, 0, 40));
        race::LicenseStep s;
        s.cones = 1;
        CHECK(j.step(s) == race::LicenseFail::Hit);
    }
    {
        race::LicenseJudge j(rules(3, 3, 8, 40));
        race::LicenseStep s;
        s.cones = 2;
        CHECK(j.step(s) == race::LicenseFail::None && j.cones() == 2 && !j.cones_done());
        s.cones = 4;
        CHECK(j.step(s) == race::LicenseFail::None && j.cones() == 3 && j.cones_done());
    }
    // Every wheel off the course fails (kind 3), but not on a loose course; three of four run on.
    {
        race::LicenseJudge j(rules(2, 0, 8, 40));
        race::LicenseStep s;
        s.wheels_off = 3;
        CHECK(j.step(s) == race::LicenseFail::None);
        s.wheels_off = 4, s.off_counts = false;
        CHECK(j.step(s) == race::LicenseFail::None);
        s.off_counts = true;
        CHECK(j.step(s) == race::LicenseFail::OffCourse && j.bits() == 2);
    }
    // Every wheel on the pit lane fails with kind 5, before the off-course rule.
    {
        race::LicenseJudge j(rules(2, 0, 8, 40));
        race::LicenseStep s;
        s.wheels_pit = 4, s.wheels_off = 4;
        CHECK(j.step(s) == race::LicenseFail::PitLane && j.bits() == 4);
    }
    // The time limit: counted while asked, started again otherwise; seconds left (-1 before the count).
    {
        race::LicenseRules r = rules(2, 0, 8, 40);
        r.time_limit = 2;
        race::LicenseJudge j(r);
        CHECK(j.seconds_left() == -1);
        for (int i = 0; i < 61; ++i) j.count_time(true);
        CHECK(j.seconds_left() == 1);
        for (int i = 0; i < 100; ++i) j.count_time(true);
        CHECK(j.seconds_left() == 0);
        j.count_time(false);
        CHECK(j.seconds_left() == -1);
    }
}

// The online public test's own rules of a license test: a limit of 0 is none, a wall's contact under the limit fails once it has
// lasted, and so does going the wrong way for five seconds in all.
TEST(race_license_online_test_rules) {
    std::vector<u8> row(151);
    row[0x44] = 3, row[0x8A] = 0, row[0x8B] = 40;
    const race::LicenseRules retail = race::LicenseRules::from_row(row), test = race::LicenseRules::from_row(row, true);
    CHECK(retail.wall_limit == 0 && retail.car_limit == 40 && test.wall_limit == 0xFF && test.car_limit == 40);
    race::LicenseStep wall, clear, back;
    wall.wall_hit = 0.5f, back.backward = true;
    CHECK(race::LicenseJudge(retail).step(wall) == race::LicenseFail::Hit);
    // Held against the wall: the 20th step of it fails.
    {
        race::LicenseJudge j(test);
        int steps = 1;
        while (steps < 100 && j.step(wall) == race::LicenseFail::None) ++steps;
        CHECK(steps == 20 && j.fail() == race::LicenseFail::Hit);
    }
    // A touch every 11 steps is one contact, every 12 steps a new one each time.
    for (const int gap : {11, 12}) {
        race::LicenseJudge j(test);
        for (int i = 0; i < 200; ++i) j.step(i % gap == 0 ? wall : clear);
        CHECK(j.failed() == (gap == 11));
    }
    // The wrong way: 300 steps in all, with steps the right way between them; before a hit of the same step.
    {
        race::LicenseJudge j(test), old(retail);
        for (int i = 0; i < 299; ++i) j.step(back), j.step(clear), old.step(back);
        CHECK(!j.failed());
        race::LicenseStep both = back;
        both.car_hit = 1;
        CHECK(j.step(both) == race::LicenseFail::WrongWay);
        old.step(back), old.step(back);
        CHECK(!old.failed());
    }
    CHECK(race::license_fail_mode(test, race::LicenseFail::WrongWay) == 2);
    // A pit surface counts strictly inside the pit line. Without pits, the same
    // four road hits fail as off-course. Open areas also skip the wrong-way count.
    race::LicenseRoad road;
    road.lap = 1000, road.pit_from = 900, road.pit_to = 1100;
    const auto pit = [&](float v) {
        race::LicenseStep s;
        s.wheels_pit = s.wheels;
        road.online_step(s, -1, v);
        return race::LicenseJudge(test).step(s);
    };
    CHECK(pit(900) == race::LicenseFail::None && pit(100) == race::LicenseFail::None);
    CHECK(pit(901) == race::LicenseFail::PitLane && pit(99) == race::LicenseFail::PitLane);
    CHECK(pit(500) == race::LicenseFail::None);
    road.has_pits = false;
    CHECK(pit(901) == race::LicenseFail::OffCourse);
    road.online_step(clear, 10, 9);
    CHECK(clear.backward);
    road.has_distance = false;
    road.online_step(clear, 10, 9);
    CHECK(!clear.backward);
    road.has_pits = true;
    CHECK(pit(901) == race::LicenseFail::OffCourse);
}

TEST(race_license_end_modes) {
    // 0x3F8818 / 0x3F8980: how the player's car ends (1 coasts down, 2 brakes to a stop, 3 drives on).
    race::LicenseRules stop = rules(1, 0, 0, 0); // B-1: a stop in the box
    CHECK(race::license_end_mode(stop) == (2));
    CHECK(race::license_end_mode(stop, false, true) == (1)); // (SCPS-17001 v1.05's 0x3F14A8: it coasts down)
    CHECK(race::license_fail_mode(stop, race::LicenseFail::Hit) == (1));       // past the box into a cone: it coasts down
    CHECK(race::license_fail_mode(stop, race::LicenseFail::OffCourse) == (1));
    CHECK(race::license_fail_mode(stop, race::LicenseFail::PitLane) == (2));
    race::LicenseRules lap = rules(3, 0, 0, 0);
    CHECK(race::license_end_mode(lap) == (3));
    CHECK(race::license_fail_mode(lap, race::LicenseFail::OffCourse) == (1)); // alone: coasts rather than drives on
    lap.opponents = 2;
    CHECK(race::license_fail_mode(lap, race::LicenseFail::OffCourse) == (3));
    CHECK(race::license_end_mode(rules(2, 0, 0, 0)) == (1));
    CHECK(race::license_end_mode(rules(6, 0, 0, 0)) == (3));
    CHECK(race::license_end_mode(rules(1, 100, 0, 0)) == (2)); // cones counted
    CHECK(race::license_end_mode(rules(3, 50, 0, 0)) == (2));
    race::LicenseRules forced = rules(1, 0, 0, 0);
    for (int k = 1; k <= 3; ++k) {
        forced.x41 = k;
        CHECK(race::license_end_mode(forced) == (k == 1 ? 3 : k == 2 ? 1 : 2));
    }
}

TEST(race_license_rules_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume* vol = &disc->volume();
        auto read = [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        };
        db::SpecDb sdb(read, [vol](const std::string& dir) { return vol->list_dir(dir); });
        const db::RaceEvents ev(sdb, read);
        // B-1: a stop in the box, any wall or cone touched fails, a car hit of 40.
        const std::optional<db::RaceEvent> b1 = ev.event("usl0b0001");
        CHECK(b1.has_value());
        if (!b1) continue;
        const race::LicenseRules r1 = race::LicenseRules::from_row(b1->bytes);
        CHECK(r1.kind == 1 && r1.opponents == 0 && r1.pylons == 0 && r1.wall_limit == 0 && r1.car_limit == 40);
        // B-5: a lap behind the pace car (kind 6, one other car), walls of 8 m/s.
        const race::LicenseRules r5 = race::LicenseRules::from_row(ev.event("usl0b0005")->bytes);
        CHECK(r5.kind == 6 && r5.opponents == 1 && r5.wall_limit == 8);
        // The coffee break's cones: 100 to knock down.
        const race::LicenseRules c2 = race::LicenseRules::from_row(ev.event("usl0c0002")->bytes);
        CHECK(c2.kind == 3 && c2.pylons == 100);
        // A race has no test kind.
        CHECK(!race::LicenseRules::from_row(ev.event("usrusa_0500")->bytes).any());
        // The loose courses' kind (COURSE +0x10): Grand Canyon's is 2 or 3, Tsukuba's not.
        const int gc = race::course_start(sdb, "grandcanyon").kind, ts = race::course_start(sdb, "tsukuba").kind;
        CHECK((gc == 2 || gc == 3) && ts != 2 && ts != 3);
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// The rows' target times tests/overlay_session.py expects a script to be told.
TEST(overlay_targets_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        const db::SpecDb::Reader read = test::reader(*disc);
        db::SpecDb sdb = sim::ai::open_specdb(*disc);
        const db::RaceEvents ev(sdb, read);
        const std::string region = ev.event("ukl0s0001") ? "uk" : "us";
        const auto expect = [&](const char* code, std::array<int, 3> ms) {
            const std::optional<db::RaceEvent> e = db::find_event(ev, code, region);
            CHECK(e.has_value());
            if (!e) return;
            for (size_t k = 0; k < 3; ++k) CHECK(int(e->target_ms[k]) == ms[k]);
        };
        expect("l0s0001", {137000, 141110, 146700});
        expect("l0c0002", {28510, 29919, 0}); // (a coffee break without a bronze time)
        expect("l0m0011", {0, 0, 0});
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 disc");
}

// The driving lines of the B and A licenses' tests (crs/bestline): one per test, each on its course's road.
TEST(license_driving_lines_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        gt3r::Volume* vol = &disc->volume();
        const auto read = [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        };
        db::SpecDb sdb(read, [vol](const std::string& dir) { return vol->list_dir(dir); });
        if (sdb.prologue()) continue;
        const db::RaceEvents events(sdb, read);
        int lines = 0;
        for (const char* license : {"l0b", "l0a"})
            for (int n = 1; n <= 16; ++n) {
                char code[16];
                std::snprintf(code, sizeof code, "%s%04d", license, n);
                const std::optional<db::RaceEvent> e = db::find_event(events, code, disc->info().region);
                CHECK(e.has_value());
                if (!e) continue;
                const std::optional<Bytes> set = read("crs/bestline/" + e->label), file = read("crs/" + e->course);
                CHECK(set && mdls::is_mdls(*set) && file);
                if (!set || !file) continue;
                const std::optional<course::Runway> road = course::course_road(course::CourseFile::parse(*file), *file);
                CHECK(road.has_value());
                if (!road) continue;
                const gt3r::scene::Model m = mdls::build_model(*set, {}, e->label);
                size_t vertices = 0, on = 0;
                for (const gt3r::scene::Mesh& mesh : m.meshes)
                    for (const gt3r::scene::Vertex& v : mesh.vertices) {
                        float y = 0;
                        ++vertices;
                        on += road->height_at(v.pos[0], v.pos[2], v.pos[1] + 1, y) && v.pos[1] - y > -0.1f && v.pos[1] - y < 0.3f;
                    }
                if (on * 10 < vertices * 9) std::printf("  %s on %s: %zu of %zu on the road", e->label.c_str(), e->course.c_str(), on, vertices), std::puts("");
                CHECK(vertices > 0 && on * 10 >= vertices * 9);
                ++lines;
            }
        CHECK(lines == 32);
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 disc");
}

TEST(race_split_points_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("crs/tsukuba");
        if (!e) continue;
        const Bytes data = disc->volume().read(*e);
        const course::CourseFile file = course::CourseFile::parse(data);
        // Tsukuba's two split points (the original's chase race shows T1 and T2 there).
        const std::vector<float> s = race::road_list(file.section(data, course::kSlotRunway), 0);
        CHECK(s.size() == 2 && std::fabs(s[0] - 505.9f) < 0.1f && std::fabs(s[1] - 1072.2f) < 0.1f);
        CHECK(race::road_list(file.section(data, course::kSlotRunway), 1).empty());
        ++ran;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}
