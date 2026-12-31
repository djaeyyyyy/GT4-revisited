// The road made again around a reshaped mesh (formats/course/runway_build.h): a made-up road raised, extended and made
// again from its own shape; every course of the discs of GT4R_DISC made again from its own mesh (the same bytes, or the
// same answers to the road queries); a stretch of a disc road raised by a metre and a triangle added past its edge.

#include "test_framework.h"

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/ai_line.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/course/runway_build.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/sim/ground.h"

#include "formats/course/road_build.h"
#include "formats/course/road_glb.h"
#include "formats/model/gltf_export.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <random>

using namespace gt4r;
using gt3r::course::RoadMesh;

namespace {

void put16(Bytes& d, size_t o, u32 v) { d[o] = u8(v), d[o + 1] = u8(v >> 8); }
void put32(Bytes& d, size_t o, u32 v) {
    for (size_t k = 0; k < 4; ++k) d[o + k] = u8(v >> (8 * k));
}
void putf(Bytes& d, size_t o, float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    put32(d, o, v);
}

// A made-up RNW4 road: a strip of `n` quads (2n triangles) along +z, 10 m wide, laid out as the disc's roads are
// (lookups, vertices, triangles, tree, clusters, walls, pit stops, sections), its tree made by rnw4_tree, its clusters'
// checkpoint lists the stretches they lie on, its walls the two sides.
Bytes make_road(u32 n) {
    const u32 nv = 2 * (n + 1), nt = 2 * n, ncp = n + 1;
    std::vector<std::array<float, 3>> pos;
    std::vector<std::array<u32, 3>> tris;
    for (u32 i = 0; i < nv; ++i) pos.push_back({(i & 1) ? 10.0f : 0.0f, 1.0f + 0.1f * float(i / 2), 5.0f * float(i / 2)});
    for (u32 q = 0; q < n; ++q) tris.push_back({2 * q, 2 * q + 3, 2 * q + 1}), tris.push_back({2 * q, 2 * q + 2, 2 * q + 3}); // (wound up)
    const std::array<float, 3> mn{0, 1, 0}, mx{10, 1 + 0.1f * float(n), 5.0f * float(n)};
    const course::Rnw4Tree tree = course::rnw4_tree(pos, tris, mn, mx);
    Bytes d(0xA0, 0);
    std::memcpy(d.data(), "RNW4", 4);
    put32(d, 0x10, 4), putf(d, 0x14, 5.0f * float(n));
    for (size_t a = 0; a < 3; ++a) putf(d, 0x20 + 4 * a, mn[a]), putf(d, 0x2C + 4 * a, mx[a]);
    auto align = [&] { d.resize((d.size() + 15) & ~size_t(15), 0); };
    // Checkpoints: one per quad's start, across the road (20 m wide).
    put16(d, 0x3C, ncp), put32(d, 0x60, u32(d.size()));
    for (u32 k = 0; k < ncp; ++k) {
        const size_t o = d.size();
        d.resize(o + 0x28, 0);
        const float z = 5.0f * float(k);
        putf(d, o, -5), putf(d, o + 8, z), putf(d, o + 12, 5), putf(d, o + 20, z), putf(d, o + 24, 15), putf(d, o + 32, z), putf(d, o + 36, z);
    }
    put16(d, 0x3E, ncp), put32(d, 0x64, u32(d.size()));
    for (u32 k = 0; k < ncp; ++k) d.push_back(u8(k)), d.push_back(0);
    align();
    put32(d, 0x68, u32(d.size())), put32(d, 0x6C, u32(d.size())), put32(d, 0x70, u32(d.size()));
    put16(d, 0x46, nv), put32(d, 0x74, u32(d.size()));
    for (u32 i = 0; i < nv; ++i) {
        const size_t o = d.size();
        d.resize(o + 0x10);
        putf(d, o, pos[i][0]), putf(d, o + 4, pos[i][1]), putf(d, o + 8, pos[i][2]);
        put16(d, o + 12, 0xFFFF), d[o + 14] = u8(200 + i % 50), d[o + 15] = u8(0x80 | (100 + i % 20));
    }
    put16(d, 0x48, nt), put32(d, 0x78, u32(d.size()));
    for (u32 t = 0; t < nt; ++t) {
        const size_t o = d.size();
        d.resize(o + 0x0C);
        for (size_t k = 0; k < 3; ++k) put16(d, o + 2 * k, tris[t][k]);
        d[o + 6] = u8(0xA0 | (t % 3)), d[o + 7] = u8(t < 2 ? 0x01 : 0x00);
        put32(d, o + 8, 2u << 24 | 0); // the two side walls' first vertices
    }
    put16(d, 0x4C, tree.depth), put32(d, 0x80, u32(d.size()));
    d.insert(d.end(), tree.nodes.begin(), tree.nodes.end());
    align();
    const size_t nc = tree.clusters.size();
    put16(d, 0x4A, u16(nc)), put32(d, 0x7C, u32(d.size()));
    const size_t table = d.size();
    d.resize(table + 0x10 * nc, 0);
    for (size_t c = 0; c < nc; ++c) {
        const size_t o = table + 0x10 * c;
        put16(d, o, u16(tree.clusters[c].size()));
        u32 first = ncp, last = 0;
        for (u16 t : tree.clusters[c]) first = std::min(first, u32(t / 2)), last = std::max(last, u32(t / 2));
        put16(d, o + 2, last - first + 1), put16(d, o + 4, first);
        put32(d, o + 8, u32(d.size()));
        for (u16 t : tree.clusters[c]) d.push_back(u8(t)), d.push_back(u8(t >> 8));
    }
    align();
    // Walls: the two sides, closed chains of two points each.
    put16(d, 0x4E, 4), put32(d, 0x84, u32(d.size()));
    const float wall[4][3] = {{-0.5f, 1, 0}, {-0.5f, 1, 5.0f * float(n)}, {10.5f, 1, 0}, {10.5f, 1, 5.0f * float(n)}};
    for (u32 w = 0; w < 4; ++w) {
        const size_t o = d.size();
        d.resize(o + 0x10);
        putf(d, o, wall[w][0]), putf(d, o + 4, wall[w][1]), putf(d, o + 8, wall[w][2]), put32(d, o + 12, (w & 1) ? 0xFFFE : 2);
    }
    put32(d, 0x88, 2), put32(d, 0x8C, u32(d.size()));
    d.push_back(0), d.push_back(0), d.push_back(2), d.push_back(0);
    align();
    put16(d, 0x52, 1), put32(d, 0x90, u32(d.size()));
    d.resize(d.size() + 0x10, 0);
    putf(d, d.size() - 0x10, 15), putf(d, d.size() - 0x08, 10);
    // A section whose start place is behind its record.
    put16(d, 0x54, 1), put32(d, 0x9C, u32(d.size()));
    const size_t sec = d.size();
    d.resize(sec + 0x30, 0);
    putf(d, sec, 0), putf(d, sec + 4, 5.0f * float(n)), put16(d, sec + 0x0E, 1);
    for (size_t w = 0x10; w < 0x20; w += 4) put32(d, sec + w, u32(sec + 0x20));
    putf(d, sec + 0x20, 5), putf(d, sec + 0x28, 2);
    put32(d, 0x08, u32(d.size()));
    return d;
}

Bytes glb_of(const gt3r::GlbPlainLayer& layer) { return gt3r::export_glb_layers({}, {}, {}, {layer}); }

// A triangle added to the layer's first mesh (light values left to the nearest vertex).
void add_triangle(gt3r::GlbPlainLayer& layer, std::initializer_list<float> corners) {
    gt3r::GlbPlainMesh& m = layer.meshes[0];
    const u32 base = u32(m.positions.size() / 3);
    m.positions.insert(m.positions.end(), corners);
    for (gt3r::GlbPlainAttribute& a : m.attributes) a.values.insert(a.values.end(), size_t(3 * a.components), NAN);
    m.primitives[0].indices.insert(m.primitives[0].indices.end(), {base, base + 1, base + 2});
}

struct Probe {
    bool found = false;
    float y = 0;
    int triangle = -1;
};
Probe height(const course::Runway& r, float x, float z) {
    Probe p;
    p.found = r.height_at(x, z, 1e6f, p.y, &p.triangle);
    return p;
}
Probe ground(const sim::RoadGround& g, float x, float z) {
    Probe p;
    sim::GroundHit h;
    p.found = g.cast_down({x, g.road().max.y + 10.0f, z}, h);
    p.y = h.point.y, p.triangle = h.triangle;
    return p;
}

// Two roads answering alike (0): found together, heights within 1 mm, on triangles of one surface; 1: the same height on
// a triangle of another surface (the disc's roads hold a few triangles twice, with two surfaces: the first a cluster lists
// is the one met); 2: otherwise.
int alike(const course::Runway& a, const Probe& pa, const course::Runway& b, const Probe& pb) {
    if (pa.found != pb.found) return 2;
    if (!pa.found) return 0;
    if (std::fabs(pa.y - pb.y) > 0.001f) return 2;
    const course::Runway::Triangle &ta = a.triangles[size_t(pa.triangle)], &tb = b.triangles[size_t(pb.triangle)];
    return (ta.bits & 0x1F) != (tb.bits & 0x1F) || ta.kind != tb.kind ? 1 : 0;
}

} // namespace

