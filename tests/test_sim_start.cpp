// The simulation's start and what a step publishes besides the cars' poses: a rolling start, the
// contacts of the collision step and the wheels' landings, on the Gran Turismo 4 disc of GT4R_DISC.

#include "test_framework.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/race/race_display.h"
#include "gt4r/sim/car_spec.h"
#include "gt4r/sim/ai/drivers.h"
#include "gt4r/sim/rules_start.h"
#include "gt4r/sim/session.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <memory>

using namespace gt4r;

namespace {

db::SpecDb open_db(Disc& disc) {
    gt3r::Volume* vol = &disc.volume();
    return db::SpecDb(
        [vol](const std::string& path) -> std::optional<Bytes> {
            const gt3r::Volume::Entry* e = vol->find(path);
            return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
        },
        [vol](const std::string& dir) { return vol->list_dir(dir); }, "american");
}

std::shared_ptr<const course::Runway> open_road(Disc& disc, const std::string& name) {
    const gt3r::Volume::Entry* e = disc.volume().find("crs/" + name);
    if (!e) return nullptr;
    const Bytes data = disc.volume().read(*e);
    const course::CourseFile file = course::CourseFile::parse(data);
    return std::make_shared<const course::Runway>(course::Runway::parse(file.section(data, course::kSlotRunway)));
}

Disc* full_disc() {
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) return d;
    return nullptr;
}

} // namespace

TEST(sim_rolling_start_places) {
    // The arcade race's rolling start at Tsukuba (the rule block's -400 m, 20 m apart, six cars): the last
    // place 400 m before the line, the first 300 m.
    CHECK(sim::rules::rolling_start_distance(-400, 20, 6, 5) == -400);
    CHECK(sim::rules::rolling_start_distance(-400, 20, 6, 0) == -300);
    // (the online public test: the player third of six at the offset, the cars behind further back)
    CHECK(sim::rules::rolling_start_distance(-400, 20, 3, 2) == -400 && sim::rules::rolling_start_distance(-400, 20, 3, 5) == -460);
}

TEST(sim_disc_rolling_start) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb sdb = open_db(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const std::shared_ptr<const course::Runway> road = open_road(*disc, "tsukuba");
    CHECK(road != nullptr);
    if (!road) return;
    // The field of the original's arcade race at Tsukuba, rolling at 80 km/h in single file.
    const char* labels[] = {"_1100_standard_type11_49", "z_act_70", "n360_67", "midget2_d_type_98", "s500_63", "ka_01"};
    std::vector<sim::Entry> e(6);
    for (int i = 0; i < 6; ++i) {
        CHECK(sim::stock_car(sdb, program, labels[i], e[size_t(i)].equipment));
        e[size_t(i)].grid_place = i;
        e[size_t(i)].start_speed = 80.0f / 3.6f;
        e[size_t(i)].start_distance = float(sim::rules::rolling_start_distance(-400, 20, 6, i));
    }
    sim::Session s(sdb, program, road, e);
    for (int i = 0; i < 6; ++i) {
        const race::CarState& c = s.cars()[size_t(i)];
        const auto& r = s.record(size_t(i));
        // Moving at the start's speed in a forward gear, the clutch locked, the engine turning with the wheels.
        CHECK(std::fabs(c.speed - 80.0f / 3.6f) < 0.01f);
        CHECK(c.gear >= 1 && r.clutch == 1 && c.engine_rpm > 1000);
        CHECK(std::fabs(r.w[0].rim_speed.host() - c.speed) < 0.01f);
        float v = 0;
        CHECK(s.ground().distance_along(c.position, v));
        float want = std::fmod(float(sim::rules::rolling_start_distance(-400, 20, 6, i)) + road->length, road->length);
        CHECK(std::fabs(v - want) < 6.0f);
        CHECK(c.contact == 0 && c.contact_kind == 0);
    }
    // Each car 20 m behind the one ahead, all facing the same way along the course.
    for (int i = 1; i < 6; ++i) {
        const course::Vec3 a = s.cars()[size_t(i - 1)].position, b = s.cars()[size_t(i)].position;
        CHECK(std::fabs(std::hypot(a.x - b.x, a.z - b.z) - 20.0f) < 3.0f);
        CHECK(s.cars()[size_t(i - 1)].forward.x * s.cars()[size_t(i)].forward.x + s.cars()[size_t(i - 1)].forward.z * s.cars()[size_t(i)].forward.z > 0.9f);
    }
    // Held in the rolling start (F + 0x467 = 1): driven on at full throttle, the cars keep the start's speed (the rolling
    // start's pace, 0x3F7880, well before the line).
    for (int i = 0; i < 6; ++i) CHECK(s.cars()[size_t(i)].rolling && s.record(size_t(i)).driver_kind == 1);
    std::vector<race::CarInput> in(6);
    for (race::CarInput& i : in) i.throttle = 1;
    for (int k = 0; k < 120; ++k) s.step_once(in);
    // (the Daihatsu Midget II short of it on the climb)
    for (const race::CarState& c : s.cars()) CHECK(c.speed > 15.0f && c.speed < 80.0f / 3.6f + 1.0f && c.up.y > 0.9f);
    // Let go (the conductor's virtual 20, 0x347928): the input is the driver's own again, the pace no longer caps.
    for (int i = 0; i < 6; ++i) s.release_start(i);
    for (int i = 0; i < 6; ++i) CHECK(!s.cars()[size_t(i)].rolling && s.record(size_t(i)).driver_kind == 0);
    for (int k = 0; k < 30; ++k) s.step_once(in);
    for (const race::CarState& c : s.cars()) CHECK(c.speed > 15.0f);
}

