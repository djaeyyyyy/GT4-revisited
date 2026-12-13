// What the race view draws at distance: the scenery's lists over time (gt3r::race::SceneryFade), and the far planes of the disc's
// courses (docs/formats/course.md "Visibility lists", "The race view's frame").

#include "test_framework.h"

#include "gt4r/formats/course/course_file.h"
#include "gt4r/race/course_scene.h"
#include "race/scenery_fade.h"
#include "race/sun_glare.h"

#include <algorithm>
#include <cstring>
#include <set>

using namespace gt4r;

namespace {

// Every model the fade draws (whole or dithered) this picture.
std::set<u16> drawn(const gt3r::race::SceneryFade& f) {
    std::set<u16> s;
    if (const std::vector<u16>* solid = f.solid()) s.insert(solid->begin(), solid->end());
    for (const gt3r::race::SceneryFade::Group& g : f.faded()) s.insert(g.nodes.begin(), g.nodes.end());
    return s;
}

} // namespace

// The race view's scenery fade as RaceWorld uses it: a model leaving the list fades out and one joining fades in over
// 0.6 s (ours on purpose: GT4 switches at once, docs/formats/course.md "Visibility lists"); a photo's picture, stepped by
// the fade's whole time, takes its list whole, nothing left over from the race view's.
TEST(scenery_fade_photo_whole) {
    gt3r::race::SceneryFade f;
    const std::vector<u16> race{1, 2, 3}, photo{2, 3, 4, 5};
    const float dt = 1.0f / 60;
    gt3r::render::Vec3 eye{0, 0, 0};
    f.update(&race, eye, dt);
    CHECK(f.solid() && *f.solid() == race);
    // The race view: 1 leaves and 4 joins, both dithered for a while.
    eye.x += 0.5f;
    const std::vector<u16> next{2, 3, 4};
    for (int k = 0; k < 6; ++k) f.update(&next, eye, dt);
    CHECK(drawn(f).count(1));
    CHECK(drawn(f).count(4));
    CHECK(!(f.solid() && *f.solid() == next));
    // A photo's picture: its list whole.
    f.update(&photo, eye, gt3r::race::SceneryFade::kSeconds);
    CHECK(f.solid() && *f.solid() == photo);
    CHECK(drawn(f) == std::set<u16>(photo.begin(), photo.end()));
}