TEST(road_build_tree_rule) {
    // Two triangles side by side along x: the root splits x at the middle of their centres, (3.33 + 13.33) / 2 = 8.33 m of
    // 20 -> place floor(26.67) = 26; two triangles make one level.
    const std::vector<std::array<float, 3>> pos{{0, 0, 0}, {10, 0, 0}, {0, 0, 4}, {10, 0, 4}, {20, 0, 0}, {20, 0, 4}};
    const course::Rnw4Tree t = course::rnw4_tree(pos, {{0, 2, 1}, {1, 3, 5}}, {0, 0, 0}, {20, 0, 4});
    CHECK(t.depth == 1 && t.nodes.size() == 1 && t.nodes[0] == 26);
    CHECK(t.clusters.size() == 2 && t.clusters[0] == std::vector<u16>{0} && (t.clusters[1] == std::vector<u16>{0, 1})); // (the first reaches past the split)
    // A small road: 30 triangles or fewer a cluster on average.
    std::vector<std::array<float, 3>> p2;
    std::vector<std::array<u32, 3>> t2;
    for (u32 i = 0; i < 202; ++i) p2.push_back({(i & 1) ? 10.0f : 0.0f, 0, 5.0f * float(i / 2)});
    for (u32 q = 0; q < 100; ++q) t2.push_back({2 * q, 2 * q + 1, 2 * q + 3}), t2.push_back({2 * q, 2 * q + 3, 2 * q + 2});
    const course::Rnw4Tree s = course::rnw4_tree(p2, t2, {0, 0, 0}, {10, 0, 500});
    size_t total = 0;
    for (const auto& c : s.clusters) total += c.size();
    CHECK(double(total) / double(s.clusters.size()) <= 30.0);
    CHECK(s.depth == 3); // 200 / 4 = 50 (and more, the shared edges): one more level
    CHECK((s.nodes[0] >> 6) == 2);
}