namespace {

// Grand Canyon's standing start: the Ford Ka on the second place, the Volkswagen Beetle on pole, the Ka without aids.
std::unique_ptr<sim::Session> canyon_start(Disc& disc, db::SpecDb& sdb, const sim::Program& program) {
    const std::shared_ptr<const course::Runway> road = open_road(disc, "grandcanyon");
    if (!road) return nullptr;
    std::vector<sim::Entry> e(2);
    if (!sim::stock_car(sdb, program, "ka_01", e[0].equipment) || !sim::stock_car(sdb, program, "_1100_standard_type11_49", e[1].equipment)) return nullptr;
    e[0].grid_place = 1, e[1].grid_place = 0;
    e[0].asm_on = e[0].tcs_on = false;
    return std::make_unique<sim::Session>(sdb, program, road, e);
}

} // namespace

TEST(sim_disc_start_countdown) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb sdb = open_db(*disc);
    const sim::Program program = sim::Program::load(*disc);
    std::unique_ptr<sim::Session> s = canyon_start(*disc, sdb, program);
    CHECK(s != nullptr);
    if (!s) return;
    // Set up on the grid (0x363B10) and held through the countdown's last two seconds: at rest, in first gear at idle,
    // held by the countdown (F + 0x4BC) and not by the hold counter, the session's time at 0.
    const auto& ka = s->record(0);
    CHECK(ka.race_hold == 1 && ka.hold == 0 && ka.gear == 1 && ka.clutch == 0);
    CHECK(std::fabs(ka.speed.host()) < 0.02f && ka.rpm > 600 && ka.rpm < 1000);
    CHECK(s->time() == 0.0);
    CHECK(s->gt4_record(0).input.wheel_type == 1 && ka.best_lap == 0x157529FF && ka.rank == 1);
    // A countdown of 90 steps with the throttle held: the engine revs, the car stays, the time stands.
    const gt3r::sim::exact::Vec3 at = ka.pos;
    std::vector<race::CarInput> in(2);
    in[0].throttle = 1;
    s->set_countdown(90);
    for (int k = 0; k < 90; ++k) s->step_once(in);
    CHECK(s->countdown() == 0 && s->time() == 0.0 && ka.race_hold == 1);
    CHECK(ka.rpm > 4000 && std::fabs(ka.pos.x.host() - at.x.host()) < 0.001f && std::fabs(ka.pos.y.host() - at.y.host()) < 0.001f);
    // START: both cars away.
    for (int k = 0; k < 120; ++k) s->step_once(in);
    CHECK(ka.race_hold == 0 && s->time() > 1.9 && ka.speed.host() > 1.0f);
}

