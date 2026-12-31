// The race's sparks and leaves (race/race_particles.h).

#include "gt4r/photo/film.h"
#include "gt4r/race/race_particles.h"
#include "gt4r/sim/ground.h"
#include "base/config.h"
#include "vfs/vfs.h"
#include "test_framework.h"

#include <cmath>
#include <cstring>
#include <vector>

using namespace gt4r;
namespace render = gt3r::render;

namespace {

// A flat road at height 2, 200 m across, all of one material and one set of flags.
course::Runway flat_road(u8 material, u8 flags) {
    course::Runway r;
    r.vertices.resize(4);
    r.vertices[0].pos = {-100, 2, -100}, r.vertices[1].pos = {-100, 2, 100}, r.vertices[2].pos = {100, 2, -100}, r.vertices[3].pos = {100, 2, 100};
    for (course::Runway::Vertex& v : r.vertices) v.b = 51; // a light of 0.2
    course::Runway::Triangle a, b;
    a.v = {0, 1, 2}, b.v = {2, 1, 3};
    a.bits = b.bits = material, a.kind = b.kind = flags;
    r.triangles = {a, b};
    return r;
}

// A car facing -z at `kmh`.
race::CarState car_at(float kmh) {
    race::CarState s;
    s.forward = {0, 0, -1};
    s.velocity = {0, 0, -kmh / 3.6f};
    for (race::WheelState& w : s.wheels) w.center = {0, 2.3f, 0};
    return s;
}

int sparks(bool prologue, u8 material, float kmh, float depth) {
    race::RaceParticles p(prologue);
    const render::Vec3 point{0, 0, 1.3f};
    p.emit_sparks(car_at(kmh), render::translate({0, 2.0f - depth, 0}), {&point, 1}, nullptr, flat_road(material, 0));
    return p.particles().active();
}

} // namespace

TEST(race_particles_road_point) {
    const auto g = race::road_point(flat_road(7, 0x21), 3, 4, 3);
    CHECK(g && std::fabs(g->height - 2) < 1e-4f && std::fabs(g->normal.y - 1) < 1e-4f && std::fabs(g->d + 2) < 1e-4f);
    CHECK(g && std::fabs(g->light - 0.2f) < 1e-3f && g->material == 7 && g->flags == 0x21);
    CHECK(!race::road_point(flat_road(7, 0), 3, 4, 1)); // (the road is above the point)
}

// 5 to 20 sparks by the depth (200 a metre) from 100 km/h on, on each game's paved materials.
TEST(race_particles_spark_gates) {
    CHECK(sparks(false, 0, 120, 0.001f) == 5);
    CHECK(sparks(false, 0, 120, 0.0524f) == 10);
    CHECK(sparks(false, 0, 120, 0.5f) == 20);
    CHECK(sparks(false, 0, 120, -0.01f) == 0);
    CHECK(sparks(false, 0, 99, 0.05f) == 0);
    for (u8 m = 0; m < 16; ++m) {
        const bool both = m == 0 || m == 1 || m == 7 || m == 9;
        CHECK((sparks(false, m, 120, 0.05f) > 0) == (both || (m >= 10 && m <= 12)));
        CHECK((sparks(true, m, 120, 0.05f) > 0) == both);
    }
}

// The sparks start 5 cm over the plane under the wheels in Gran Turismo 4, over the road in Prologue; all are gone in 2 s.
TEST(race_particles_spark_plane) {
    const render::Vec3 point{0, 0, 0};
    const render::Mat4 ground = render::translate({0, 1.9f, 0});
    for (bool prologue : {false, true}) {
        race::RaceParticles p(prologue);
        p.emit_sparks(car_at(200), render::translate({0, 1.95f, 0}), {&point, 1}, &ground, flat_road(0, 0));
        CHECK(p.particles().active() > 0);
        const auto& s = p.particles().pool()[size_t(p.particles().first())];
        CHECK(std::fabs(s.pos.y.host() - (prologue ? 2.05f : 1.95f)) < 1e-3f);
        CHECK(s.size.host() < 0.02f);
        for (int i = 0; i < 125; ++i) p.update();
        CHECK(p.particles().active() == 0);
    }
}

// Leaves only off ground with the flag, from a wheel slipping fast enough; a spinning wheel throws them back and up, a locked
// one ahead; they fall to the ground and are gone.
TEST(race_particles_leaves) {
    auto throw_leaves = [](race::RaceParticles& p, u8 flags, float slip) {
        race::CarState s = car_at(0);
        for (race::WheelState& w : s.wheels) w.slip_speed = slip;
        const course::Runway road = flat_road(2, flags);
        for (int i = 0; i < 4; ++i) p.emit_leaves(s, road);
        return p.particles().active();
    };
    race::RaceParticles none;
    CHECK(throw_leaves(none, 0, 10) == 0);
    CHECK(throw_leaves(none, 0x20, 1.9f) == 0);
    for (float slip : {10.0f, -10.0f}) {
        race::RaceParticles p;
        CHECK(throw_leaves(p, 0x20, slip) == 16);
        for (int k = p.particles().first(); k >= 0; k = p.particles().pool()[size_t(k)].next) {
            CHECK(p.particles().is_leaf(k));
            const auto& l = p.particles().leaves()[size_t(k)];
            CHECK(l.vel.z.host() * slip > 0 && l.vel.y.host() > 0); // (the car faces -z: back is +z)
            CHECK(std::fabs(l.shade.host() - 0.2f) < 1e-3f);
        }
        for (int i = 0; i < 1200; ++i) p.update();
        CHECK(p.particles().active() == 0);
        p.clear();
        CHECK(p.particles().leaves_on());
    }
}

