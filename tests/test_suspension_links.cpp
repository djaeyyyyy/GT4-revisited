// The suspension links of the open-wheel cars (docs/formats/model.md "Suspension link"): the records the US disc's
// car files hold, and the frames the body's parts for them are drawn in (race/car_pose.h link_frames).

#include "test_framework.h"

#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_pose.h"

#include <cmath>
#include <map>
#include <string>

using namespace gt4r;

namespace {

namespace render = gt3r::render;

// A car standing still on the course's axes: the model's frame is the course's with z turned round.
race::CarState standing(float half_track, float half_base, float hub_y) {
    race::CarState s;
    s.body_placed = true;
    for (int w = 0; w < 4; ++w) {
        const float x = (w & 1) ? half_track : -half_track, z = w < 2 ? -half_base : half_base; // (the front at -z)
        s.wheels[w].center = {x, hub_y, -z};
    }
    return s;
}

bool near(const render::Vec3& a, const render::Vec3& b, float eps = 1e-4f) {
    return std::fabs(a.x - b.x) < eps && std::fabs(a.y - b.y) < eps && std::fabs(a.z - b.z) < eps;
}

} // namespace

TEST(link_frames_axes) {
    // A link from a body point towards another along +x, rolled by a third point above: the identity's axes there.
    car::SuspensionLink l;
    l.points[0] = {{0.5f, 0.2f, -1.0f}, 0, 0};
    l.points[1] = {{0.9f, 0.2f, -1.0f}, 0, 0};
    l.points[2] = {{0.5f, 0.7f, -1.0f}, 0, 0};
    // A second link starting at the first's point along its x, towards a point of wheel 1's frame.
    car::SuspensionLink m;
    m.points[0] = {{0.1f, 0, 0}, 2, 0};
    m.points[1] = {{0, 0, 0}, 1, 1};
    m.points[2] = {{0, 1, 0}, 1, 1};
    race::CarSpec spec;
    const race::CarState s = standing(0.8f, 1.2f, 0.3f);
    const std::vector<render::Mat4> f = race::link_frames(s, spec, {l, m});
    CHECK((f.size()) == (size_t(2)));
    if (f.size() != 2) return;
    CHECK(near({f[0].m[0], f[0].m[1], f[0].m[2]}, {1, 0, 0}));
    CHECK(near({f[0].m[4], f[0].m[5], f[0].m[6]}, {0, 1, 0}));
    CHECK(near({f[0].m[8], f[0].m[9], f[0].m[10]}, {0, 0, 1}));
    CHECK(near({f[0].m[12], f[0].m[13], f[0].m[14]}, {0.5f, 0.2f, -1.0f}));
    CHECK(near({f[1].m[12], f[1].m[13], f[1].m[14]}, {0.6f, 0.2f, -1.0f}));
    // Wheel 1's outer face: the hub (0.8, 0.3, -1.2) moved out by half the tire's width.
    const render::Vec3 face{0.8f + 0.5f * spec.tire_width[0], 0.3f, -1.2f};
    const render::Vec3 x = render::normalize(face - render::Vec3{0.6f, 0.2f, -1.0f});
    CHECK(near({f[1].m[0], f[1].m[1], f[1].m[2]}, x));
}

TEST(disc_suspension_links) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        ran = true;
        // The cars with links, their showroom and race files alike.
        const std::map<std::string, size_t> expected = {{"chry0001", 8}, {"cthm0001", 8}, {"ford0013", 12},
                                                        {"jay_0001", 13}, {"nike0001", 4},  {"toyt0030", 4}};
        for (const char* folder : {"car/lod/", "car/menu/"}) {
            std::map<std::string, size_t> found;
            for (const std::string& name : disc->volume().list_dir(std::string(folder).substr(0, std::string(folder).size() - 1))) {
                if (name.empty() || name.find('.') != std::string::npos || name.back() == '/') continue;
                const gt3r::Volume::Entry* e = disc->volume().find(folder + name);
                if (!e) continue;
                const Bytes f = disc->volume().read(*e);
                if (!car::CarFile::is_car(f)) continue;
                const std::vector<car::SuspensionLink> l = car::suspension_links(f, car::CarFile::parse(f));
                if (!l.empty()) found[name] = l.size();
            }
            CHECK(found == expected);
        }
        // The Tank Car's front axle (link 12): from wheel 0's frame towards wheel 1's, so its x runs across the car
        // from the left hub to the right.
        const gt3r::Volume::Entry* e = disc->volume().find("car/lod/jay_0001");
        CHECK(e != nullptr);
        if (!e) continue;
        const Bytes f = disc->volume().read(*e);
        const std::vector<car::SuspensionLink> links = car::suspension_links(f, car::CarFile::parse(f));
        CHECK((links.size()) == (size_t(13)));
        if (links.size() != 13) continue;
        race::CarSpec spec;
        const race::CarState s = standing(0.75f, 1.8f, 0.33f);
        const std::vector<render::Mat4> frames = race::link_frames(s, spec, links);
        CHECK((frames.size()) == (size_t(13)));
        for (const render::Mat4& m : frames) {
            // Each frame's axes square to one another and of unit length.
            const render::Vec3 a{m.m[0], m.m[1], m.m[2]}, b{m.m[4], m.m[5], m.m[6]}, c{m.m[8], m.m[9], m.m[10]};
            CHECK(std::fabs(render::length(a) - 1) < 1e-4f && std::fabs(render::length(b) - 1) < 1e-4f && std::fabs(render::length(c) - 1) < 1e-4f);
            CHECK(std::fabs(render::dot(a, b)) < 1e-4f && std::fabs(render::dot(b, c)) < 1e-4f && std::fabs(render::dot(a, c)) < 1e-4f);
        }
        const render::Mat4& axle = frames[12];
        CHECK(axle.m[0] > 0.99f);
        CHECK(std::fabs(axle.m[12] - (-0.75f - 0.5f * spec.tire_width[0] + links[12].points[0].pos[0])) < 1e-4f);
        CHECK(std::fabs(axle.m[14] - (-1.8f)) < 1e-4f);
    }
    if (!ran) SKIP("no US disc");
}