TEST(sim_disc_start_pit_hold_and_place) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb sdb = open_db(*disc);
    const sim::Program program = sim::Program::load(*disc);
    std::unique_ptr<sim::Session> s = canyon_start(*disc, sdb, program);
    CHECK(s != nullptr);
    if (!s) return;
    // The hold counter (F + 0x4BA) as a caller's pit stop keeps it, 120 steps down to 0: the car stays under the throttle
    // while it runs.
    std::vector<race::CarInput> in(2);
    in[0].throttle = 1;
    const auto& ka = s->record(0);
    for (int k = 0; k < 120; ++k) {
        s->set_pit_hold(0, u16(120 - k));
        s->step_once(in);
        CHECK(ka.speed.host() < 0.5f);
    }
    s->set_pit_hold(0, 0);
    s->step_once(in);
    CHECK(ka.hold == 0);
    for (int k = 0; k < 120; ++k) s->step_once(in);
    CHECK(ka.speed.host() > 2.0f);
    // Put back standing where it is (the record's frame): at rest on its wheels, first gear, the engine stopped.
    const gt3r::ee::F x = ka.pos.x, y = ka.pos.y, z = ka.ground_pos.z, heading = ka.heading;
    s->place_standing(0, x, y, z, heading);
    CHECK(ka.speed.host() == 0.0f && ka.vel.x.host() == 0.0f && ka.gear == 1 && ka.rpm == 0 && ka.heading.bits == heading.bits);
    for (size_t w = 0; w < 4; ++w) CHECK(ka.g[w].miss == 0);
    CHECK(std::fabs(ka.pos.z.host() - (ka.ground_pos.z.host() + ka.up.z.host() * ka.p.cog_height.host())) < 1e-4f);
}

TEST(sim_disc_contacts) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    db::SpecDb sdb = open_db(*disc);
    const sim::Program program = sim::Program::load(*disc);
    const std::shared_ptr<const course::Runway> road = open_road(*disc, "testcourse_1000m");
    CHECK(road != nullptr);
    if (!road) return;
    // A car driving into one that stands: both see the other's contact; then on into the wall.
    sim::Entry e[2];
    CHECK(sim::stock_car(sdb, program, "viper_gts_99", e[0].equipment) && sim::stock_car(sdb, program, "nsx_r_02", e[1].equipment));
    e[0].grid_place = 0, e[1].grid_place = 1;
    sim::Session s(sdb, program, road, e);
    const course::Vec3 a0 = s.cars()[0].position, b0 = s.cars()[1].position;
    const size_t behind = (a0.x - b0.x) * s.cars()[1].forward.x + (a0.z - b0.z) * s.cars()[1].forward.z > 0 ? 1 : 0, ahead = 1 - behind;
    bool met = false;
    for (int i = 0; i < 600 && !met; ++i) {
        race::CarInput in[2];
        in[behind].throttle = 1;
        const race::CarState &c = s.cars()[behind], &t = s.cars()[ahead];
        const float dx = t.position.x - c.position.x, dz = t.position.z - c.position.z;
        in[behind].steer = std::clamp(std::atan2(dx * c.right.x + dz * c.right.z, std::max(dx * c.forward.x + dz * c.forward.z, 1.0f)) * 3.0f, -1.0f, 1.0f);
        s.step_once(in);
        const race::CarState &p = s.cars()[behind], &q = s.cars()[ahead];
        if (p.contact_kind == 2) {
            met = true;
            CHECK(p.contact > 0 && p.contact <= 1);
            CHECK(p.contact_car == int(ahead));
            CHECK(q.contact_kind == 2 && q.contact_car == int(behind) && q.contact > 0);
        }
    }
    CHECK(met);
}

TEST(sim_disc_loaded_moment_and_driver_places) {
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4 || !sim::Program::load(*disc).release_known()) continue;
        const std::string cars[] = {"rx7_r_br_01", "rx7_r_br_01"};
        auto s = sim::Session::open(*disc, "tsukuba", cars);
        sim::ai::SessionCars field(*s);
        int rank = -1;
        CHECK(!field.rank(0, rank)); // no race's places yet
        s->set_crossings(0, 1), s->set_crossings(1, 1);
        s->set_rank(0, 2), s->set_rank(1, 1);
        CHECK(field.rank(0, rank) && rank == 2);
        CHECK(field.rank(1, rank) && rank == 1);
        // No gate contains this car. Its saved distance is zero. A stale grid position would
        // put it ahead of cars already on the course when deciding whether to change lines.
        auto c = s->record(0);
        const auto x = s->gt4_record(0);
        CHECK(s->cars()[0].course_v != 0);
        c.pos.x = gt3r::ee::F(100000.0f);
        c.f3e4 = gt3r::ee::F();
        // A missed road query leaves the last triangle in the record.
        c.g[0].miss = 1;
        c.g[0].material = 5;
        c.g[0].flags = 0x20;
        s->load_moment(0, c, x);
        CHECK(s->record(0).f3e4.bits == 0 && s->cars()[0].course_v == 0);
        const auto& wheel = s->cars()[0].wheels[0];
        CHECK(!wheel.on_ground && wheel.material == 5 && wheel.surface == 0x20);
        ++ran;
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}

