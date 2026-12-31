// The pit crew (race/pit_scene.h): the motions of pit/pit_001, and a stop of an R34 as the original's saved states have it
// (the men's places round the car in its box). On the discs of GT4R_DISC.
#include "test_framework.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/license_scene.h"
#include "gt4r/race/pit_scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>

using namespace gt4r;

namespace {
bool near(float a, float b, float tol = 0.003f) { return std::fabs(a - b) < tol; }

// `body` on each American disc of GT4R_DISC with its crew's file (pit/pit_001); skipped without one.
template <typename Body>
void each_us_pit(Body body) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("pit/pit_001");
        if (!e || disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        ++ran;
        body(disc, e);
    }
    if (!ran) SKIP("the American disc is not among GT4R_DISC");
}
} // namespace

TEST(pit_shared_box_visibility) {
    using race::PitScene;
    std::array<race::CarState, 4> cars{};
    std::array<PitScene::CarSizes, 4> sizes{};
    std::array<PitScene::Visit, 4> visits{{{0, 8, 100}, {1, 7, 500}, {2, 7, 200}, {3, 7, 500}}};
    const auto hidden = [&](size_t focus) { return PitScene::hidden_at_boxes(visits, cars, sizes, focus); };

    // Three sharing, with the fourth in another box. Changing cameras changes only the view.
    CHECK(hidden(0).to_ulong() == 0b1010);
    CHECK(hidden(3).to_ulong() == 0b0110);
    CHECK(hidden(1).to_ulong() == 0b1100);
    visits[2].hold = 500;
    std::reverse(visits.begin(), visits.end());
    CHECK(hidden(0).to_ulong() == 0b1100);
}

TEST(pit_shared_box_approach_and_departure) {
    using race::PitScene;
    std::array<race::CarState, 2> cars{};
    std::array<PitScene::CarSizes, 2> sizes{};
    std::array<PitScene::Visit, 2> visits{{{0, 4, 300}, {1, 4, 0}}};
    const auto hidden = [&](size_t focus) { return PitScene::hidden_at_boxes(visits, cars, sizes, focus); };
    cars[0].forward = {1, 0, 0}, cars[0].right = {0, 0, -1};
    sizes[0].front = 3, sizes[0].rear = 1;
    sizes[1].front = sizes[1].rear = 2;
    cars[1].position = {-4, 0, 0};
    CHECK(hidden(0).none());
    cars[1].position = {-2, 0, 0};
    CHECK(hidden(2).to_ulong() == 2);
    CHECK(hidden(1).to_ulong() == 1);
    visits[1].leaving = true;
    cars[1].position = {4, 0, 0};
    CHECK(hidden(2).to_ulong() == 1);
    CHECK(hidden(0).to_ulong() == 2);
    cars[1].position = {5, 0, 0};
    CHECK(hidden(2).none());
    cars[1].position = {0, 0, 3};
    CHECK(hidden(2).none());
    cars[1].position = {0, 0, 0};
    visits[0].hold = 0;
    CHECK(hidden(2).none());
}

TEST(pit_motion_sequences_disc) {
    each_us_pit([&](const std::unique_ptr<Disc>& disc, const gt3r::Volume::Entry* e) {
        const Bytes file = disc->volume().read(*e);
        std::map<std::string, menu::SkeletonMotion::Name> names;
        const auto motions = menu::SkeletonMotion::parse_all(ByteSpan(file).subspan(rd32(file, 4)), names);
        CHECK(motions.size() == 3);
        CHECK(names.count("tiremanLF_1seq") && names.count("tiremanRR_1seq") && names.count("fuelman_1seq") && names.count("lollipopman_1seq"));
        const auto& n = names["tiremanLF_1seq"];
        const auto& m = motions[size_t(n.object)];
        const auto& q = m.sequences[size_t(n.sequence)];
        // Held at its wait until the number comes past it, and at the work until the next.
        float t = 0;
        for (int i = 0; i < 1200; ++i) t = q.advance(t, 1 / 60.0f, 0);
        CHECK(q.at(t)->number == 0);
        for (int i = 0; i < 600; ++i) t = q.advance(t, 1 / 60.0f, 1);
        CHECK(q.at(t)->number == 1);
        float gun = 0, nut = 0;
        for (int i = 0; i < 1500; ++i) {
            const float was = t;
            t = q.advance(t, 1 / 60.0f, 2);
            gun += m.events(n.sequence, "wheel_gun", was, t, 1 / 60.0f);
            nut += m.events(n.sequence, "wheel_nut", was, t, 1 / 60.0f);
        }
        CHECK(gun > 0 && nut > 0);
        CHECK(t <= q.length + 0.001f);
        const auto nodes = m.nodes(m.pose(n.sequence, 0, 0.5f), gt3r::render::Mat4::identity());
        CHECK(nodes.count("gun") && nodes.count("tire0") && nodes.count("tire1"));
    });
}

