// A course's layout as objects of its .glb (src/gt4r/formats/course/runway_layout.h, docs/formats/course.md "The
// layout"): the walls, places, checkpoints and drivers' lines read back exactly, made by the rules when changed, and a
// course of one's own raced.

#include "test_framework.h"

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/course_recipe.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/course/runway_build.h"
#include "gt4r/formats/course/runway_layout.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/race/race_flow.h"
#include "gt4r/race/sections.h"
#include "gt4r/sim/ai/run.h"
#include "gt4r/sim/ground.h"

#include "formats/course/road_glb.h"
#include "formats/model/gltf.h"
#include "formats/model/gltf_export.h"
#include "base/file.h"
#include "vfs/vfs.h"

#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <map>
#include <numbers>
#include <set>

using namespace gt4r;

namespace {

constexpr double kPi = std::numbers::pi;

u32 bits(float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    return v;
}
float pt_f(const std::array<u8, 0x40>& r, size_t o) {
    float f;
    std::memcpy(&f, r.data() + o, 4);
    return f;
}

std::optional<Bytes> read_of(Disc& disc, const std::string& path) {
    const gt3r::Volume::Entry* e = disc.volume().find(path);
    return e ? std::optional<Bytes>(disc.volume().read(*e)) : std::nullopt;
}
Bytes glb_of(const gt3r::GlbPlainLayer& layer) { return gt3r::export_glb_layers({}, {}, {}, {layer}); }

// A course .glb of a course file and drivers' file with these plain layers (road, layout).
Bytes course_glb_with(ByteSpan course, ByteSpan ad, const std::vector<gt3r::GlbPlainLayer>& layers, const std::vector<gt3r::GlbLayer>& models = {}) {
    const course::CourseFile file = course::CourseFile::parse(course);
    std::vector<const course::Section*> order;
    for (const course::Section& s : file.sections()) order.push_back(&s);
    std::sort(order.begin(), order.end(), [](const course::Section* a, const course::Section* b) { return a->offset < b->offset; });
    std::vector<gt3r::GlbBlob> blobs{{"table", course.subspan(0, order[0]->offset)}};
    for (const course::Section* s : order) blobs.push_back({"slot " + std::to_string(s->slot), course.subspan(s->offset, s->size)});
    if (!ad.empty()) blobs.push_back({"drivers", ad});
    return gt3r::export_glb_layers(models, {}, blobs, layers);
}

gt3r::GlbPlainMesh* mesh_named(gt3r::GlbPlainLayer& l, const std::string& name) {
    for (gt3r::GlbPlainMesh& m : l.meshes)
        if (m.name == name) return &m;
    return nullptr;
}

// The course distance of a point (the physics' query), NaN off the course.
float distance_at(const sim::RoadGround& g, float x, float y, float z) {
    bool on = false;
    const gt3r::ee::F p[3] = {gt3r::ee::F(x), gt3r::ee::F(y + 1.0f), gt3r::ee::F(z)};
    const float d = g.course_distance(p, -1, &on).host();
    return on ? d : NAN;
}

std::vector<Disc*> gt4_discs() {
    std::vector<Disc*> out;
    for (const auto& d : test::discs())
        if (d->info().game == Game::GT4 && d->volume().find("crs/autumn")) out.push_back(d.get());
    return out;
}

} // namespace

TEST(course_layout_rules) {
    // Headings: the direction (-sin h, cos h) in the drivers' frame (-x, z of the course).
    CHECK(std::fabs(course::ai_heading_of(0, 1)) < 1e-6f);                // (course +z: the frame's +y)
    CHECK(std::fabs(course::ai_heading_of(1, 0) - float(kPi / 2)) < 1e-6f); // (course +x: the frame's -x, a left turn from +y)
    // Wall lookups: every wall vertex first, runs found there, other lists added once.
    std::vector<u32> words;
    const std::vector<s16> t = course::rnw4_wall_lookups(5, {{}, {1, 2, 3}, {0, 4}, {0, 4}, {4}}, words);
    CHECK((t == std::vector<s16>{0, 1, 2, 3, 4, 0, 4}));
    CHECK(words[0] == 0 && words[1] == (1u | 3u << 24) && words[2] == (5u | 2u << 24) && words[3] == words[2] && words[4] == (4u | 1u << 24));
    // A triangle's walls: within 8 m seen from above.
    const std::vector<course::Runway::WallVertex> walls{{{0, 0, 0}, 2}, {{0, 0, 100}, 0xFFFE}, {{20, 0, 0}, 2}, {{20, 0, 100}, 0xFFFE}};
    const auto lists = course::rnw4_triangle_walls({{5, 0, 40}, {8, 0, 40}, {5, 0, 45}, {12.5f, 0, 50}, {13, 0, 50}, {12.5f, 0, 52}},
                                                   {{0, 1, 2}, {3, 4, 5}}, walls);
    CHECK((lists[0] == std::vector<u16>{0, 1}));    // (5 m from the wall at x 0, 12 m from the one at 20)
    CHECK((lists[1] == std::vector<u16>{2, 3}));    // (7 m from x 20)
}