TEST(race_particles_car_file_points) {
    Bytes f(0x100, u8(0));
    auto w = [&](size_t at, u32 v) { std::memcpy(f.data() + at, &v, 4); };
    std::memcpy(f.data(), "CAR4", 4);
    w(0x10, 0x40), w(0x70, 1), w(0x74, 0xC0), w(0xC8, 0x3F800000); // (info at 0x40: one point at 0xC0, z 1)
    const auto p = race::read_spark_points(f);
    CHECK(p.size() == 1 && p[0].x == 0 && p[0].z == 1);
    w(0x74, 0xFC); // past the end
    CHECK(race::read_spark_points(f).empty());
}

// A film's particles (PTCL): each spark and leaf written as the original does, newest first, and read back in the file's order
// at the bytes' precision; a payload that does not read leaves no particles.
TEST(race_particles_film_round_trip) {
    race::RaceParticles live;
    const render::Vec3 point{0, 0, 0};
    live.emit_sparks(car_at(200), render::translate({0, 1.95f, 0}), {&point, 1}, nullptr, flat_road(0, 0));
    race::CarState s = car_at(0);
    for (race::WheelState& w : s.wheels) w.slip_speed = 10;
    live.emit_leaves(s, flat_road(2, 0x20));
    live.update();
    const gt3r::sim::exact::Sparks& a = live.particles();
    const Bytes payload = photo::film::particles_payload(a);
    size_t leaves = 0, sparks = 0;
    for (int k = a.first(); k >= 0; k = a.pool()[size_t(k)].next) (a.is_leaf(k) ? leaves : sparks) += 1;
    CHECK(leaves == 4 && sparks >= 5);
    CHECK(payload.size() == 2 + leaves * 18 + sparks * 18);
    CHECK(payload.front() == 0 && payload.back() == 0);
    CHECK(payload[1] == (a.is_leaf(a.first()) ? 2 : 1));

    race::RaceParticles back;
    CHECK(photo::film::read_particles(payload, back.particles()));
    const gt3r::sim::exact::Sparks& b = back.particles();
    CHECK(b.active() == a.active());
    // The file's first (the newest) is put first, so it is the oldest of the pool read back.
    std::vector<int> order_a, order_b;
    for (int k = a.first(); k >= 0; k = a.pool()[size_t(k)].next) order_a.push_back(k);
    for (int k = b.first(); k >= 0; k = b.pool()[size_t(k)].next) order_b.push_back(k);
    for (size_t i = 0; i < order_a.size() && i < order_b.size(); ++i) {
        const int ka = order_a[i], kb = order_b[order_b.size() - 1 - i];
        CHECK(a.is_leaf(ka) == b.is_leaf(kb));
        if (a.is_leaf(ka)) {
            const auto &x = a.leaves()[size_t(ka)], &y = b.leaves()[size_t(kb)];
            CHECK(x.shape == y.shape && x.pos.y.host() == y.pos.y.host() && std::fabs(x.shade.host() - y.shade.host()) < 1.0f / 255);
            CHECK(std::fabs(std::remainder(x.angle.x.host() - y.angle.x.host(), 6.2831853f)) < 3.1416f / 128 + 1e-5f);
            CHECK(y.vel.x.host() == 0 && y.vel.y.host() == 0 && y.normal.y.host() == 1);
        } else {
            const auto &x = a.pool()[size_t(ka)], &y = b.pool()[size_t(kb)];
            CHECK(x.pos.x.host() == y.pos.x.host() && x.pos.z.host() == y.pos.z.host());
            CHECK(std::fabs(x.vel.z.host() - y.vel.z.host()) <= 0.25f || std::fabs(y.vel.z.host()) >= 31.75f);
            CHECK(std::fabs(x.size.host() - y.size.host()) < 0.02f / 256 && std::fabs(x.life.host() - y.life.host()) < 1.0f / 128);
            CHECK(y.life.host() == y.total.host() && y.inv_mass.host() == 1);
        }
    }
    race::RaceParticles none;
    Bytes bad = payload;
    bad[1] = 7;
    CHECK(!photo::film::read_particles(bad, none.particles()) && none.particles().active() == 0);
    CHECK(photo::film::read_particles(photo::film::no_particles(), none.particles()) && none.particles().active() == 0);
}