// The crew and the license staff open on every disc, the European one's files named with "_PAL" after the name.
TEST(pit_files_every_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        gt3r::Volume& vol = disc->volume();
        const auto find = [&](const std::string& name) {
            const gt3r::Volume::Entry* e = vol.find(name);
            return e ? e : vol.find(name + "_PAL");
        };
        const gt3r::Volume::Entry* pit = find("pit/pit_001");
        const gt3r::Volume::Entry* license = find("pit/license_001");
        if (!pit && !license) continue; // (Prologue has neither)
        ++ran;
        CHECK(pit && license);
        if (!pit || !license) continue;
        bool opened = true;
        try {
            race::PitScene crew(nullptr, vol.read(*pit));
            race::LicenseScene staff(nullptr, vol.read(*license));
        } catch (const std::exception& e) {
            std::fprintf(stderr, "%s: %s\n", disc->info().serial.c_str(), e.what());
            opened = false;
        }
        CHECK(opened);
    }
    if (!ran) SKIP("no Gran Turismo 4 disc among GT4R_DISC");
}

TEST(pit_scene_stop_disc) {
    using race::PitScene;
    each_us_pit([&](const std::unique_ptr<Disc>& disc, const gt3r::Volume::Entry* e) {
        PitScene scene(nullptr, disc->volume().read(*e));
        PitScene::CarSizes s;
        s.width = 1.7798f, s.front = 2.262f, s.rear = 2.338f;
        s.tire_width[0] = s.tire_width[1] = 0.2f;
        s.tire_radius[0] = s.tire_radius[1] = 0.32f;
        s.filler = {0.85f, 0.684f, 1.832f}, s.filler_axis = {-1, 0, 0}; // (its filler's lid looks to the right)
        scene.set_car(0, s);
        PitScene::Car c;
        c.body = gt3r::render::Mat4::identity();
        c.body.m[12] = 100, c.body.m[13] = 0.3f;
        c.hub[0] = {-0.762f, 0.02f, -1.332f}, c.hub[1] = {0.762f, 0.02f, -1.332f};
        c.hub[2] = {-0.767f, 0.02f, 1.332f}, c.hub[3] = {0.767f, 0.02f, 1.332f};
        c.box = {0, 0, 0}, c.box_heading = -1.5708f, c.has_box = true;
        c.position = {100, 0.5f, 0};
        std::vector<std::string> sounds;
        const auto sound = [&](const char* n) { sounds.push_back(n); };
        const auto run = [&](int steps) {
            for (int i = 0; i < steps; ++i) scene.step({&c, 1}, 0, 1 / 60.0f, sound);
        };
        run(1);
        CHECK(!scene.active(0));
        c.stage = 1, c.kind = 2, c.service = 0x1C; // tires and fuel
        run(600);
        // (The places as the saved state has them, the random parts of them aside.)
        CHECK(near(scene.man(0, 0).pos.x, -1.04f, 0.1f) && near(scene.man(0, 0).pos.z, -1.332f));
        CHECK(near(scene.man(0, 4).pos.x, 2.24f, 0.1f));
        CHECK(near(scene.man(0, 5).pos.x, 1.708f) && near(scene.man(0, 5).pos.z, -3.262f));
        c.body.m[12] = 0, c.stage = 2, c.kind = 3, c.service = 0x1C0;
        run(60);
        CHECK(near(scene.man(0, 0).pos.x, -0.862f) && near(scene.man(0, 2).pos.x, -0.867f));
        CHECK(near(scene.man(0, 4).pos.x, 0.9899f) && near(scene.man(0, 4).pos.z, 1.832f) && near(scene.man(0, 4).heading, 4.71225f));
        c.stage = 3, c.refuelling = true;
        run(400);
        CHECK(scene.wheels_off(0) && scene.hose());
        // A replay seeks back into the work. The wheels, both camera poses and the next sounds must match
        // the first pass, even after the crew has packed up.
        const auto wheels = [&] {
            std::vector<gt3r::render::DrawItem> items;
            std::vector<PitScene::Wheel> carried;
            scene.add_items(items, carried, 0);
            std::vector<std::array<float, 16>> frames;
            for (const auto& w : carried) frames.push_back(w.frame.m);
            return frames;
        };
        const auto keyframe = scene.running();
        const auto working = wheels();
        CHECK(working.size() == 8);
        PitScene::CameraShot now, before;
        CHECK(scene.camera(0, now) && scene.camera(0, before, true));
        const size_t heard = sounds.size();
        const auto finish_stop = [&, box = c] {
            c = box;
            c.refuelling = false;
            run(700);
            PitScene::CameraShot end;
            CHECK(scene.camera(0, end));
            for (int k = 0; k < 4; ++k) CHECK(scene.man(0, k).done);
            c.stage = 5, c.kind = 4;
            run(60);
            c.stage = 0, c.kind = 5;
            run(2);
            CHECK(!scene.active(0));
            return end;
        };
        const auto end = finish_stop();
        bool gun = false, nut = false, tank = false;
        for (const std::string& n : sounds) gun |= n == "wheelgun", nut |= n == "dropnut", tank |= n == "oiltank";
        CHECK(gun && nut && tank);
        scene.set_running(keyframe);
        CHECK(scene.wheels_off(0) && scene.hose() && wheels() == working);
        PitScene::CameraShot shot;
        CHECK(scene.camera(0, shot) && shot.view.m == now.view.m);
        CHECK(scene.camera(0, shot, true) && shot.view.m == before.view.m);
        const auto first = sounds;
        sounds.resize(heard);
        shot = finish_stop();
        CHECK(shot.view.m == end.view.m && shot.shot == end.shot);
        CHECK(sounds == first);
        // No tires wanted: nobody at the wheels.
        c.stage = 1, c.kind = 2, c.service = 0x18;
        run(10);
        c.stage = 2, c.kind = 3;
        run(10);
        CHECK(scene.man(0, 0).idle && scene.man(0, 3).idle && !scene.man(0, 4).idle);
    });
}