// Every course: the layer read back untouched gives the road and drivers' file byte for byte; every object made by the
// rules alone, how far they reproduce the disc.
TEST(disc_course_layout_round_trip) {
    const std::vector<Disc*> discs = gt4_discs();
    if (discs.empty()) SKIP("needs a Gran Turismo 4 disc");
    for (Disc* disc : discs) {
        const auto start = std::chrono::steady_clock::now();
        size_t courses = 0, identical = 0, ad_identical = 0, walls_same = 0, grid_same = 0, pits_same = 0, cp_same = 0;
        size_t tris = 0, tri_sets = 0, tri_words = 0, cps = 0, mids = 0, probes = 0, probes_same = 0, probes_off = 0;
        size_t ai_points = 0, ai_xy = 0, ai_head = 0, ai_head_near = 0, ai_radius = 0, ai_lines = 0, ai_lines_same = 0;
        double dist_err = 0, len_err = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const ByteSpan rnw4 = course::CourseFile::parse(data).section(data, course::kSlotRunway);
            if (!course::Runway::is_runway(rnw4)) continue;
            const Bytes ad = read_of(*disc, e.path + ".ad").value_or(Bytes{});
            ++courses;
            const Bytes glb = glb_of(course::rnw4_layout_layer(rnw4, ad));
            const course::Rnw4LayoutFromGlb same = course::rnw4_layout_from_glb(glb, rnw4, ad);
            identical += same.rnw4 == Bytes(rnw4.begin(), rnw4.end()), ad_identical += same.ad == ad;
            if (same.rnw4 != Bytes(rnw4.begin(), rnw4.end()) || same.ad != ad) std::printf("  %s: not read back as it was\n", e.path.c_str());

            // Made by the rules alone.
            course::Rnw4LayoutOptions o;
            o.always_rebuilt = true;
            const course::Rnw4LayoutFromGlb made = course::rnw4_layout_from_glb(glb, rnw4, ad, o);
            const course::Runway a = course::Runway::parse(rnw4), b = course::Runway::parse(made.rnw4);
            bool w = a.wall_vertices.size() == b.wall_vertices.size();
            for (size_t i = 0; w && i < a.wall_vertices.size(); ++i)
                w = std::memcmp(&a.wall_vertices[i], &b.wall_vertices[i], sizeof(course::Runway::WallVertex)) == 0;
            walls_same += w;
            auto place_same = [](const std::vector<course::Runway::Place>& x, const std::vector<course::Runway::Place>& y) {
                if (x.size() != y.size()) return false;
                for (size_t i = 0; i < x.size(); ++i)
                    if (std::memcmp(&x[i], &y[i], sizeof(course::Runway::Place)) != 0) return false;
                return true;
            };
            grid_same += place_same(a.grid, b.grid), pits_same += place_same(a.pit_stops, b.pit_stops);
            CHECK(a.triangles.size() == b.triangles.size());
            for (size_t t = 0; t < a.triangles.size() && t < b.triangles.size(); ++t) {
                auto list = [](const course::Runway& r, size_t t) {
                    const u32 w = r.triangles[t].flags, first = w & 0xFFFFFF, n = w >> 24;
                    std::set<s16> s;
                    for (u32 k = first; k < first + n && k < r.wall_indices.size(); ++k) s.insert(r.wall_indices[k]);
                    return s;
                };
                ++tris, tri_sets += list(a, t) == list(b, t), tri_words += a.triangles[t].flags == b.triangles[t].flags;
            }
            CHECK(a.checkpoints.size() == b.checkpoints.size());
            bool c_all = a.checkpoints.size() == b.checkpoints.size();
            // (by their places: read without their numbers they go in the order of their distances, from the lap's start)
            std::map<std::array<u32, 6>, std::vector<size_t>> by_ends;
            auto ends = [](const course::Runway::Checkpoint& c) {
                // (by value: a .glb's positions give -0 back as 0)
                return std::array<u32, 6>{bits(c.left.x + 0.0f), bits(c.left.y + 0.0f), bits(c.left.z + 0.0f), bits(c.right.x + 0.0f),
                                          bits(c.right.y + 0.0f), bits(c.right.z + 0.0f)};
            };
            for (size_t k = b.checkpoints.size(); k-- > 0;) by_ends[ends(b.checkpoints[k])].push_back(k);
            for (size_t k = 0; k < a.checkpoints.size(); ++k) {
                const auto it = by_ends.find(ends(a.checkpoints[k]));
                CHECK(it != by_ends.end() && !it->second.empty());
                if (it == by_ends.end() || it->second.empty()) continue;
                const auto &x = a.checkpoints[k], &y = b.checkpoints[it->second.back()];
                it->second.pop_back();
                ++cps;
                mids += bits(x.middle.x) == bits(y.middle.x) && bits(x.middle.y) == bits(y.middle.y) && bits(x.middle.z) == bits(y.middle.z);
                c_all = c_all && std::memcmp(&x, &y, sizeof x) == 0;
                double d = std::fabs(double(x.v) - y.v);
                if (a.length > 0) d = std::min(d, std::fabs(d - a.length)); // (a lap's end)
                dist_err = std::max(dist_err, d);
            }
            cp_same += c_all;
            len_err = std::max(len_err, std::fabs(double(a.length) - b.length));
            // The distance along the course at triangle centres (every 7th).
            const sim::RoadGround ga(a), gb(b);
            for (size_t t = 0; t < a.triangles.size(); t += 7) {
                float c[3] = {0, 0, 0};
                for (u16 v : a.triangles[t].v) c[0] += a.vertices[v].pos.x / 3, c[1] += a.vertices[v].pos.y / 3, c[2] += a.vertices[v].pos.z / 3;
                const float da = distance_at(ga, c[0], c[1], c[2]), db = distance_at(gb, c[0], c[1], c[2]);
                if (std::isnan(da)) continue;
                ++probes;
                if (std::isnan(db)) ++probes_off;
                else if (std::fabs(da - db) < 1.0f || std::fabs(std::fabs(da - db) - b.length) < 1.0f) ++probes_same;
            }
            // The drivers' lines.
            const std::optional<course::AdLines> la = ad.empty() ? std::nullopt : course::ad_lines(ad);
            const std::optional<course::AdLines> lb = made.ad.empty() ? std::nullopt : course::ad_lines(made.ad);
            if (la && lb)
                for (size_t li = 0; li < 8; ++li) {
                    if (la->lines[li].empty()) continue;
                    ++ai_lines, ai_lines_same += la->lines[li] == lb->lines[li];
                    for (size_t k = 0; k < la->lines[li].size() && k < lb->lines[li].size(); ++k) {
                        const auto &x = la->lines[li][k], &y = lb->lines[li][k];
                        ++ai_points;
                        ai_xy += std::memcmp(x.data() + 4, y.data() + 4, 8) == 0;
                        ai_head += std::memcmp(x.data() + 0x24, y.data() + 0x24, 4) == 0;
                        ai_head_near += std::fabs(std::remainder(double(pt_f(x, 0x24)) - pt_f(y, 0x24), 2 * kPi)) < 1e-3;
                        ai_radius += std::fabs(pt_f(x, 0x18) - pt_f(y, 0x18)) < 1e-3f;
                    }
                }
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        auto pc = [](size_t a, size_t b) { return b ? 100.0 * double(a) / double(b) : 0.0; };
        std::printf("  %s: %zu courses; untouched: roads %zu, drivers' files %zu the same byte for byte\n", disc->info().key.c_str(), courses, identical,
                    ad_identical);
        std::printf("  made by the rules: walls %zu, start places %zu, pit stops %zu, checkpoints %zu courses bitwise; triangles' walls the same "
                    "%zu/%zu (%.2f%%), words %.2f%%\n",
                    walls_same, grid_same, pits_same, cp_same, tri_sets, tris, pc(tri_sets, tris), pc(tri_words, tris));
        std::printf("  checkpoints %zu: middles bitwise %.2f%%, distances within %.3f m, lap within %.3f m; distance along the course at %zu "
                    "points: the same (1 m) %.3f%%, off the course %zu\n",
                    cps, pc(mids, cps), dist_err, len_err, probes, pc(probes_same, probes), probes_off);
        std::printf("  drivers' lines %zu (the same %zu), points %zu: place %.2f%%, heading bitwise %.2f%% (1e-3 rad %.2f%%), radius (1 mm) %.2f%%; %.1f s\n",
                    ai_lines, ai_lines_same, ai_points, pc(ai_xy, ai_points), pc(ai_head, ai_points), pc(ai_head_near, ai_points), pc(ai_radius, ai_points),
                    seconds);
        CHECK(courses >= 100 && identical == courses && ad_identical == courses);
        CHECK(pc(tri_sets, tris) > 97.0 && pc(probes_same, probes) > 99.0 && len_err < 0.1 && ai_xy == ai_points && pc(mids, cps) > 99.9);
        CHECK(pc(ai_head_near, ai_points) > 95.0);
    }
}