TEST(road_build_small_road) {
    const Bytes road = make_road(40);
    const course::Runway orig = course::Runway::parse(road);
    CHECK(orig.triangles.size() == 80 && orig.wall_vertices.size() == 4);
    CHECK(orig.wall_segments() == (std::vector<std::pair<u32, u32>>{{0, 1}, {1, 0}, {2, 3}, {3, 2}}));
    const RoadMesh own = course::rnw4_road_mesh(road);
    const auto& names = course::gt4_road_surfaces();
    gt3r::GlbPlainLayer layer = gt3r::course::road_glb_layer(own, names);

    // Its own shape through the reshaping path: the same bytes.
    {
        const gt3r::course::RoadFromGlb r = gt3r::course::road_from_glb(glb_of(layer), own, names, "road", true);
        CHECK(r.reshaped);
        course::Rnw4BuildReport rep;
        CHECK(course::rnw4_build(road, r.road, &rep) == road);
        CHECK(rep.tree_as_original && rep.clusters_kept == rep.clusters && rep.new_triangles == 0);
        // Every cluster made: the same tree and triangles, lists that hold the original's.
        const Bytes made = course::rnw4_build(road, r.road, nullptr, {true});
        const course::Runway m = course::Runway::parse(made);
        CHECK(m.tree == orig.tree && m.clusters.size() == orig.clusters.size());
        for (size_t c = 0; c < m.clusters.size(); ++c) {
            CHECK(m.clusters[c].triangles == orig.clusters[c].triangles);
            const auto& oc = orig.clusters[c];
            for (u32 k = oc.checkpoint_first; k < u32(oc.checkpoint_first) + oc.checkpoint_count; ++k) {
                bool in = false;
                for (u32 j = m.clusters[c].checkpoint_first; j < u32(m.clusters[c].checkpoint_first) + m.clusters[c].checkpoint_count; ++j)
                    in |= m.checkpoint_lookup[j] == orig.checkpoint_lookup[k];
                CHECK(in);
            }
        }
    }

    // Quads 10-14 raised 1 m and a triangle added past the right side (x 10..14) at z 100.
    for (size_t i = 0; i < layer.meshes[0].positions.size(); i += 3) {
        const float z = layer.meshes[0].positions[i + 2];
        if (z >= 50.0f && z <= 75.0f) layer.meshes[0].positions[i + 1] += 1.0f;
    }
    const float y100 = 1.0f + 0.1f * 20.0f;
    add_triangle(layer, {10.0f, y100, 98.0f, 10.0f, y100, 102.0f, 14.0f, y100, 100.0f});
    const Bytes glb = glb_of(layer);
    const Bytes out = course::road_from_glb(glb, road);
    course::Rnw4BuildReport rep;
    const gt3r::course::RoadFromGlb r = gt3r::course::road_from_glb(glb, own, names);
    CHECK(r.reshaped && course::rnw4_build(road, r.road, &rep) == out);
    CHECK(rep.new_triangles == 1 && rep.new_vertices == 3 && rep.removed_triangles == 0);
    const course::Runway b = course::Runway::parse(out);
    CHECK(b.triangles.size() == 81 && b.vertices.size() == 85);
    // The new triangle: the surface its material names (the first primitive's), its walls those within 8 m of it (its run
    // found in the road's wall lookups or added after them), +0x06 bits 5-7 the nearest triangle's.
    {
        std::vector<std::array<float, 3>> ps;
        for (const course::Runway::Vertex& v : b.vertices) ps.push_back({v.pos.x, v.pos.y, v.pos.z});
        const std::vector<u16> want = course::rnw4_triangle_walls(ps, {{b.triangles[80].v[0], b.triangles[80].v[1], b.triangles[80].v[2]}}, orig.wall_vertices)[0];
        const u32 w = b.triangles[80].flags, first = w & 0xFFFFFF, n = w >> 24;
        std::vector<u16> got;
        for (u32 k = first; k < first + n && k < b.wall_indices.size(); ++k) got.push_back(u16(b.wall_indices[k]));
        CHECK(got == want && (b.triangles[80].bits & 0xE0) == 0xA0);
    }
    CHECK(b.vertices[84].a == -1 && b.vertices[84].b == orig.vertices[41].b); // (14, y, 100): nearest (10, y, 100)
    for (float z = 0.5f; z < 200.0f; z += 2.0f)
        for (float x : {0.5f, 5.0f, 9.5f}) {
            const Probe pa = height(orig, x, z), pb = height(b, x, z);
            CHECK(pa.found && pb.found);
            const bool raised = z > 50.0f && z < 75.0f;
            if (!(z > 44.0f && z < 81.0f)) CHECK(std::fabs(pb.y - pa.y) < 0.001f);
            if (raised) CHECK(std::fabs(pb.y - pa.y - 1.0f) < 0.001f);
        }
    CHECK(!height(orig, 12.0f, 100.0f).found);
    const Probe added = height(b, 12.0f, 100.0f);
    CHECK(added.found && added.triangle == 80 && std::fabs(added.y - y100) < 0.001f);
    // The physics' road query and the walls near the added triangle.
    const sim::RoadGround g(b);
    const Probe ga = ground(g, 12.0f, 100.0f);
    CHECK(ga.found && ga.triangle == 80 && std::fabs(ga.y - y100) < 0.001f);
    CHECK(ground(g, 5.0f, 60.0f).found && std::fabs(ground(g, 5.0f, 60.0f).y - (height(orig, 5.0f, 60.0f).y + 1.0f)) < 0.001f);
    bool on = false;
    gt3r::ee::F p[3] = {gt3r::ee::F(12.0f), gt3r::ee::F(y100), gt3r::ee::F(100.0f)};
    (void)g.course_distance(p, -1, &on);
    CHECK(on); // (the checkpoints reach 5 m past the side: the added triangle lies on stretch 20)
    // The rest as it was: walls, their lookups, grid, checkpoints, pit stops, the section's start place.
    CHECK(b.wall_vertices.size() == 4 && b.checkpoints.size() == orig.checkpoints.size());
    CHECK(b.wall_indices.size() >= orig.wall_indices.size() && std::equal(orig.wall_indices.begin(), orig.wall_indices.end(), b.wall_indices.begin()));
    for (size_t t = 0; t < 80; ++t) CHECK(b.triangles[t].flags == orig.triangles[t].flags);
    CHECK(b.pit_stops.size() == 1 && b.pit_stops[0].pos.x == 15.0f);
    const u32 sec = rd32(out, 0x9C), place = rd32(out, sec + 0x18);
    CHECK(place == sec + 0x20 && rd32(out, 0x08) == out.size());

    // A triangle removed: gone from every cluster.
    gt3r::GlbPlainLayer fewer = gt3r::course::road_glb_layer(own, names);
    auto& idx = fewer.meshes[0].primitives[0].indices;
    idx.erase(idx.begin(), idx.begin() + 3);
    const Bytes less = course::road_from_glb(glb_of(fewer), road);
    const course::Runway lr = course::Runway::parse(less);
    CHECK(lr.triangles.size() == 79);
}