// The pit's camera through a whole visit, on every Gran Turismo 4 disc: a second after the car comes on the pit's stretch it has
// the view, down the lane, at the box and on the way out; then the view down the rest of the lane until the car leaves it.
TEST(pit_scene_camera_disc) {
    using race::PitScene;
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("pit/pit_001");
        if (!e) e = disc->volume().find("pit/pit_001_PAL");
        if (!e) continue; // (Prologue)
        ++ran;
        PitScene scene(nullptr, disc->volume().read(*e));
        PitScene::CarSizes s;
        s.filler = {0.85f, 0.684f, 1.832f}, s.filler_axis = {-1, 0, 0}, s.known = true;
        scene.set_car(0, s);
        PitScene::Car c;
        c.has_box = true;
        const auto step = [&](float z, float speed) {
            c.body = gt3r::render::Mat4::identity();
            c.body.m[14] = z, c.position = {0, 0.5f, z}, c.velocity = {0, 0, -speed};
            c.hub[0] = {-0.762f, 0.02f, -1.332f}, c.hub[1] = {0.762f, 0.02f, -1.332f};
            c.hub[2] = {-0.767f, 0.02f, 1.332f}, c.hub[3] = {0.767f, 0.02f, 1.332f};
            scene.step({&c, 1}, 0, 1 / 60.0f, {});
        };
        PitScene::CameraShot shot;
        step(200, 20);
        CHECK(!scene.camera(0, shot));
        // The lane, 20 m/s: the race's own view for a second, then the pit's, which keeps by the car; the crew is not out yet.
        c.stage = 1, c.kind = 2, c.service = 0x1C;
        float z = 200;
        for (int i = 0; i < 50; ++i) step(z -= 20 / 60.0f, 20);
        CHECK(!scene.camera(0, shot));
        for (int i = 0; i < 250; ++i) {
            step(z -= 20 / 60.0f, 20);
            if (i < 20) continue;
            CHECK(scene.camera(0, shot) && !scene.active(0));
            CHECK(gt3r::render::length(shot.eye - c.position) < 15);
        }
        CHECK(scene.leaving_view(0) < 0);
        // The box.
        c.kind = 3, c.service = 0x1C0;
        for (int i = 0; i < 60; ++i) step(0, 0);
        CHECK(scene.camera(0, shot) && scene.active(0));
        for (int stage = 2; stage < 5; ++stage) {
            c.stage = stage;
            for (int i = 0; i < (stage == 3 ? 600 : 60); ++i) {
                step(0, 0);
                CHECK(scene.camera(0, shot) && scene.leaving_view(0) < 0);
            }
        }
        // Away: the pit's camera to 30 m from the box, then one place on the car to the lane's end.
        c.stage = 5, c.kind = 4, c.service = 0;
        for (z = 0; z > -29; z -= 0.25f) step(z, 15);
        CHECK(scene.camera(0, shot) && scene.leaving_view(0) < 0);
        for (z = -31; z > -32; z -= 0.25f) step(z, 15);
        CHECK(!scene.camera(0, shot));
        const int view = scene.leaving_view(0);
        CHECK(view == 0 || (view >= 21 && view <= 24));
        for (; z > -90; z -= 0.25f) step(z, 15);
        CHECK(scene.leaving_view(0) == view);
        c.stage = 0, c.kind = 5;
        step(z, 15);
        CHECK(scene.leaving_view(0) < 0 && !scene.camera(0, shot));
        // A start from the box (a qualifying run's): neither.
        scene.reset();
        c.stage = 5, c.kind = 4;
        for (int i = 0; i < 90; ++i) step(0, 0);
        CHECK(!scene.camera(0, shot) && scene.leaving_view(0) < 0);
    }
    if (!ran) SKIP("no Gran Turismo 4 disc among GT4R_DISC");
}