// Edits: a wall point, a start place, a drivers' line point and a checkpoint, each changing only what depends on it.
TEST(disc_course_layout_edits) {
    const std::vector<Disc*> discs = gt4_discs();
    if (discs.empty()) SKIP("needs a Gran Turismo 4 disc");
    for (Disc* disc : discs) {
        const Bytes data = *read_of(*disc, "crs/autumn"), ad = *read_of(*disc, "crs/autumn.ad");
        const ByteSpan rnw4 = course::CourseFile::parse(data).section(data, course::kSlotRunway);
        const course::Runway orig = course::Runway::parse(rnw4);
        const gt3r::GlbPlainLayer layer = course::rnw4_layout_layer(rnw4, ad);

        // Every line gone, the places kept (a 3D program that left the edges out): refused, naming its setting. One wall
        // gone: an edit.
        {
            gt3r::GlbPlainLayer l = layer;
            std::erase_if(l.meshes, [](const gt3r::GlbPlainMesh& m) {
                return std::any_of(m.primitives.begin(), m.primitives.end(), [](const gt3r::GlbPlainPrimitive& p) { return p.lines; });
            });
            std::string why;
            try {
                (void)course::rnw4_layout_from_glb(glb_of(l), rnw4, ad);
            } catch (const FormatError& e) {
                why = e.what();
            }
            CHECK(why.find("Loose Edges") != std::string::npos);
            gt3r::GlbPlainLayer one = layer;
            std::erase_if(one.meshes, [](const gt3r::GlbPlainMesh& m) { return m.name == "wall 0"; });
            CHECK(one.meshes.size() + 1 == layer.meshes.size());
            CHECK(course::rnw4_layout_from_glb(glb_of(one), rnw4, ad).walls);
            // The checkpoints gone: refused (nothing would count the laps).
            gt3r::GlbPlainLayer none = layer;
            std::erase_if(none.meshes, [](const gt3r::GlbPlainMesh& m) { return m.name == "checkpoints"; });
            CHECK(none.meshes.size() + 1 == layer.meshes.size());
            why.clear();
            try {
                (void)course::rnw4_layout_from_glb(glb_of(none), rnw4, ad);
            } catch (const FormatError& e) {
                why = e.what();
            }
            CHECK(why.find("checkpoint") != std::string::npos);
        }
        // Every wall taken away, then drawn again on the road left without: the same walls, each triangle's run in the
        // lookups, the other tables where their pointers say.
        {
            gt3r::GlbPlainLayer bare = layer;
            std::erase_if(bare.meshes, [](const gt3r::GlbPlainMesh& m) { return m.name.rfind("wall ", 0) == 0; });
            const Bytes without = course::rnw4_layout_from_glb(glb_of(bare), rnw4, ad).rnw4;
            const course::Runway w = course::Runway::parse(without);
            CHECK(w.wall_vertices.empty() && w.wall_indices.empty() && w.triangles.size() == orig.triangles.size());
            const course::Runway b = course::Runway::parse(course::rnw4_layout_from_glb(glb_of(layer), without, ad).rnw4);
            CHECK(b.wall_vertices.size() == orig.wall_vertices.size() && b.grid.size() == orig.grid.size() && b.pit_stops.size() == orig.pit_stops.size());
            CHECK(b.checkpoints.size() == orig.checkpoints.size() && b.checkpoint_lookup == orig.checkpoint_lookup && b.tree == orig.tree);
            bool same = b.wall_vertices.size() == orig.wall_vertices.size();
            for (size_t i = 0; same && i < b.wall_vertices.size(); ++i) same = std::memcmp(&b.wall_vertices[i].pos, &orig.wall_vertices[i].pos, 12) == 0;
            CHECK(same);
            size_t walled = 0, was_walled = 0, wrong = 0;
            for (size_t t = 0; t < b.triangles.size(); ++t) {
                const u32 f = b.triangles[t].flags;
                walled += (f >> 24) != 0, was_walled += (orig.triangles[t].flags >> 24) != 0;
                for (u32 k = f & 0xFFFFFF; k < (f & 0xFFFFFF) + (f >> 24); ++k)
                    wrong += k >= b.wall_indices.size() || u16(b.wall_indices[k]) >= b.wall_vertices.size();
            }
            std::printf("  %s: walls drawn again: %zu triangles with walls (%zu before)\n", disc->info().key.c_str(), walled, was_walled);
            CHECK(wrong == 0 && walled > 0 && walled * 10 > was_walled * 9 && walled * 10 < was_walled * 11);
        }

        // A wall point 1 m out: only its own record, and the walls of the triangles near it.
        {
            gt3r::GlbPlainLayer l = layer;
            gt3r::GlbPlainMesh* m = mesh_named(l, "wall 0");
            CHECK(m && m->positions.size() >= 30);
            m->positions[3 * 9] += 1.0f;
            const course::Rnw4LayoutFromGlb r = course::rnw4_layout_from_glb(glb_of(l), rnw4, ad);
            CHECK(r.walls && !r.grid && !r.checkpoints && r.ad == ad);
            const course::Runway b = course::Runway::parse(r.rnw4);
            CHECK(b.wall_vertices.size() == orig.wall_vertices.size() && b.triangles.size() == orig.triangles.size());
            const course::Runway::WallVertex& moved = orig.wall_vertices[9];
            for (size_t i = 0; i < b.wall_vertices.size(); ++i)
                if (i == 9) CHECK(b.wall_vertices[i].pos.x == moved.pos.x + 1.0f && b.wall_vertices[i].tag == moved.tag);
                else CHECK(std::memcmp(&b.wall_vertices[i], &orig.wall_vertices[i], sizeof moved) == 0);
            CHECK(b.vertices.size() == orig.vertices.size() && b.tree == orig.tree && b.grid.size() == orig.grid.size());
            // (a triangle whose walls changed lies within reach of the moved walls)
            size_t changed = 0;
            for (size_t t = 0; t < b.triangles.size(); ++t) {
                auto list = [](const course::Runway& r, size_t t) {
                    std::vector<s16> s;
                    const u32 w = r.triangles[t].flags;
                    for (u32 k = w & 0xFFFFFF; k < (w & 0xFFFFFF) + (w >> 24); ++k) s.push_back(r.wall_indices[k]);
                    return s;
                };
                if (list(b, t) == list(orig, t)) continue;
                ++changed;
                const course::Vec3& p = b.vertices[b.triangles[t].v[0]].pos;
                CHECK(std::hypot(p.x - moved.pos.x, p.z - moved.pos.z) < 100.0f);
            }
            std::printf("  %s: a wall point 1 m out: %zu triangles' walls otherwise\n", disc->info().key.c_str(), changed);
        }
        // A start place 2 m along x: only its record.
        {
            gt3r::GlbPlainLayer l = layer;
            for (gt3r::GlbPlainEmpty& e : l.empties)
                if (e.name == "grid 2") e.position[0] += 2.0f;
            const course::Rnw4LayoutFromGlb r = course::rnw4_layout_from_glb(glb_of(l), rnw4, ad);
            CHECK(r.grid && !r.walls && !r.checkpoints);
            CHECK(r.rnw4.size() == rnw4.size());
            const u32 at = rd32(rnw4, 0x5C) + 0x10;
            for (size_t i = 0; i < rnw4.size() && i < r.rnw4.size(); ++i)
                if (r.rnw4[i] != rnw4[i]) CHECK(i >= at && i < at + 4);
            CHECK(std::fabs(course::Runway::parse(r.rnw4).grid[1].pos.x - orig.grid[1].pos.x - 2.0f) < 1e-3f);
        }
        // A point of the main line 1 m along x: its place, its heading, and the next point's heading and the arc's radius.
        {
            gt3r::GlbPlainLayer l = layer;
            gt3r::GlbPlainMesh* m = mesh_named(l, "ai line 6");
            CHECK(m != nullptr);
            m->positions[3 * 10] += 1.0f;
            const course::Rnw4LayoutFromGlb r = course::rnw4_layout_from_glb(glb_of(l), rnw4, ad);
            CHECK(r.rnw4 == Bytes(rnw4.begin(), rnw4.end()) && r.ai_lines[6]);
            const course::AdLines a = *course::ad_lines(ad), b = *course::ad_lines(r.ad);
            CHECK(r.ad.size() == ad.size());
            for (size_t li = 0; li < 8; ++li) {
                CHECK(a.lines[li].size() == b.lines[li].size());
                for (size_t k = 0; k < a.lines[li].size() && k < b.lines[li].size(); ++k) {
                    if (a.lines[li][k] == b.lines[li][k]) continue;
                    CHECK(li == 6 && (k == 9 || k == 10 || k == 11));
                    for (size_t o = 0; o < 0x40; ++o)
                        if (a.lines[li][k][o] != b.lines[li][k][o]) CHECK((k == 10 && o >= 4 && o < 8) || (o >= 0x24 && o < 0x28) || (o >= 0x18 && o < 0x1C));
                }
            }
            CHECK(pt_f(b.lines[6][10], 4) == pt_f(a.lines[6][10], 4) - 1.0f); // (the file's x is the course's -x)
        }
        // A checkpoint taken away: one fewer, the lap measured again (within a metre: the stretch is nearly straight), the
        // distance along the course still rising round the lap.
        {
            gt3r::GlbPlainLayer l = layer;
            gt3r::GlbPlainMesh* m = mesh_named(l, "checkpoints");
            CHECK(m != nullptr);
            auto& idx = m->primitives[0].indices;
            idx.erase(idx.begin() + 2 * 20, idx.begin() + 2 * 21);
            const course::Rnw4LayoutFromGlb r = course::rnw4_layout_from_glb(glb_of(l), rnw4, ad);
            CHECK(r.checkpoints && !r.walls);
            const course::Runway b = course::Runway::parse(r.rnw4);
            CHECK(b.checkpoints.size() + 1 == orig.checkpoints.size());
            const float shorter = orig.length - b.length;
            CHECK(shorter >= 0 && shorter < 5.0f);
            const sim::RoadGround g(b), go(orig);
            size_t probes = 0, near = 0;
            for (size_t t = 0; t < b.triangles.size(); t += 13) {
                const course::Vec3& p = b.vertices[b.triangles[t].v[0]].pos;
                const float da = distance_at(go, p.x, p.y, p.z), db = distance_at(g, p.x, p.y, p.z);
                if (std::isnan(da)) continue;
                ++probes;
                const float d = std::fabs(da - db);
                near += d < shorter + 1.0f || std::fabs(d - b.length) < shorter + 1.0f;
            }
            std::printf("  %s: a checkpoint taken away: lap %.2f m (was %.2f), the distance along the course within the metres lost + 1 at %zu/%zu points\n",
                        disc->info().key.c_str(), double(b.length), double(orig.length), near, probes);
            CHECK(probes > 0 && near * 100 >= probes * 99);
        }
    }
}

