#include "gt4r/race/race_particles.h"

#include "formats/model/car_model.h"
#include "sim/exact/tick.h"
#include "sim/program.h"

#include <algorithm>
#include <bit>
#include <cmath>

namespace gt4r::race {

namespace {

namespace ex = gt3r::sim::exact;
namespace render = gt3r::render;
using F = gt3r::ee::F;
using render::Mat4;
using RVec = render::Vec3;

constexpr float kPi = 3.14159265f;

// Both programs' decimal constants are rounded toward zero, as this build's of the shared engine are.
constexpr gt3r::sim::Behaviour kFolded = gt3r::sim::release_behaviour(gt3r::sim::Program::ConceptGenevaAsia);

// The spark tuning (Gran Turismo 4's 0x3C2B20, Prologue's the same but the kick): the shared engine's but these.
ex::SparkRules spark_rules(bool prologue) {
    ex::SparkRules r = ex::spark_rules(kFolded);
    r.size_max = F::raw(0x3CA3D2D8);                // 0.019998 m
    r.density = F::raw(0x43960000);                 // 300
    if (!prologue) r.kick = F::raw(0x3C0B432A);     // 0.0084999
    return r;
}

ex::Vec3 exact(const RVec& v) { return {F(v.x), F(v.y), F(v.z)}; }
RVec host(const course::Vec3& v) { return {v.x, v.y, v.z}; }

// The road materials that spark: Gran Turismo 4's 0, 1, 7 and 9 .. 12, Prologue's 0, 1, 7 and 9.
bool sparks_on(u8 material, bool prologue) {
    return material == 0 || material == 1 || material == 7 || material == 9 || (!prologue && material >= 10 && material <= 12);
}

float plane_height(const RVec& n, float d, float x, float z) { return -(n.x * x + n.z * z + d) / n.y; }

} // namespace

std::vector<RVec> read_spark_points(ByteSpan file) {
    std::vector<RVec> out;
    if (file.size() < 0x14 || !gt3r::has_magic(file, "CAR4")) return out;
    const size_t info = rd32(file, 0x10);
    if (!info || info + 0x38 > file.size()) return out;
    const u32 n = rd32(file, info + 0x30);
    const size_t at = rd32(file, info + 0x34);
    for (size_t i = 0; i < n && i < 16 && at + 0x10 * (i + 1) <= file.size(); ++i) {
        auto f = [&](size_t k) { return std::bit_cast<float>(rd32(file, at + 0x10 * i + 4 * k)); };
        out.push_back({f(0), f(1), f(2)});
    }
    return out;
}

std::vector<RVec> read_spark_points_gt3(ByteSpan info) {
    std::vector<RVec> out;
    for (const std::array<u32, 3>& p : gt3r::car_spark_points(info))
        out.push_back({std::bit_cast<float>(p[0]), std::bit_cast<float>(p[1]), std::bit_cast<float>(p[2])});
    return out;
}

std::optional<RoadPoint> road_point(const course::Runway& road, float x, float z, float y_max) {
    RoadPoint o;
    int tri = -1;
    if (!road.height_at(x, z, y_max, o.height, &tri) || tri < 0) return std::nullopt;
    const course::Runway::Triangle& t = road.triangles[size_t(tri)];
    const course::Runway::Vertex &va = road.vertices[t.v[0]], &vb = road.vertices[t.v[1]], &vc = road.vertices[t.v[2]];
    const RVec a = host(va.pos), b = host(vb.pos), c = host(vc.pos);
    RVec n = render::normalize(render::cross(b - a, c - a));
    if (n.y < 0) n = n * -1.0f;
    if (!(n.y > 1e-3f)) return std::nullopt;
    o.normal = n, o.d = -render::dot(n, a);
    const float det = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
    if (std::fabs(det) > 1e-9f) {
        const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / det, v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / det;
        o.light = std::clamp((u * float(va.b) + v * float(vb.b) + (1 - u - v) * float(vc.b)) / 255.0f, 0.0f, 1.0f);
    }
    o.material = u8(t.bits & 0x1F), o.flags = t.kind;
    return o;
}

RaceParticles::RaceParticles(bool prologue) : prologue_(prologue) {
    clear();
    random_.init(gt3r::Vu0Random::kRunSeed);
}

void RaceParticles::load(render::GpuContext& ctx, const std::optional<Bytes>& pictures) {
    load_sparks(ctx, pictures);
    leaf_draw_.load(ctx, pictures);
}

void RaceParticles::load_sparks(render::GpuContext& ctx, const std::optional<Bytes>& pictures) {
    spark_draw_.load(ctx, pictures);
}

void RaceParticles::clear() {
    particles_ = {}; // (a slot's last spark gone too, not only freed)
    particles_.set_rules(spark_rules(prologue_));
    particles_.set_leaves(kFolded);
    spark_draw_.clear();
    last_view_.reset();
}

void RaceParticles::emit_sparks(const CarState& car, const Mat4& body, std::span<const RVec> points, const Mat4* ground, const course::Runway& road) {
    if (points.empty()) return;
    const ex::SparkRules& r = particles_.rules();
    const RVec v = host(car.velocity);
    const float least = r.min_speed.host() / 3.6f;
    if (render::dot(v, v) < least * least) return;
    const RVec at = body.transform_point({0, 0, 0});
    const std::optional<RoadPoint> under = road_point(road, at.x, at.z, at.y + 1.0f);
    if (!under || !sparks_on(under->material, prologue_)) return;
    // Where the sparks start and bounce: Gran Turismo 4's plane under the car's wheels (RaceCarModel::vf38 0x390660), Prologue's
    // the road's.
    RVec n = under->normal;
    float d = under->d;
    if (!prologue_ && ground && ground->at(1, 1) > 0.2f) {
        n = {ground->at(0, 1), ground->at(1, 1), ground->at(2, 1)};
        d = -render::dot(n, RVec{ground->at(0, 3), ground->at(1, 3), ground->at(2, 3)});
    }
    for (const RVec& q : points) {
        const RVec p = body.transform_point(q);
        const float depth = plane_height(under->normal, under->d, p.x, p.z) - p.y;
        if (!(depth > 0)) continue;
        const s32 count = std::clamp(s32(std::min(depth * r.per_metre.host(), 1000.0f)), r.min_count, r.max_count);
        particles_.burst(exact({p.x, plane_height(n, d, p.x, p.z) + r.lift.host(), p.z}), exact(v), exact(n), F(d), count, random_);
    }
}

void effect_contacts(std::span<const sim::collide::Body> bodies, std::span<const sim::collide::Hit> hits,
                     std::vector<gt3r::overlay::Contact>& out) {
    using namespace sim::collide;
    out.clear();
    // Collision coordinates are (x, -z, height). Use the center of mass for the height of the flat outline.
    auto velocity = [](const Body& b, float x, float y) {
        const float w = b.yaw_rate.host();
        return RVec{b.cvx.host() - w * (y - b.cy.host()), b.cvz.host(), -b.cvy.host() - w * (x - b.cx.host())};
    };
    auto add = [&](int car, int other, float x, float y, RVec normal, float impulse, bool held) {
        if (size_t(car) >= bodies.size() || (other != -1 && size_t(other) >= bodies.size())) return;
        const Body& b = bodies[size_t(car)];
        const RVec v = velocity(b, x, y);
        const RVec relative = other < 0 ? v : v - velocity(bodies[size_t(other)], x, y);
        if (!(render::length(normal) > 0)) return;
        normal = render::normalize(normal);
        const float slide = std::fabs(relative.x * normal.z - relative.z * normal.x);
        out.push_back({car + 1, other + 1, {x, b.cz.host(), -y}, normal, v, impulse, slide, held});
    };
    for (const Hit& h : hits) {
        // Both cars record the impact. Keep the vertex's record, matching the hold below.
        if (h.kind != 0 && !(h.kind == 1 && h.part < 8)) continue;
        const RVec j{h.jx.host(), 0, -h.jy.host()};
        add(h.car, h.other, h.x.host(), h.y.host(), j, render::length(j), false);
    }
    for (const Body& b : bodies) {
        for (size_t i = 0; i < b.p.size(); ++i) {
            const Point& q = b.p[i];
            if (!(q.flags & 3)) continue;
            const int other = q.flags & 1 ? -1 : q.other;
            // An impact can leave its own point held during the very same step.
            if (std::any_of(hits.begin(), hits.end(), [&](const Hit& h) {
                    return h.car == b.car && h.part == int(i) && h.other == other;
                })) continue;
            RVec normal;
            if (q.flags & 1) {
                normal = {-q.ty.host(), 0, -q.tx.host()};
            } else {
                if (size_t(other) >= bodies.size() || unsigned(q.edge) >= 8) continue;
                const auto& edge = bodies[size_t(other)].p;
                const Point& a = edge[size_t(q.edge)], &z = edge[size_t((q.edge + 1) & 7)];
                normal = {z.ey.host() - a.ey.host(), 0, z.ex.host() - a.ex.host()};
            }
            add(b.car, other, q.ex.host(), q.ey.host(), normal, 0, true);
        }
    }
}

void RaceParticles::emit(const gt3r::overlay::Emission& burst, const course::Runway& road) {
    const RVec p = burst.position;
    // At a wall the outline can extend just past the road mesh. Fall back to a level plane below the contact.
    const auto ground = road_point(road, p.x, p.z, p.y + 0.1f);
    const RVec n = ground ? ground->normal : RVec{0, 1, 0};
    const float d = ground ? ground->d : 0.5f - p.y;
    particles_.burst(exact(p), exact(burst.velocity), exact(n), F(d), burst.count, random_);
}

void RaceParticles::emit_leaves(const CarState& car, const course::Runway& road) {
    for (int w = 0; w < 4; ++w) {
        const WheelState& ws = car.wheels[w];
        if (!ws.on_ground || std::fabs(ws.slip_speed) < 2.0f) continue; // (a leaf's throw is at most 0.95 of it, at least 2 m/s)
        const std::optional<RoadPoint> g = road_point(road, ws.center.x, ws.center.z, ws.center.y + 1.0f);
        if (!g || !(g->flags & 0x20)) continue;
        ex::TyreEffect e{};
        e.wheel = w, e.surface = g->material;
        e.x = F(ws.center.x), e.h = F(g->height), e.z = F(ws.center.z);
        // The program's heading: 0 facing -z, + to the left (the wheel's angle here is + to the right).
        e.yaw = F(std::remainder(std::atan2(-car.forward.x, -car.forward.z) - ws.steer, 2 * kPi));
        e.attr_a = F(g->light);
        e.normal = exact(g->normal), e.plane_d = F(g->d - 0.05f * g->normal.y);
        e.hub_vx = F(0.0f), e.rim_speed = F(ws.slip_speed); // (the leaf takes their difference)
        e.ground_flags = g->flags;
        particles_.leaf(e, exact(host(car.velocity)), random_);
    }
}

void RaceParticles::update() { particles_.update(ex::particle_dt(kFolded), random_); }

void RaceParticles::add_items(std::vector<render::DrawItem>& items, const Mat4& view, float blend, bool still, const gt3r::race::SunParams& env,
                              float scale) {
    const u32 frames = particles_.frames();
    if (particles_.first() < 0) {
        last_view_.reset();
        return;
    }
    if (spark_draw_.loaded()) {
        // A streak runs from where the camera saw the particle a step ago. Where that is no guide (the first picture, a cut, a photo,
        // a camera moved while the race stands still), from where this camera would have seen it.
        bool fresh = still || !last_view_;
        if (!fresh) {
            auto eye = [](const Mat4& m) { return render::inverse(m).transform_point({0, 0, 0}); };
            const Mat4& was = *last_view_;
            const float moved = render::length(eye(view) - eye(was));
            const float turn = view.at(2, 0) * was.at(2, 0) + view.at(2, 1) * was.at(2, 1) + view.at(2, 2) * was.at(2, 2);
            const bool same_time = frames == last_frames_ && blend == last_blend_;
            fresh = moved > 3.0f * float(std::max<u32>(1, frames - last_frames_)) || turn < 0.7f || (same_time && (moved > 1e-4f || turn < 0.99999f));
        }
        // (a step before `blend` along each particle's last motion: draws nothing, no particle having an earlier place yet)
        if (fresh) spark_draw_.add_items(items, particles_, view, blend - 1.0f, true);
        spark_draw_.add_items(items, particles_, view, blend, false);
        last_view_ = view, last_frames_ = frames, last_blend_ = blend;
    }
    if (leaf_draw_.loaded()) {
        gt3r::race::LeafLight light;
        if (env.has_env) light.dir = env.light_dir, light.ambient = env.light_ambient, light.diffuse = env.light_diffuse;
        if (scale > 0)
            for (size_t i = 0; i < 3; ++i) light.ambient[i] /= scale, light.diffuse[i] /= scale;
        leaf_draw_.add_items(items, particles_, blend, view, light);
    }
}

} // namespace gt4r::race