// Every course of the discs has its own far plane (Env0 +0x20), so CourseScene::kScreenFar (the screen's starting 750 m) is
// never used on them; slot 8's lists (the photo exposures') and the far planes counted.
TEST(course_far_planes_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t courses = 0;
    for (const auto& disc : test::discs()) {
        size_t here = 0, at_5000 = 0, photo_lists = 0;
        float lo = 1e9f, hi = 0;
        for (const std::string& name : disc->volume().list_dir("crs/")) {
            if (name.find('.') != std::string::npos || name.back() == '/') continue;
            const gt3r::Volume::Entry* e = disc->volume().find("crs/" + name);
            if (!e) continue;
            const Bytes data = disc->volume().read(*e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile file = course::CourseFile::parse(data);
            const ByteSpan env = file.section(data, course::kSlotEnv);
            CHECK(env.size() >= 0x24 && std::memcmp(env.data(), "Env0", 4) == 0);
            const gt3r::race::SunParams p = gt3r::race::SunParams::from_env0(env);
            CHECK(p.has_env && p.far_clip > 0);
            if (!(p.has_env && p.far_clip > 0)) std::printf("no far plane: %s\n", name.c_str());
            lo = std::min(lo, p.far_clip), hi = std::max(hi, p.far_clip);
            at_5000 += p.far_clip == 5000;
            const ByteSpan vls = file.section(data, course::kSlotPhotoVis);
            photo_lists += vls.size() >= 4 && std::memcmp(vls.data(), "Vls0", 4) == 0;
            ++here;
        }
        std::printf("course far planes: %zu courses, %.0f .. %.0f m, %zu at 5000; %zu with slot 8's lists\n", here, double(lo), double(hi), at_5000,
                 photo_lists);
        courses += here;
    }
    if (!courses) SKIP("no course files");
}

TEST(course_proxy_filter_rules) {
    // Nodes:
    //   0: high-detail building (in slot 2 list 0 + slot 8)
    //   1: overlapping low-detail proxy of 0 (only in slot 2 list 1, omitted from slot 8)
    //   2: dead / alternate-layout placeholder box (never in any slot 2 list)
    //   3: distant landmark (only in slot 2 list 1, non-overlapping)
    //   4: overlapping co-occurring decoration (appears WITH 0 in slot 2 list 0 -> NOT a conflict)
    auto box = [](float x0, float x1, float y0, float y1, float z0, float z1, u32 tris) {
        race::ProxyNodeInfo n;
        n.valid = true, n.tris = tris;
        n.mn[0] = x0, n.mx[0] = x1, n.mn[1] = y0, n.mx[1] = y1, n.mn[2] = z0, n.mx[2] = z1;
        return n;
    };
    std::vector<race::ProxyNodeInfo> info = {
        box(0, 20, 0, 30, 0, 20, 800),     // 0: detailed building
        box(0, 20, 0, 30, 0, 20, 12),      // 1: proxy box for 0
        box(0, 20, 0, 30, 0, 20, 12),      // 2: never in slot 2
        box(200, 240, 0, 50, 200, 240, 60),// 3: separate distant landmark
        box(2, 18, 0, 25, 2, 18, 50),      // 4: co-occurs with 0
    };
    const std::vector<u16> all_nodes{0, 1, 2, 3, 4};
    const std::vector<std::vector<u16>> slot2{{0, 4}, {1, 3}};
    const std::vector<std::vector<u16>> slot8{{0, 3, 4}};

    const race::CourseProxyFilter f = race::CourseProxyFilter::build(info, all_nodes, slot2, slot8);
    CHECK(f.dropped_unused == size_t(1));  // node 2 dropped
    CHECK(f.dropped_proxies == size_t(1)); // low-detail proxy 1 statically dropped in Phase 1 (l8 == 0)

    std::vector<u8> scratch;
    std::vector<u16> out;
    // Near list {0, 4}: active nodes stay first in order, distant landmark 3 added, proxy 1 & unused 2 omitted.
    f.select({0, 4}, scratch, out);
    CHECK((out == std::vector<u16>{0, 4, 3}));

    // Far list {1, 3}: the list names proxy 1, so it is drawn as the game draws it, and what stands in its place elsewhere
    // ({0, 4}) is left out here.
    f.select({1, 3}, scratch, out);
    CHECK((out == std::vector<u16>{1, 3}));

    // Unrelated list {3}: same invariant set {3, 0, 4}.
    f.select({3}, scratch, out);
    CHECK((out == std::vector<u16>{3, 0, 4}));

    // Animated node (not in static `all_nodes`) passes straight through from `active_list`.
    f.select({1, 3, 99}, scratch, out);
    CHECK((out == std::vector<u16>{1, 3, 99}));
    f.select({3, 99}, scratch, out);
    CHECK((out == std::vector<u16>{3, 99, 0, 4}));

    // Phase 1 catches race-only (l8 == 0) overlapping proxies even if a transition Vls0 list briefly
    // draws both together (e.g. Infineon NASCAR road proxy n480).
    std::vector<race::ProxyNodeInfo> info_tr = {
        box(0, 60, 0, 2, 0, 60, 480), // 0: high-detail road (in slot 8)
        box(0, 60, 0, 2, 0, 60, 71),  // 1: low-LOD road proxy (omitted from slot 8, briefly co-occurs in slot 2)
    };
    const race::CourseProxyFilter f_tr = race::CourseProxyFilter::build(info_tr, {0, 1}, {{0, 1}, {1}}, {{0}});
    CHECK(f_tr.dropped_proxies == size_t(1));
    CHECK((f_tr.kept_nodes == std::vector<u16>{0}));

    // A node the filter drops wrongly (a wall whose box lies in a slot 8 node's: Infineon's pit wall) is still drawn wherever
    // the view's list names it: nothing the original draws goes missing.
    std::vector<race::ProxyNodeInfo> info_wall = {
        box(0, 60, 0, 2, 0, 60, 480), // 0: the road (in slot 8)
        box(10, 50, 0, 1, 10, 11, 90), // 1: a wall on it (not in slot 8)
    };
    const race::CourseProxyFilter f_wall = race::CourseProxyFilter::build(info_wall, {0, 1}, {{0, 1}, {0}}, {{0}});
    CHECK(f_wall.dropped_proxies == size_t(1));
    f_wall.select({0, 1}, scratch, out);
    CHECK((out == std::vector<u16>{0, 1}));
    f_wall.select({0}, scratch, out);
    CHECK((out == std::vector<u16>{0}));

    // Phase 2 ratio elimination without slot 8: a single 105-tri proxy overlapping a co-occurring
    // 76-tri + 1990-tri pair is dropped (105/2066 = 0.051 < 76/105 = 0.724), keeping both pieces.
    std::vector<race::ProxyNodeInfo> info2 = {
        box(0, 100, 0, 20, 0, 40, 105),   // 0: coarse mega-proxy
        box(0, 30, 0, 20, 0, 40, 76),     // 1: small co-occurring piece (fewer tris than proxy!)
        box(20, 100, 0, 20, 0, 40, 1990), // 2: large co-occurring fence
    };
    const race::CourseProxyFilter f2 = race::CourseProxyFilter::build(info2, {0, 1, 2}, {{0}, {1, 2}}, {});
    CHECK(f2.dropped_proxies == size_t(1));
    CHECK((f2.kept_nodes == std::vector<u16>{1, 2}));

    // Tiny prop inside an unrelated huge curved terrain AABB (both in slot 8, tiny volume ratio
    // and < 25% coverage of the big box): neither is a proxy of the other, so both stay kept.
    std::vector<race::ProxyNodeInfo> info3 = {
        box(0, 300, 0, 10, 0, 300, 500), // 0: huge terrain chunk (900,000 m^3)
        box(20, 22, 0, 2, 20, 22, 600),  // 1: tiny 2x2x2 roadside prop (8 m^3)
    };
    const race::CourseProxyFilter f3 = race::CourseProxyFilter::build(info3, {0, 1}, {{0}, {1}}, {{0}, {1}});
    CHECK(f3.conflict_pairs == size_t(0));
    CHECK(f3.dropped_proxies == size_t(0));
    CHECK((f3.kept_nodes == std::vector<u16>{0, 1}));
}

TEST(software_occluder_conservative) {
    // Camera at origin looking down -Z (standard OpenGL/SDL view = identity).
    const gt3r::render::Mat4 proj = gt3r::render::perspective(1.0f, 16.0f / 9.0f, 0.25f, 15000.0f);
    race::SoftwareOccluder occ;

    // A solid tiled wall at z = -20 covering x in [-10, 10], y in [-6, 6] made of two CCW triangles
    // sharing a diagonal seam (verifies watertight interior with zero seam cracks).
    const race::SoftwareOccluder::Tri t0{{{-10, -6, -20}, {10, -6, -20}, {10, 6, -20}}, false};
    const race::SoftwareOccluder::Tri t1{{{-10, -6, -20}, {10, 6, -20}, {-10, 6, -20}}, false};
    occ.clear();
    occ.rasterize_triangle(proj, t0);
    occ.rasterize_triangle(proj, t1);
    occ.build_tiles();

    // Box strictly behind the wall (straddling the diagonal seam): occluded.
    const float behind_mn[3] = {-4, -2, -60}, behind_mx[3] = {4, 2, -40};
    CHECK(occ.aabb_occluded(proj, behind_mn, behind_mx));

    // Box in front of the wall: never occluded.
    const float front_mn[3] = {-2, -2, -15}, front_mx[3] = {2, 2, -10};
    CHECK(!occ.aabb_occluded(proj, front_mn, front_mx));

    // Box peeking past the top edge of the wall: never occluded.
    const float peek_mn[3] = {-2, 0, -45}, peek_mx[3] = {2, 20, -40};
    CHECK(!occ.aabb_occluded(proj, peek_mn, peek_mx));

    // Box crossing the near plane: never occluded.
    const float near_mn[3] = {-1, -1, -5}, near_mx[3] = {1, 1, 1};
    CHECK(!occ.aabb_occluded(proj, near_mn, near_mx));

    // Back-facing single-sided CW wall must NOT occlude; double-sided CW wall MUST occlude.
    const race::SoftwareOccluder::Tri cw0{{{-10, -6, -20}, {10, 6, -20}, {10, -6, -20}}, false};
    const race::SoftwareOccluder::Tri cw1{{{-10, -6, -20}, {-10, 6, -20}, {10, 6, -20}}, false};
    occ.clear();
    occ.rasterize_triangle(proj, cw0);
    occ.rasterize_triangle(proj, cw1);
    occ.build_tiles();
    CHECK(!occ.aabb_occluded(proj, behind_mn, behind_mx));

    race::SoftwareOccluder::Tri d0 = cw0, d1 = cw1;
    d0.double_sided = d1.double_sided = true;
    occ.clear();
    occ.rasterize_triangle(proj, d0);
    occ.rasterize_triangle(proj, d1);
    occ.build_tiles();
    CHECK(occ.aabb_occluded(proj, behind_mn, behind_mx));
}