namespace {

// A ring of one's own (radius R round `centre` at height y): its road, walls, start places, checkpoints and drivers'
// lines, as layers of autumn's course .glb. The cars go round with the angle rising (from +x toward +z).
struct Ring {
    float cx = 0, cy = 0, cz = 0, r = 80, half = 6;
    int n = 48;
    std::array<float, 3> at(double th, double rr) const { return {cx + float(rr * std::cos(th)), cy, cz + float(rr * std::sin(th))}; }
};

std::vector<gt3r::GlbPlainLayer> ring_layers(const Ring& g, ByteSpan rnw4, ByteSpan ad) {
    gt3r::GlbPlainLayer road = gt3r::course::road_glb_layer(course::rnw4_road_mesh(rnw4), course::gt4_road_surfaces());
    int tarmac = -1;
    for (size_t i = 0; i < road.materials.size(); ++i)
        if (road.materials[i].name == "surface tarmac") tarmac = int(i);
    CHECK(tarmac >= 0);
    gt3r::GlbPlainMesh m;
    m.name = "segment 0";
    gt3r::GlbPlainPrimitive p;
    p.material = tarmac;
    for (int i = 0; i < g.n; ++i) {
        const double th = 2 * kPi * i / g.n;
        for (double rr : {g.r - g.half, g.r + g.half}) {
            const auto q = g.at(th, rr);
            m.positions.insert(m.positions.end(), q.begin(), q.end());
        }
    }
    for (u32 i = 0; i < u32(g.n); ++i) {
        const u32 a = 2 * i, b = 2 * i + 1, c = 2 * ((i + 1) % u32(g.n)), d = c + 1;
        // (wound so (c - a) x (b - a) points up)
        p.indices.insert(p.indices.end(), {a, c, b, b, c, d});
    }
    m.primitives.push_back(std::move(p));
    road.meshes = {std::move(m)};

    gt3r::GlbPlainLayer layout = course::rnw4_layout_layer(rnw4, ad);
    layout.meshes.clear(), layout.empties.clear();
    // Walls a metre off the road's edges.
    for (double rr : {g.r - g.half - 1, g.r + g.half + 1}) {
        gt3r::GlbPlainMesh w;
        w.name = rr < g.r ? "wall inner" : "wall outer";
        gt3r::GlbPlainPrimitive lp{0, {}, true};
        for (int i = 0; i < g.n; ++i) {
            const auto q = g.at(2 * kPi * i / g.n, rr);
            w.positions.insert(w.positions.end(), q.begin(), q.end());
            lp.indices.insert(lp.indices.end(), {u32(i), u32((i + 1) % g.n)});
        }
        w.primitives.push_back(std::move(lp));
        layout.meshes.push_back(std::move(w));
    }
    // Six start places behind the line (at angle 0), two abreast, 8 m apart.
    for (int k = 0; k < 6; ++k) {
        const double th = -(10.0 + 8.0 * (k / 2)) / g.r;
        const auto q = g.at(th, g.r + ((k & 1) ? 2.5 : -2.5));
        gt3r::GlbPlainEmpty e;
        e.name = "grid " + std::to_string(k + 1);
        e.position = q;
        e.yaw = float(-th); // (the car's heading h faces (sin h, cos h): along the rising angle, (-sin th, cos th))
        layout.empties.push_back(std::move(e));
    }
    // A checkpoint across the road every 7.5 degrees, numbered from the line, 10 m past the road's edges.
    {
        gt3r::GlbPlainMesh c;
        c.name = "checkpoints";
        gt3r::GlbPlainAttribute idx{"_GT3R_CHECKPOINT", 1, {}};
        gt3r::GlbPlainPrimitive lp{0, {}, true};
        for (int i = 0; i < g.n; ++i) {
            const double th = 2 * kPi * i / g.n;
            for (double rr : {g.r + g.half + 10, g.r - g.half - 10}) {
                const auto q = g.at(th, rr);
                c.positions.insert(c.positions.end(), q.begin(), q.end());
                idx.values.push_back(float(i));
            }
            lp.indices.insert(lp.indices.end(), {u32(2 * i), u32(2 * i + 1)});
        }
        c.attributes = {std::move(idx)};
        c.primitives.push_back(std::move(lp));
        layout.meshes.push_back(std::move(c));
    }
    // The drivers' lines: the main line (6) on the middle, the passing lines on the right (1, the inside) and the left (2),
    // arcs of their radius (turning right in the drivers' frame, so negative); the other lines left out.
    for (const auto& [line, rr] : {std::pair{6, double(g.r)}, std::pair{1, g.r - 3.0}, std::pair{2, g.r + 3.0}}) {
        gt3r::GlbPlainMesh a;
        a.name = "ai line " + std::to_string(line);
        gt3r::GlbPlainAttribute rad{"_GT3R_AI_RADIUS", 1, {}};
        gt3r::GlbPlainPrimitive lp{0, {}, true};
        constexpr int kPoints = 24;
        for (int i = 0; i < kPoints; ++i) { // (a loop: the last point's arc ends at the first)
            const auto q = g.at(2 * kPi * i / kPoints + 0.05, rr);
            a.positions.insert(a.positions.end(), q.begin(), q.end());
            rad.values.push_back(float(-rr));
            lp.indices.insert(lp.indices.end(), {u32(i), u32((i + 1) % kPoints)});
        }
        a.attributes = {std::move(rad)};
        a.primitives.push_back(std::move(lp));
        layout.meshes.push_back(std::move(a));
    }
    return {road, layout};
}

// The ring's scenery as a 3D program makes it (no native data): the road layer's own triangles in grey, a green field
// inside and outside, and red and white walls 1 m high beyond the road's edges, every face drawn from both sides.
gt3r::scene::Model ring_scenery(const gt3r::GlbPlainLayer& road, const Ring& g) {
    gt3r::scene::Model m;
    m.name = "ring";
    auto rgba = [](float r, float gr, float b) { return u32(r * 255) | u32(gr * 255) << 8 | u32(b * 255) << 16 | 0xFFu << 24; };
    for (const gt3r::GlbPlainMesh& rm : road.meshes) {
        gt3r::scene::Mesh mesh;
        mesh.name = "road";
        for (const gt3r::GlbPlainPrimitive& p : rm.primitives)
            for (u32 i : p.indices) {
                gt3r::scene::Vertex v;
                std::copy(rm.positions.begin() + 3 * i, rm.positions.begin() + 3 * i + 3, v.pos);
                v.color = rgba(0.35f, 0.35f, 0.37f);
                mesh.indices.push_back(u32(mesh.vertices.size()));
                mesh.vertices.push_back(v);
            }
        mesh.primitives.push_back({});
        mesh.primitives.back().index_count = u32(mesh.indices.size());
        mesh.primitives.back().flags = gt3r::scene::kDoubleSided;
        m.meshes.push_back(std::move(mesh));
    }
    auto band = [&](const std::string& name, double r0, double r1, float h0, float h1, int n, bool stripes, u32 color) {
        gt3r::scene::Mesh mesh;
        mesh.name = name;
        for (int k = 0; k < n; ++k) {
            const double a0 = 2 * kPi * k / n, a1 = 2 * kPi * (k + 1) / n;
            const u32 c = stripes && (k & 1) ? rgba(0.9f, 0.9f, 0.9f) : color;
            std::array<std::array<float, 3>, 4> q = {g.at(a0, r0), g.at(a0, r1), g.at(a1, r0), g.at(a1, r1)};
            q[0][1] += h0, q[2][1] += h0, q[1][1] += h1, q[3][1] += h1;
            const u32 base = u32(mesh.vertices.size());
            for (const auto& p : q) {
                gt3r::scene::Vertex v;
                std::copy(p.begin(), p.end(), v.pos);
                v.color = c;
                mesh.vertices.push_back(v);
            }
            for (u32 t : {0u, 1u, 2u, 2u, 1u, 3u}) mesh.indices.push_back(base + t);
        }
        mesh.primitives.push_back({});
        mesh.primitives.back().index_count = u32(mesh.indices.size());
        mesh.primitives.back().flags = gt3r::scene::kDoubleSided;
        m.meshes.push_back(std::move(mesh));
    };
    const double in = g.r - g.half, out = g.r + g.half;
    band("field inside", 0, in - 3, -0.02f, -0.02f, 72, false, rgba(0.25f, 0.5f, 0.2f));
    band("verge inside", in - 3, in, -0.02f, -0.02f, 72, false, rgba(0.25f, 0.5f, 0.2f));
    band("verge outside", out, out + 3, -0.02f, -0.02f, 72, false, rgba(0.25f, 0.5f, 0.2f));
    band("field outside", out + 3, out + 300, -0.02f, -0.02f, 72, false, rgba(0.25f, 0.5f, 0.2f));
    band("wall inside", in - 1, in - 1, 0, 1, 72, true, rgba(0.8f, 0.1f, 0.1f));
    band("wall outside", out + 1, out + 1, 0, 1, 72, true, rgba(0.8f, 0.1f, 0.1f));
    m.compute_bounds();
    return m;
}

// The height of the model's triangles under (x, z) nearest `near`; NaN where none is.
float model_height_at(const gt3r::scene::Model& m, float x, float z, float near) {
    float best = NAN;
    for (const gt3r::scene::Mesh& mesh : m.meshes)
        for (size_t t = 0; t + 2 < mesh.indices.size(); t += 3) {
            const float* p[3] = {mesh.vertices[mesh.indices[t]].pos, mesh.vertices[mesh.indices[t + 1]].pos, mesh.vertices[mesh.indices[t + 2]].pos};
            const float d = (p[1][0] - p[0][0]) * (p[2][2] - p[0][2]) - (p[2][0] - p[0][0]) * (p[1][2] - p[0][2]);
            if (std::fabs(d) < 1e-9f) continue;
            const float u = ((x - p[0][0]) * (p[2][2] - p[0][2]) - (p[2][0] - p[0][0]) * (z - p[0][2])) / d;
            const float v = ((p[1][0] - p[0][0]) * (z - p[0][2]) - (x - p[0][0]) * (p[1][2] - p[0][2])) / d;
            if (u < -1e-4f || v < -1e-4f || u + v > 1 + 1e-4f) continue;
            const float h = p[0][1] + u * (p[1][1] - p[0][1]) + v * (p[2][1] - p[0][1]);
            if (!(std::fabs(h - near) >= std::fabs(best - near))) best = h;
        }
    return best;
}

} // namespace

