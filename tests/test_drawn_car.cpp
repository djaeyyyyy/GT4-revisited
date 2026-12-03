// The drawn car on the session's race: the body where the game draws it and each wheel from the body's frame by its
// suspension's travel (sim::Session::publish; docs/specs/physics.md "What runs where").

#include "test_framework.h"

#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/car_pose.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/race/car_visual.h"
#include "gt4r/race/rail_simulation.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/session.h"

#include <algorithm>
#include <cmath>
#include <cstdio>

using namespace gt4r;

TEST(drawn_car_rides_its_suspension) {
    Disc* disc = nullptr;
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && sim::Program::load(*d).known()) disc = d;
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    gt3r::Volume* vol = &disc->volume();
    db::SpecDb sdb([vol](const std::string& path) -> std::optional<Bytes> {
        const gt3r::Volume::Entry* e = vol->find(path);
        return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
    }, [vol](const std::string& dir) { return vol->list_dir(dir); });
    // The Impreza WRC on Grand Canyon's dirt (bumps of 14 .. 20 mm: its tires leave and meet the road every step or two) and
    // on Tsukuba's tarmac, 15 s each after 10 s.
    for (const char* course : {"grandcanyon", "tsukuba"}) {
        const std::string car = "impreza_wrc_03";
        const auto s = sim::Session::open(*disc, course, std::span<const std::string>(&car, 1));
        const race::CarSpec spec = race::read_car_spec(sdb, car);
        const race::RailLine line(s->ground().road());
        double n = 0, step2 = 0, worst_raise = 0, worst_across = 0, above = 0, loaded = 0;
        float last[4]{};
        for (int i = 0; i < 60 * 25; ++i) {
            race::CarInput in = race::follow_line(line, s->cars()[0], 0, 0.8f);
            s->step_once(std::span<const race::CarInput>(&in, 1));
            if (i < 600) continue;
            const race::CarState& c = s->cars()[0];
            CHECK(c.body_placed);
            const gt3r::render::Vec3 up{c.up.x, c.up.y, c.up.z};
            const gt3r::render::Mat4 m = race::body_matrix(c, spec);
            worst_raise = std::max(worst_raise, double(std::fabs(gt3r::render::dot({m.m[12] - c.position.x, m.m[13] - c.position.y, m.m[14] - c.position.z}, up))));
            const auto& r = s->record(0);
            for (int w = 0; w < 4; ++w) {
                const race::Vec3& o = c.wheels[w].center;
                const float h = gt3r::render::dot({o.x - c.position.x, o.y - c.position.y, o.z - c.position.z}, up);
                if (n > 0) step2 += double(h - last[w]) * (h - last[w]);
                last[w] = h;
                const auto& wh = r.w[size_t(w)];
                const float hx = r.pos.x.host() + wh.hub.x.host(), hz = -(r.pos.y.host() + wh.hub.y.host());
                worst_across = std::max(worst_across, std::hypot(double(o.x - hx), double(o.z - hz)));
                if (c.wheels[w].on_ground) above += double(o.y - wh.ground.host() - wh.bump.host() - r.p.tire_radius[size_t(w >> 1)].host()), ++loaded;
            }
            ++n;
        }
        const double rms = std::sqrt(step2 / (4 * n)), sits = above / loaded;
        std::printf("  %s: the body's raise at most %.4f m; the wheels' height on the body from step to step %.4f m rms; a loaded wheel above its road "
                    "by %.4f m; from its hub across the road at most %.3f m\n",
                    course, worst_raise, rms, sits, worst_across);
        // The body is drawn where the simulation has it (no seat on the wheels); the wheels follow their suspension's travel
        // whether their tires are loaded or not (two rules, one for each, made them jump 2 .. 5 cm a step on dirt: 17 mm rms);
        // a loaded wheel stands on its road, its own bump in it; a wheel stays at its hub.
        CHECK(worst_raise == 0);
        CHECK(rms < (course[0] == 'g' ? 0.012 : 0.003));
        CHECK(std::fabs(sits) < 0.005);
        CHECK(worst_across < 0.1);
    }
}

// The ground the shadows lie on is the road under the wheels, a car in the air too: the simulation's ground heights where
// the state gives them, else the highest surface at or below each wheel's center, else the tire's lowest point
// (race::wheel_ground; docs/formats/model.md "A car in a race").
TEST(drawn_car_shadow_stays_on_the_road) {
    // A level road at height 3 (x -10 .. 10, z 0 .. 20) under a bridge at height 9.
    course::Runway road;
    auto quad = [&](float x0, float x1, float z0, float z1, float y) {
        const u16 b = u16(road.vertices.size());
        for (const auto& [x, z] : {std::pair{x0, z0}, std::pair{x1, z0}, std::pair{x1, z1}, std::pair{x0, z1}}) {
            course::Runway::Vertex v;
            v.pos = {x, y, z};
            road.vertices.push_back(v);
        }
        road.triangles.push_back({{b, u16(b + 2), u16(b + 1)}, 0, 0, 0});
        road.triangles.push_back({{b, u16(b + 3), u16(b + 2)}, 0, 0, 0});
    };
    quad(-10, 10, 0, 20, 3);
    quad(-10, 10, 0, 20, 9);
    const float radius[2] = {0.3f, 0.32f};
    // Level, its tires' lowest points 2 m over the road: wheels at x = +-0.8, z = 9 and 11.
    race::CarState s;
    for (int w = 0; w < 4; ++w) {
        s.wheels[w].center = {(w & 1) ? 0.8f : -0.8f, 5 + radius[w / 2], w < 2 ? 11.0f : 9.0f};
        s.wheels[w].on_ground = false;
    }
    gt3r::render::Vec3 g[4];
    race::wheel_ground(s, radius, &road, g);
    for (int w = 0; w < 4; ++w) {
        CHECK(std::fabs(g[w].y - 3) < 1e-4f);
        CHECK(std::fabs(g[w].x - s.wheels[w].center.x) < 1e-5f && std::fabs(g[w].z - s.wheels[w].center.z) < 1e-5f);
    }
    // Without a road (the menus' stage), and off the road's edge: the tires' lowest points.
    race::wheel_ground(s, radius, nullptr, g);
    for (int w = 0; w < 4; ++w) CHECK(std::fabs(g[w].y - 5) < 1e-4f);
    s.wheels[1].center.x = 30;
    race::wheel_ground(s, radius, &road, g);
    CHECK(std::fabs(g[0].y - 3) < 1e-4f && std::fabs(g[1].y - 5) < 1e-4f);
    // The simulation's own ground heights where it gives them (a wheel over the gap keeps its last one), road or none.
    for (int w = 0; w < 4; ++w) s.wheels[w].ground = 2.5f, s.wheels[w].ground_given = true;
    race::wheel_ground(s, radius, &road, g);
    for (int w = 0; w < 4; ++w) CHECK(std::fabs(g[w].y - 2.5f) < 1e-5f);
    race::wheel_ground(s, radius, nullptr, g);
    CHECK(std::fabs(g[1].y - 2.5f) < 1e-5f);
}