// Every course's road made again from its own mesh through the reshaping path: the same bytes, or (where the tree's
// rule does not give the disc's bytes) the same answers to the road queries (Runway::height_at everywhere, the physics'
// RoadGround at a quarter of the points) at every triangle's centre and near each corner, at the start places and on the
// drivers' lines; and, every cluster's list made by the rule, the same answers again (but where two triangles are met
// at once) and the same distance along the course at the triangles' centres.
TEST(disc_road_build_own_road) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        const auto start = std::chrono::steady_clock::now();
        size_t courses = 0, identical = 0, trees = 0, points = 0, differ = 0, twice = 0, made_differ = 0, made_twice = 0, made_points = 0,
               distance_points = 0, distance_differ = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile file = course::CourseFile::parse(data);
            const ByteSpan road = file.section(data, course::kSlotRunway);
            if (!course::Runway::is_runway(road)) continue;
            ++courses;
            const RoadMesh own = course::rnw4_road_mesh(road);
            const auto& names = course::gt4_road_surfaces();
            const Bytes glb = glb_of(gt3r::course::road_glb_layer(own, names));
            const gt3r::course::RoadFromGlb r = gt3r::course::road_from_glb(glb, own, names, "road", true);
            CHECK(r.reshaped);
            course::Rnw4BuildReport rep;
            const Bytes out = course::rnw4_build(road, r.road, &rep);
            trees += rep.tree_as_original;
            const course::Runway a = course::Runway::parse(road);
            // The sample points: triangle centres and near corners; start places; drivers' line points.
            std::vector<std::array<float, 2>> at;
            for (const course::Runway::Triangle& t : a.triangles) {
                const course::Vec3 &p = a.vertices[t.v[0]].pos, &q = a.vertices[t.v[1]].pos, &s = a.vertices[t.v[2]].pos;
                const float cx = (p.x + q.x + s.x) / 3, cz = (p.z + q.z + s.z) / 3;
                at.push_back({cx, cz});
                for (const course::Vec3* v : {&p, &q, &s}) at.push_back({v->x + (cx - v->x) * 0.05f, v->z + (cz - v->z) * 0.05f});
            }
            for (const course::Runway::Place& g : a.grid) at.push_back({g.pos.x, g.pos.z});
            if (const auto ad = disc->volume().find(e.path + ".ad"); ad)
                if (const Bytes adb = disc->volume().read(*ad); course::AiData::looks_like(adb))
                    for (const auto& line : course::AiData::parse(adb).lines)
                        for (const course::AiLinePoint& p : line) at.push_back({-p.x, p.y});
            auto compare = [&](const Bytes& made, size_t& count, size_t& bad, size_t& twice, bool distances) {
                const course::Runway b = course::Runway::parse(made);
                const sim::RoadGround ga(a), gb(b);
                for (size_t i = 0; i < at.size(); ++i) {
                    ++count;
                    const float x = at[i][0], z = at[i][1];
                    int k = alike(a, height(a, x, z), b, height(b, x, z));
                    if (i % 4 == 0) k = std::max(k, alike(a, ground(ga, x, z), b, ground(gb, x, z)));
                    if (distances && i % 4 == 0 && i < a.triangles.size() * 4) {
                        const Probe pr = height(a, x, z);
                        if (pr.found) {
                            ++distance_points;
                            const gt3r::ee::F p[3] = {gt3r::ee::F(x), gt3r::ee::F(pr.y + 0.5f), gt3r::ee::F(z)};
                            bool fa = false, fb = false;
                            const float da = ga.course_distance(p, -1, &fa).host(), db = gb.course_distance(p, -1, &fb).host();
                            if (fa != fb || std::fabs(da - db) > 0.01f) ++distance_differ;
                        }
                    }
                    bad += k == 2, twice += k == 1;
                }
            };
            if (out == Bytes(road.begin(), road.end())) {
                ++identical;
            } else {
                std::printf("  %s: not the same bytes (tree %s, %zu of %zu clusters kept)\n", e.path.c_str(), rep.tree_as_original ? "the same" : "another",
                            rep.clusters_kept, rep.clusters);
                compare(out, points, differ, twice, false);
            }
            compare(course::rnw4_build(road, r.road, nullptr, {true}), made_points, made_differ, made_twice, true);
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("  %s: %zu courses, %zu the same bytes, %zu trees as the disc's; others: %zu of %zu points answered otherwise (%zu on a "
                    "triangle held twice); every list made: %zu of %zu points otherwise (%zu on a triangle held twice), distance along the "
                    "course otherwise at %zu of %zu; %.1f s\n",
                    disc->info().key.c_str(), courses, identical, trees, differ, points, twice, made_differ, made_points, made_twice,
                    distance_differ, distance_points, seconds);
        CHECK(courses >= 100);
        // Every list made, the triangles in a cluster come in another order where the disc's has ties (the order of the
        // centres along the split, which the made order breaks otherwise): the first of two triangles met at once wins.
        CHECK(differ == 0 && twice == 0 && distance_differ == 0);
        CHECK((made_differ + made_twice) * 10000 < made_points);
        CHECK(identical * 4 >= courses * 3);
    }
}