TEST(sim_disc_wall_contact) {
    Disc* disc = full_disc();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Straight on at full throttle into Tsukuba's first corner: the wall's contact, with no car named.
    const std::string cars[] = {"nsx_r_02"};
    const std::unique_ptr<sim::Session> s = sim::Session::open(*disc, "tsukuba", cars);
    race::CarInput in;
    in.throttle = 1;
    bool wall = false;
    for (int i = 0; i < 30 * 60 && !wall; ++i) {
        s->step_once({&in, 1});
        const race::CarState& c = s->cars()[0];
        if (c.contact_kind == 1) {
            wall = true;
            CHECK(c.contact > 0 && c.contact <= 1 && c.contact_car == -1);
        }
    }
    CHECK(wall);
}

TEST(sim_disc_rev_counter_faces_of_every_car) {
    // Every car's rev counter on every Gran Turismo 4 disc, as its set-up makes it (P +0x1074 the red line, +0x1075 the dial's
    // maximum: race_display.md "The per-car numbers"): a face the disc has for every language (Japan's disc has some faces only in
    // its JP and TW packs), and the red line inside the dial wherever the car runs past it. The Lister Storm V12 Race Car '99
    // (7,000 for both its red line and its rev limit in its ENGINE row) runs to 7,200: the 8,000 face, its red zone from 7,000.
    size_t ran = 0;
    for (const auto& owned : test::discs()) {
        Disc* disc = owned.get();
        if (disc->info().game != Game::GT4) continue;
        const sim::Program program = sim::Program::load(*disc);
        if (!program.known()) continue;
        ++ran;
        db::SpecDb sdb = open_db(*disc);
        const std::shared_ptr<const course::Runway> road = open_road(*disc, "tsukuba");
        const db::Labels* cars = sdb.labels("GENERIC_CAR");
        CHECK(road != nullptr && cars != nullptr);
        if (!road || !cars) continue;
        const auto read = [&](const std::string& path) {
            const gt3r::Volume::Entry* e = disc->volume().find(path);
            return e ? std::optional<Bytes>(disc->volume().read(*e)) : std::nullopt;
        };
        const std::shared_ptr<const gt3r::CoreImage> image = disc->program_image();
        const std::vector<race::DialFace> faces = race::read_rev_faces(image->program, image->load_address);
        CHECK(!faces.empty());
        std::map<std::string, int> by_face;
        size_t built = 0, no_zone = 0, past_end = 0;
        bool lister = false;
        for (const auto& [label, row] : cars->entries) {
            std::vector<sim::Entry> e(1);
            if (!sim::stock_car(sdb, program, label, e[0].equipment)) continue;
            sim::Session s(sdb, program, road, e);
            const sim::ParamBlock& p = s.params(0);
            const float red = float(p.b(0x1074)) * 100.0f, dial = float(p.b(0x1075)) * 1000.0f, limit = float(s.record(0).p.e.rev_limit);
            ++built;
            CHECK(red > 0 && dial > 0);
            const race::DialFace* f = race::pick_face(faces, dial);
            CHECK(f != nullptr);
            if (!f) continue;
            if (!by_face[f->picture]++) CHECK(race::find_dial_face(read, f->picture).has_value());
            if (red >= f->max) {
                ++no_zone;
                std::printf("  no red zone: %s, red line %.0f, runs to %.0f, dial %.0f\n", label.c_str(), red, limit, dial);
                if (limit > f->max) ++past_end;
            }
            if (label == "storm_v12_race_99") {
                lister = true;
                CHECK(limit == 7200 && red == 7000 && f->picture == "rev_8000");
            }
        }
        std::printf("  %s, %zu cars:", disc->info().serial.c_str(), built);
        for (const auto& [face, n] : by_face) std::printf(" %s %d", face.c_str(), n);
        std::printf("; %zu without a red zone\n", no_zone);
        CHECK(built > 600 && lister);
        CHECK(past_end == 0);
    }
    if (!ran) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}