// The sounds' times of a stop against the original's recording (26-endurance/family_cup_bspec_pit_stop_whole_race.mp4, the
// effects found by their samples): tires and fuel, the hold counter's stages.
TEST(pit_scene_sounds_disc) {
    using race::PitScene;
    each_us_pit([&](const std::unique_ptr<Disc>& disc, const gt3r::Volume::Entry* e) {
        PitScene scene(nullptr, disc->volume().read(*e));
        PitScene::CarSizes s;
        s.tire_radius[0] = s.tire_radius[1] = 0.32f;
        s.filler = {0.85f, 0.684f, 1.832f}, s.filler_axis = {-1, 0, 0};
        scene.set_car(0, s);
        PitScene::Car c;
        c.body = gt3r::render::Mat4::identity();
        c.hub[0] = {-0.762f, 0.02f, -1.332f}, c.hub[1] = {0.762f, 0.02f, -1.332f};
        c.hub[2] = {-0.767f, 0.02f, 1.332f}, c.hub[3] = {0.767f, 0.02f, 1.332f};
        c.has_box = true;
        std::map<std::string, std::vector<float>> at;
        float now = 0;
        const auto sound = [&](const char* n) { at[n].push_back(now); };
        c.stage = 0;
        scene.step({&c, 1}, 0, 1 / 60.0f, sound);
        c.stage = 1, c.kind = 2, c.service = 0x1C;
        for (int i = 0; i < 300; ++i) scene.step({&c, 1}, 0, 1 / 60.0f, sound);
        c.kind = 3, c.service = 0x1C0;
        int refuel = 0;
        for (int hold = 0x2D0; hold > 0; --hold) {
            now = float(0x2D0 - hold) / 60;
            c.stage = hold >= 0x285 ? 2 : hold >= 0x3C ? 3 : 4;
            if (hold == 59) c.service = 0x200; // replay leaves the tires-on bit set
            // (the fuel went in for 1.7 s there)
            c.refuelling = c.stage == 3 && refuel++ < 102;
            scene.step({&c, 1}, 0, 1 / 60.0f, sound);
        }
        // Seconds after the first of them, two steps' room (the recording's effects are found to 10 ms).
        const auto is = [&](const char* n, std::vector<float> want) {
            std::vector<float>& t = at[n];
            CHECK(!t.empty());
            for (float w : want) {
                bool found = false;
                for (float x : t) found |= near(x - at["jackup"][0], w, 0.034f);
                CHECK(found);
            }
        };
        CHECK(at["jackup"].size() == 1 && at["jackdown"].size() == 1);
        is("oiltank", {1.25f, 2.95f});
        is("wheelgun", {1.50f, 1.85f, 1.89f, 1.97f, 8.38f, 8.69f, 8.81f});
        is("dropnut", {2.69f, 2.77f});
        is("droptire", {4.54f, 4.59f, 4.64f, 4.72f, 4.82f, 4.94f});
        CHECK(at["droptire"].size() == 8); // (two at once twice, as there)
    });
}