// Autumn Ring: the vertices of a stretch raised 1 m -> the road there 1 m higher, elsewhere the same; a triangle past the
// road's edge -> the road queries and the physics' road query find it; the rest of the road as it was.
TEST(disc_road_build_reshape) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        const auto entry = disc->volume().find("crs/autumn");
        if (!entry) continue;
        const Bytes data = disc->volume().read(*entry);
        const course::CourseFile file = course::CourseFile::parse(data);
        const ByteSpan road = file.section(data, course::kSlotRunway);
        const course::Runway a = course::Runway::parse(road);
        const RoadMesh own = course::rnw4_road_mesh(road);
        const auto& names = course::gt4_road_surfaces();
        gt3r::GlbPlainLayer layer = gt3r::course::road_glb_layer(own, names);
        // The start places' neighbourhood: 60 m about the first.
        const course::Vec3 c = a.grid.at(0).pos;
        auto inside = [&](float x, float z) { return std::fabs(x - c.x) < 60.0f && std::fabs(z - c.z) < 60.0f; };
        for (gt3r::GlbPlainMesh& m : layer.meshes)
            for (size_t i = 0; i < m.positions.size(); i += 3)
                if (inside(m.positions[i], m.positions[i + 2])) m.positions[i + 1] += 1.0f;
        // A triangle past the edge: the vertex furthest along +x, and 4 m beyond it.
        size_t far = 0;
        for (size_t v = 0; v < a.vertices.size(); ++v)
            if (a.vertices[v].pos.x > a.vertices[far].pos.x) far = v;
        const course::Vec3 e = a.vertices[far].pos;
        CHECK(!height(a, e.x + 4.0f, e.z).found);
        add_triangle(layer, {e.x + 1.0f, e.y, e.z - 3.0f, e.x + 1.0f, e.y, e.z + 3.0f, e.x + 7.0f, e.y, e.z});
        const Bytes glb = glb_of(layer);
        course::Rnw4BuildReport rep;
        const gt3r::course::RoadFromGlb r = gt3r::course::road_from_glb(glb, own, names);
        CHECK(r.reshaped);
        const Bytes out = course::rnw4_build(road, r.road, &rep);
        CHECK(course::road_from_glb(glb, road) == out);
        const course::Runway b = course::Runway::parse(out);
        CHECK(rep.new_triangles == 1 && b.triangles.size() == a.triangles.size() + 1);
        size_t raised = 0, same = 0, bad = 0;
        for (size_t ti = 0; ti < a.triangles.size(); ++ti) {
            const course::Runway::Triangle& t = a.triangles[ti];
            const course::Vec3 &p = a.vertices[t.v[0]].pos, &q = a.vertices[t.v[1]].pos, &s = a.vertices[t.v[2]].pos;
            const float cx = (p.x + q.x + s.x) / 3, cz = (p.z + q.z + s.z) / 3;
            const int in = int(inside(p.x, p.z)) + int(inside(q.x, q.z)) + int(inside(s.x, s.z));
            if (in != 0 && in != 3) continue;
            const Probe pa = height(a, cx, cz);
            if (!pa.found || pa.triangle != int(ti)) continue; // (another level above it)
            const Probe pb = height(b, cx, cz);
            if (!pb.found) {
                ++bad;
                continue;
            }
            if (in == 3) {
                if (std::fabs(pb.y - pa.y - 1.0f) < 0.001f) ++raised;
                else ++bad;
            } else {
                if (std::fabs(pb.y - pa.y) < 0.001f) ++same;
                else ++bad;
            }
        }
        std::printf("  %s: autumn, %zu points raised 1 m, %zu the same, %zu otherwise\n", disc->info().key.c_str(), raised, same, bad);
        CHECK(bad == 0 && raised > 100 && same > 1000);
        const Probe added = height(b, e.x + 4.0f, e.z);
        CHECK(added.found && added.triangle == int(a.triangles.size()) && std::fabs(added.y - e.y) < 0.001f);
        const sim::RoadGround g(b);
        const Probe ga = ground(g, e.x + 4.0f, e.z);
        CHECK(ga.found && ga.triangle == int(a.triangles.size()));
        // The rest of the road as it was.
        CHECK(b.wall_vertices.size() == a.wall_vertices.size() && b.wall_indices == a.wall_indices);
        CHECK(b.checkpoints.size() == a.checkpoints.size() && b.grid.size() == a.grid.size() && b.pit_stops.size() == a.pit_stops.size());
        CHECK(b.lamps.size() == a.lamps.size() && b.length == a.length);
    }
}