// A course of one's own: a ring on Autumn Ring's ground made from a course .glb's road and layout layers, served by a mod's
// recipe (base autumn, its road the .glb's) as the game reads it, and raced: the cars start behind the line on lap 0 and
// count their laps round it.
TEST(disc_course_layout_new_course) {
    Disc* disc = nullptr;
    for (Disc* d : gt4_discs())
        if (d->info().key == "SCUS-97328" || !disc) disc = d;
    if (!disc) SKIP("needs a Gran Turismo 4 disc");
    const Bytes data = *read_of(*disc, "crs/autumn"), ad = *read_of(*disc, "crs/autumn.ad");
    const ByteSpan rnw4 = course::CourseFile::parse(data).section(data, course::kSlotRunway);
    const course::Runway autumn = course::Runway::parse(rnw4);
    Ring g;
    g.cx = autumn.grid[0].pos.x, g.cy = autumn.grid[0].pos.y, g.cz = autumn.grid[0].pos.z;
    const std::vector<gt3r::GlbPlainLayer> layers = ring_layers(g, rnw4, ad);
    const gt3r::scene::Model scenery = ring_scenery(layers[0], g);
    gt3r::GlbLayer scenery_layer;
    scenery_layer.model = &scenery, scenery_layer.name = "scenery";
    const Bytes glb = course_glb_with(data, ad, layers, {scenery_layer});

    // A scenery of one's own takes its draw settings from a course's scenery: refused without one.
    {
        const course::CourseFile fa = course::CourseFile::parse(data);
        bool refused = false;
        try {
            course::plain_scenery(scenery, {}, fa.section(data, course::kSlotEnv));
        } catch (const FormatError&) {
            refused = true;
        }
        CHECK(refused);
    }

    // The mod: courses/ring.ini (base autumn, the road part the .glb) and the .glb.
    const std::filesystem::path mods = std::filesystem::temp_directory_path() / "gt4r_test_course_layout" / "mods", mod = mods / "ring";
    std::filesystem::remove_all(mods);
    std::filesystem::create_directories(mod / "courses");
    CHECK(gt3r::write_host_file((mod / "mod.ini").generic_string(), Bytes{'[', 'm', 'o', 'd', ']', '\n'}));
    const std::string ini = "[course]\nname = Ring\nbase = autumn\n[parts]\nroad = ring.glb\nscenery = ring.glb\n";
    CHECK(gt3r::write_host_file((mod / "courses" / "ring.ini").generic_string(), Bytes(ini.begin(), ini.end())));
    CHECK(gt3r::write_host_file((mod / "ring.glb").generic_string(), glb));
    auto vfs = std::make_shared<gt3r::Vfs>(&disc->volume());
    vfs->set_course_recipes(course::mod_course_recipes(&disc->volume()));
    vfs->scan_mods(mods.generic_string(), nullptr);
    const std::optional<Bytes> served = vfs->read("crs/ring"), served_ad = vfs->read("crs/ring.ad");
    CHECK(served && served_ad && !served_ad->empty());
    if (!served || !served_ad) return;

    // The course: autumn's but for its road and scenery (the lists naming autumn's models left out); a ring of 2 pi R
    // round, its split points at autumn's shares of the lap.
    const course::CourseFile f = course::CourseFile::parse(*served), fa = course::CourseFile::parse(data);
    const std::vector<int> lists = course::scenery_list_slots();
    for (const course::Section& s : fa.sections()) {
        if (s.slot == course::kSlotRunway || s.slot == course::kSlotWorld) continue;
        const ByteSpan now = f.section(*served, s.slot), was = ByteSpan(data).subspan(s.offset, s.size);
        if (std::find(lists.begin(), lists.end(), s.slot) != lists.end()) CHECK(now.empty());
        else CHECK(std::equal(now.begin(), now.end(), was.begin(), was.end()));
    }
    const ByteSpan rr = f.section(*served, course::kSlotRunway);
    const course::Runway ring = course::Runway::parse(rr);
    // The scenery: an MDLS set of a model per mesh, drawn whole; its road where the driven road is.
    {
        const ByteSpan set = f.section(*served, course::kSlotWorld);
        CHECK(mdls::is_mdls(set));
        const mdls::Header h = mdls::read_header(set);
        CHECK(h.models == scenery.meshes.size() && !h.script && h.texture_lists == 0);
        const gt3r::scene::Model drawn = mdls::build_model(set);
        size_t tris = 0, want = 0;
        for (const gt3r::scene::Mesh& m : drawn.meshes) tris += m.indices.size() / 3;
        for (const gt3r::scene::Mesh& m : scenery.meshes) // (the inner field's at its centre have two corners in one place)
            for (size_t t = 0; t + 2 < m.indices.size(); t += 3) {
                const float *a = m.vertices[m.indices[t]].pos, *b = m.vertices[m.indices[t + 1]].pos, *c = m.vertices[m.indices[t + 2]].pos;
                want += !std::equal(a, a + 3, b) && !std::equal(b, b + 3, c) && !std::equal(a, a + 3, c);
            }
        std::printf("  the ring's scenery: %u models, %zu shapes, %zu triangles (made of %zu)\n", h.models, size_t(h.shapes), tris, want);
        CHECK(tris == want);
        int lined = 0;
        for (int k = 0; k < g.n; ++k) {
            const auto q = g.at(2 * kPi * (k + 0.5) / g.n, g.r + (k % 3 - 1) * g.half * 0.6);
            float y = 0;
            if (!ring.height_at(q[0], q[2], q[1] + 10, y)) continue;
            const float h2 = model_height_at(drawn, q[0], q[2], y);
            lined += std::fabs(h2 - y) < 1e-3f;
        }
        CHECK(lined == g.n);
        // Its colors stored at 1 / the picture's scale: a grey road vertex comes back as made with the scale applied.
        const float scale = course::scenery_color_scale(f.section(*served, course::kSlotEnv));
        mdls::Options lo;
        lo.scene.color_scale = scale;
        const gt3r::scene::Model lit = mdls::build_model(set, lo);
        bool grey = false;
        for (const gt3r::scene::Mesh& m : lit.meshes)
            for (const gt3r::scene::Vertex& v : m.vertices)
                grey |= std::abs(int(v.color & 0xFF) - int(0.35f * 255)) <= 2 && std::abs(int(v.color >> 16 & 0xFF) - int(0.37f * 255)) <= 2;
        CHECK(grey);
    }
    std::printf("  the ring: %zu vertices, %zu triangles, %zu wall vertices, %zu start places, %zu checkpoints, lap %.2f m\n", ring.vertices.size(),
                ring.triangles.size(), ring.wall_vertices.size(), ring.grid.size(), ring.checkpoints.size(), double(ring.length));
    CHECK(ring.triangles.size() == size_t(2 * g.n) && ring.wall_vertices.size() == size_t(2 * g.n) && ring.grid.size() == 6);
    CHECK(ring.checkpoints.size() == size_t(g.n));
    const double chord = 2 * (g.r) * std::sin(kPi / g.n) * g.n; // (the middles' ring)
    CHECK(std::fabs(ring.length - chord) < 0.5);
    const std::vector<float> splits = race::road_list(rr, 0), was = race::road_list(rnw4, 0);
    CHECK(splits.size() == was.size() && !splits.empty());
    for (size_t i = 0; i < splits.size() && i < was.size(); ++i) CHECK(std::fabs(splits[i] / ring.length - was[i] / autumn.length) < 1e-5f);
    // Every start place behind the line: on lap 0 at the start.
    const sim::RoadGround ground(ring);
    for (const course::Runway::Place& p : ring.grid) {
        const float v = distance_at(ground, p.pos.x, p.pos.y, p.pos.z);
        CHECK(std::isfinite(v) && v > ring.length * 0.5f);
        CHECK(race::start_crossings(v, ring.length, splits, -1) == 0);
    }
    // The lines: the main line's headings along the ring.
    const course::AdLines lines = *course::ad_lines(*served_ad);
    CHECK(lines.lines[6].size() == 24 && lines.lines[1].size() == 24 && lines.lines[3].empty());
    for (size_t k = 1; k < lines.lines[6].size(); ++k) {
        const auto& q = lines.lines[6][k];
        const double x = -pt_f(q, 4) - g.cx, z = pt_f(q, 8) - g.cz, th = std::atan2(z, x);
        const double want = course::ai_heading_of(-std::sin(th), std::cos(th));
        CHECK(std::fabs(std::remainder(pt_f(q, 0x24) - want, 2 * kPi)) < 1e-3);
        CHECK(q[0] == 1 && std::fabs(pt_f(q, 0x18) + g.r) < 1e-3f);
    }

    // Raced: four cars, three laps, through the files the Vfs serves.
    const sim::ai::Field::Reader read = [vfs](const std::string& p) { return vfs->read(p); };
    const sim::ai::FieldRun run = sim::ai::run_field(*disc, read, "ring", {"ka_01", "_1100_standard_type11_49", "s500_63", "ka_01"}, 3, {}, 120);
    CHECK(std::fabs(run.lap_length - ring.length) < 1e-3f);
    for (const sim::ai::CarRun& c : run.cars) {
        std::printf("  %s: %zu laps,", c.car.c_str(), c.laps.size());
        for (double t : c.laps) std::printf(" %.2f", t);
        std::printf(" s; top %.1f m/s\n", double(c.top_speed));
        CHECK(c.finished && c.laps.size() == 3);
        for (size_t k = 1; k < c.laps.size(); ++k) CHECK(c.laps[k] > ring.length / 70.0 && c.laps[k] < ring.length / 5.0);
    }
    std::filesystem::remove_all(mods.parent_path());
}