TEST(pit_car_files_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        ++ran;
        size_t cars = 0;
        gt3r::Volume& vol = disc->volume();
        for (const std::string& name : vol.list_dir("car/lod")) {
            const gt3r::Volume::Entry* e = vol.find("car/lod/" + name);
            if (!e) continue;
            const Bytes file = vol.read(*e);
            if (!car::CarFile::is_car(file)) continue;
            race::PitScene::CarSizes s;
            race::PitScene::read_car_file(file, s);
            ++cars;
            // A filler on the car, its direction a unit vector (or none).
            CHECK(std::fabs(s.filler.x) < 1.3f && s.filler.y > -0.3f && s.filler.y < 1.6f && std::fabs(s.filler.z) < 3.5f);
        }
        CHECK(cars == 807);
    }
    if (!ran) SKIP("the American disc is not among GT4R_DISC");
}

// The light on the roads: in the open everywhere but for some; the night's courses' lamps and their lists.
TEST(road_light_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t ran = 0;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        ++ran;
        size_t lamps = 0, dark = 0, lit = 0;
        for (const std::string name : {"tsukuba", "trialmt", "route5", "lasvegas", "paris_rally"}) {
            const gt3r::Volume::Entry* e = disc->volume().find("crs/" + name);
            CHECK(e != nullptr);
            if (!e) continue;
            const Bytes data = disc->volume().read(*e);
            const course::CourseFile file = course::CourseFile::parse(data);
            const course::Runway road = course::Runway::parse(file.section(data, course::kSlotRunway));
            lamps += road.lamps.size();
            for (const auto& v : road.vertices) {
                if (road.lamps.empty()) (v.b < 16 ? dark : lit) += 1;
                else CHECK(v.a < 0 || size_t(v.a) + road.lamps_per_list <= road.lamp_lists.size());
            }
            for (s16 n : road.lamp_lists) CHECK(n < s16(road.lamps.size()));
            float sun, sky;
            const auto& g = road.grid.at(0);
            CHECK(road.light_at(g.pos.x, g.pos.z, g.pos.y + 2, sun, sky) || name == "lasvegas");
            CHECK(sun >= 0 && sun <= 1 && sky >= 0 && sky <= 1);
        }
        CHECK(lamps == 296 + 71 + 215);
        CHECK(lit > dark && dark > 100);
    }
    if (!ran) SKIP("the American disc is not among GT4R_DISC");
}

namespace {
// Each node's place apart at two times of a sequence (the tire men's two clips halfway, m): the farthest.
float farthest(const menu::SkeletonMotion& m, int sequence, float a, float b) {
    const auto x = m.nodes(m.pose(sequence, a, 0.5f), gt3r::render::Mat4::identity());
    const auto y = m.nodes(m.pose(sequence, b, 0.5f), gt3r::render::Mat4::identity());
    float most = 0;
    for (const auto& [name, f] : x)
        if (const auto it = y.find(name); it != y.end())
            most = std::max(most, std::hypot(f.m[12] - it->second.m[12], f.m[13] - it->second.m[13], f.m[14] - it->second.m[14]));
    return most;
}
} // namespace