// Prologue's GTRW roads (slot 28) made again from their own meshes through the shared engine's gtrw_build: the same
// bytes (with every segment taken as reshaped, the checkpoint lists by the engine's rule: counted).
TEST(disc_road_build_prologue_gtrw) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    size_t roads = 0;
    for (const auto& disc : test::discs()) {
        const auto start = std::chrono::steady_clock::now();
        size_t courses = 0, identical = 0, forced = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile file = course::CourseFile::parse(data);
            if (course::Runway::is_runway(file.section(data, course::kSlotRunway))) continue;
            const ByteSpan road = file.section(data, course::kSlotRoadGtrw);
            if (!course::is_gtrw(road)) continue;
            ++courses;
            const RoadMesh own = gt3r::course::gtrw_road_mesh(road);
            const auto& names = course::gt4_road_surfaces();
            const gt3r::course::RoadFromGlb r =
                gt3r::course::road_from_glb(glb_of(gt3r::course::road_glb_layer(own, names)), own, names, "road", true);
            if (gt3r::course::gtrw_build(road, r.road) == Bytes(road.begin(), road.end())) ++identical;
            else std::printf("  %s: not the same bytes\n", e.path.c_str());
            gt3r::course::RoadBuildOptions o;
            o.every_segment_reshaped = true;
            forced += gt3r::course::gtrw_build(road, r.road, nullptr, o) == Bytes(road.begin(), road.end());
        }
        if (!courses) continue;
        roads += courses;
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("  %s: %zu GTRW roads, %zu the same bytes (every segment taken as reshaped: %zu), %.1f s\n", disc->info().key.c_str(), courses,
                    identical, forced, seconds);
        CHECK(identical == courses);
    }
    if (!roads) SKIP("no Prologue disc in GT4R_DISC");
}