// A car runs into a wall at x = 1.1 m, traveling along it toward -z. Exercise the solver, Lua example and effect pool together.
TEST(race_particles_wall_effect_mod) {
    using namespace sim::collide;
    auto road = flat_road(0, 0);
    road.wall_vertices = {{{1.1f, 2, 10}, 2}, {{1.1f, 2, -10}, 0xffff}};
    road.wall_indices = {0};
    road.triangles[0].flags = 1u << 24;
    sim::RoadGround ground(road);
    Walls walls(road, ground);
    std::vector<Body> bodies(1);
    Body& b = bodies.front();
    build(b, 0, F(2.f), F(2.f), F(2.f), F(1200.f), F(1600.f));
    b.hint = 0;
    b.cz = F(2.5f), b.cvx = F(10.f), b.cvy = F(30.f);
    std::vector<CarIn> inputs(1);
    inputs[0].dt = F(1.f / 60);
    std::vector<Hit> hits;
    step_all(bodies, inputs, walls, &hits);
    std::vector<gt3r::overlay::Contact> contacts;
    race::effect_contacts(bodies, hits, contacts);
    CHECK(!hits.empty() && !contacts.empty());
    if (contacts.empty()) return;
    const auto& c = contacts.front();
    CHECK(c.entry == 1 && c.other == 0 && !c.held && c.impulse > 0);
    CHECK(std::fabs(c.position.x - 1.1f) < .001f && c.position.y == 2.5f && c.normal.x < -.99f);
    CHECK(c.sliding_speed > 5);

    gt3r::IniDocument config;
    gt3r::Vfs fs(nullptr);
    fs.scan_mods(std::string(GT4R_SOURCE_DIR) + "/engine/gt3r/examples/mods", &config);
    gt3r::overlay::Host host;
    host.reload(&fs, config);
    const auto* mod = host.find("collision_sparks");
    CHECK(mod && mod->available() && host.contacts(contacts).empty());
    if (!mod) return;
    mod->allow(config, true);
    host.reload(&fs, config);
    auto emitted = host.contacts(contacts);
    CHECK(!emitted.empty());
    race::RaceParticles effects, stock;
    for (const auto& e : emitted) effects.emit(e, road);
    CHECK(effects.particles().active() > 0);
    if (effects.particles().active()) {
        const auto& p = effects.particles().pool()[size_t(effects.particles().first())];
        CHECK(p.pos.y.host() == 2.5f && p.plane_d.host() == -2.f);
    }
    for (int i = 0; i < 128; ++i)
        for (const auto& e : emitted) effects.emit(e, road);
    CHECK(effects.particles().active() == 128 && stock.particles().active() == 0);
    const render::Vec3 point{};
    stock.emit_sparks(car_at(120), render::translate({0, 1.95f, 0}), {&point, 1}, nullptr, road);
    CHECK(stock.particles().active() > 0);
    effects.clear();
    CHECK(effects.particles().active() == 0);
}

TEST(race_particles_contact_slip_and_holds) {
    using namespace sim::collide;
    std::vector<Body> bodies(2);
    auto& a = bodies[0];
    auto& b = bodies[1];
    b.car = 1;
    a.cvy = F(40.f), b.cvy = F(30.f);
    a.p[0].flags = 2, a.p[0].other = 1, a.p[0].edge = 7;
    a.p[0].ex = F(1.f), a.p[0].ey = F(3.f);
    b.p[7].ey = F(-2.f), b.p[0].ey = F(2.f);
    std::vector<gt3r::overlay::Contact> contacts;
    std::vector<Hit> hits{{1, 1, 15, F(1.f), 0, F(1.f), F(3.f), F(-15000.f), F()},
                          {0, 1, 0, F(1.f), 1, F(1.f), F(3.f), F(15000.f), F()}};
    race::effect_contacts(bodies, hits, contacts);
    CHECK(contacts.size() == 1 && contacts[0].impulse == 15000 && !contacts[0].held);
    race::effect_contacts(bodies, {}, contacts);
    CHECK(contacts.size() == 1 && contacts[0].held && contacts[0].entry == 1 && contacts[0].other == 2);
    CHECK(!contacts.empty() && contacts[0].normal.x == 1 && contacts[0].position.z == -3 && contacts[0].sliding_speed == 10);
    b.cvy = a.cvy;
    race::effect_contacts(bodies, {}, contacts);
    CHECK(contacts.size() == 1 && contacts[0].sliding_speed == 0);
    a.p[0].flags = 1, a.p[0].ty = F(1.f);
    race::effect_contacts(bodies, {}, contacts);
    CHECK(contacts.size() == 1 && !contacts[0].other && contacts[0].normal.x == -1 && contacts[0].sliding_speed == 40);
    a.p[0].flags = 0;
    race::effect_contacts(bodies, {}, contacts);
    CHECK(contacts.empty());
}