// The marks the crew waits at (two frames each): a man stands still in a mark's last frame, the pose the next movement begins
// from, with no sounds while he waits, and moves on from it a step into the next movement once his number comes.
TEST(pit_crew_marks_disc) {
    using race::PitScene;
    each_us_pit([&](const std::unique_ptr<Disc>& disc, const gt3r::Volume::Entry* e) {
        const Bytes file = disc->volume().read(*e);
        std::map<std::string, menu::SkeletonMotion::Name> names;
        const auto motions = menu::SkeletonMotion::parse_all(ByteSpan(file).subspan(rd32(file, 4)), names);
        const float dt = 1 / 60.0f;
        size_t marks = 0;
        for (const char* who : {"tiremanLF_1seq", "tiremanRF_1seq", "tiremanLR_1seq", "tiremanRR_1seq", "fuelman_1seq", "lollipopman_1seq"}) {
            const auto& n = names[who];
            const auto& m = motions[size_t(n.object)];
            const auto& q = m.sequences[size_t(n.sequence)];
            for (size_t i = 0; i < q.entries.size(); ++i) {
                const auto& mark = q.entries[i];
                if (mark.number < 0 || mark.duration >= 0.05f) continue;
                ++marks;
                const int want = mark.number;
                float t = mark.start;
                for (int s = 0; s < 120; ++s) {
                    const float was = t;
                    t = PitScene::hold_at_mark(q, was, q.advance(was, dt, want), want);
                    CHECK(q.at(t) == &mark);
                    if (s < 2) continue;
                    CHECK(t == was);
                    for (const char* ev : {"wheel_gun", "wheel_nut", "tire_sound2", "jack_up"}) CHECK(m.events(n.sequence, ev, was, t, dt) == 0);
                }
                CHECK(t > mark.start + mark.duration - dt && t < mark.start + mark.duration);
                if (i + 1 == q.entries.size()) continue;
                // On to the next movement: a step into it, its first frame being the one held.
                const auto& next = q.entries[i + 1];
                const float moved = PitScene::hold_at_mark(q, t, q.advance(t, dt, want + 1), want + 1);
                CHECK(q.at(moved) == &next);
                CHECK(moved > next.start && moved <= next.start + dt);
                if (std::string(who) == "tiremanLF_1seq" && want == 0) {
                    // (The mark's first frame has the left front man's upper arm 5 cm from where the next movement begins.)
                    CHECK(farthest(m, n.sequence, mark.start, next.start) > 0.04f);
                    CHECK(farthest(m, n.sequence, t, next.start) < 0.001f);
                }
            }
        }
        CHECK(marks == 15);
    });
}

// The wheels' nodes in every segment of their channels: through a whole stop each tire man's old wheel goes from the hub to the
// ground and his new one from the ground to the hub, never more than a hand's speed in a step.
TEST(pit_crew_wheels_disc) {
    using race::PitScene;
    each_us_pit([&](const std::unique_ptr<Disc>& disc, const gt3r::Volume::Entry* e) {
        const Bytes file = disc->volume().read(*e);
        std::map<std::string, menu::SkeletonMotion::Name> names;
        const auto motions = menu::SkeletonMotion::parse_all(ByteSpan(file).subspan(rd32(file, 4)), names);
        for (const char* who : {"tiremanLF_1seq", "tiremanRF_1seq", "tiremanLR_1seq", "tiremanRR_1seq"}) {
            const auto& n = names[who];
            const auto& m = motions[size_t(n.object)];
            const auto& q = m.sequences[size_t(n.sequence)];
            const auto at = [&](float t, const char* node) {
                const auto f = m.nodes(m.pose(n.sequence, t, 0.5f), gt3r::render::Mat4::identity()).at(node).m;
                return std::array<float, 3>{f[12], f[13], f[14]};
            };
            const auto apart = [](const std::array<float, 3>& a, const std::array<float, 3>& b) {
                return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
            };
            const std::array<float, 3> hub{0, 0.46f, 0};
            float t = 0, step = 0;
            CHECK(apart(at(t, "tire0"), hub) < 0.01f && apart(at(t, "tire1"), hub) > 1);
            for (int i = 0; i < 1100; ++i) {
                const int want = i < 120 ? 0 : i < 240 ? 1 : 2;
                const float was = t;
                t = PitScene::hold_at_mark(q, was, q.advance(was, 1 / 60.0f, want), want);
                for (const char* node : {"tire0", "tire1"}) step = std::max(step, apart(at(was, node), at(t, node)));
            }
            CHECK(q.at(t)->number == 2);
            CHECK(apart(at(t, "tire0"), hub) > 1 && apart(at(t, "tire1"), hub) < 0.01f);
            CHECK(step < 0.1f);
        }
    });
}
