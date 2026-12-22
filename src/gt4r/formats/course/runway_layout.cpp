#include "gt4r/formats/course/runway_layout.h"

#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/course/runway_build.h"

#include "formats/course/layout_glb.h"
#include "formats/course/road_layout.h"
#include "formats/model/gltf.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <numbers>

namespace gt4r::course {

using namespace gt3r::course;

namespace {

constexpr double kPi = std::numbers::pi;

u32 bits(float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    return v;
}
float rdf(ByteSpan d, size_t o) {
    const u32 v = rd32(d, o);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}
void put32(u8* d, u32 v) {
    for (int k = 0; k < 4; ++k) d[k] = u8(v >> (8 * k));
}
void putf(u8* d, float f) { put32(d, bits(f)); }
bool same(const Vec3& a, const Vec3& b) { return bits(a.x) == bits(b.x) && bits(a.y) == bits(b.y) && bits(a.z) == bits(b.z); }
bool same(const Runway::Place& a, const Runway::Place& b) { return same(a.pos, b.pos) && bits(a.heading) == bits(b.heading); }
bool same(const std::vector<Runway::Place>& a, const std::vector<Runway::Place>& b) {
    if (a.size() != b.size()) return false;
    for (size_t i = 0; i < a.size(); ++i)
        if (!same(a[i], b[i])) return false;
    return true;
}

// The road's height under (x, z), else the fallback.
float road_y(const Runway& r, float x, float z, float fallback = 0) {
    float y = 0;
    return r.height_at(x, z, 1e9f, y) ? y : fallback;
}

gt3r::GlbPlainEmpty place_empty(const std::string& name, const Runway::Place& p) {
    gt3r::GlbPlainEmpty e;
    e.name = name;
    e.position = {p.pos.x, p.pos.y, p.pos.z};
    e.yaw = p.heading;
    char b[160];
    std::snprintf(b, sizeof b, "{\"x\":%.9g,\"y\":%.9g,\"z\":%.9g,\"yaw\":%.9g}", double(p.pos.x), double(p.pos.y), double(p.pos.z), double(p.heading));
    e.extras = b;
    return e;
}

// The places of the layer named for `word`, exact where they stand where they were exported.
std::vector<Runway::Place> places_of(const gt3r::GlbPlainLayer& layer, const std::string& word, bool fresh) {
    std::vector<Runway::Place> out;
    for (LayoutPlace& p : layout_places(layer, word)) {
        layout_place_exact(p, fresh);
        out.push_back({{p.pos[0], p.pos[1], p.pos[2]}, p.yaw});
    }
    return out;
}

// An ADLN point's words.
float pt_f(const std::array<u8, 0x40>& r, size_t o) {
    float f;
    std::memcpy(&f, r.data() + o, 4);
    return f;
}
void pt_put(std::array<u8, 0x40>& r, size_t o, float f) { putf(r.data() + o, f); }

// The angle nearest `near` that is `h` plus a whole number of turns.
float near_turn(double h, std::optional<float> near) {
    if (near && std::fabs(*near) < 1e4f) { // (a heading past that is no heading)
        while (h - *near > kPi) h -= 2 * kPi;
        while (*near - h > kPi) h += 2 * kPi;
    }
    return float(h);
}
double wrap(double a) { return std::remainder(a, 2 * kPi); }

} // namespace

float ai_heading_of(double dx, double dz) { return float(std::atan2(dx, dz)); }

std::optional<AdLines> ad_lines(ByteSpan d) {
    if (d.size() < 0x84 || rd32(d, 0) != 0 || rd32(d, 4) != 0x80) throw FormatError("drivers' file: no section table");
    const u32 at = rd32(d, 4);
    u32 end = u32(d.size());
    for (int k = 0; k < 32; ++k)
        if (const u32 o = rd32(d, 4 * size_t(k)); o > at && o < end) end = o;
    const ByteSpan s = d.subspan(at, end - at);
    if (s.size() < 0x30 || !gt3r::has_magic(s, "ADLN")) return std::nullopt;
    AdLines out;
    const u32 n = rd32(s, 0x14), table = rd32(s, 0x18);
    if (n > 8 || u64(table) + 4 * u64(n) > s.size()) throw FormatError("drivers' file: the line table out of range");
    for (u32 li = 0; li < n; ++li) {
        const u32 o = rd32(s, table + 4 * li);
        if (!o) continue;
        if (u64(o) + 0x40 > s.size()) throw FormatError("drivers' file: a line out of range");
        const u32 count = rd32(s, o);
        if (u64(o) + 0x40 + 0x40 * u64(count) > s.size()) throw FormatError("drivers' file: a line's points out of range");
        out.present[li] = true;
        for (u32 k = 0; k < count; ++k) {
            std::array<u8, 0x40> r;
            std::memcpy(r.data(), s.data() + o + 0x40 + 0x40 * size_t(k), 0x40);
            out.lines[li].push_back(r);
        }
    }
    return out;
}

Bytes ad_with_lines(ByteSpan d, const AdLines& lines) {
    if (d.size() < 0x84 || rd32(d, 4) != 0x80) throw FormatError("drivers' file: no section table");
    // The line section.
    Bytes sec(0x50, 0);
    std::memcpy(sec.data(), "ADLN", 4);
    put32(sec.data() + 0x14, 8), put32(sec.data() + 0x18, 0x30);
    for (size_t li = 0; li < 8; ++li) {
        if (!lines.present[li] && lines.lines[li].empty()) continue;
        put32(sec.data() + 0x30 + 4 * li, u32(sec.size()));
        const size_t o = sec.size();
        sec.resize(o + 0x40 + 0x40 * lines.lines[li].size(), 0);
        put32(sec.data() + o, u32(lines.lines[li].size()));
        for (size_t k = 0; k < lines.lines[li].size(); ++k) std::memcpy(sec.data() + o + 0x40 + 0x40 * k, lines.lines[li][k].data(), 0x40);
    }
    put32(sec.data() + 0x0C, u32(sec.size()));
    // The file: the table, then the sections in their order, each from a multiple of 0x80.
    std::vector<std::pair<u32, int>> order;
    for (int k = 0; k < 32; ++k)
        if (const u32 o = rd32(d, 4 * size_t(k)); o) order.push_back({o, k});
    std::sort(order.begin(), order.end());
    Bytes out(0x80, 0);
    for (size_t i = 0; i < order.size(); ++i) {
        const auto [o, slot] = order[i];
        const u32 e = i + 1 < order.size() ? order[i + 1].first : u32(d.size());
        if (o > d.size() || e < o) throw FormatError("drivers' file: a section out of range");
        put32(out.data() + 4 * size_t(slot), u32(out.size()));
        if (slot == 1) {
            out.insert(out.end(), sec.begin(), sec.end());
            out.resize((out.size() + 0x7F) / 0x80 * 0x80, 0);
        } else
            out.insert(out.end(), d.begin() + o, d.begin() + e);
    }
    return out;
}

gt3r::GlbPlainLayer rnw4_layout_layer(ByteSpan rnw4, ByteSpan ad, const std::string& name) {
    const Runway road = Runway::parse(rnw4);
    gt3r::GlbPlainLayer l;
    l.name = name;
    l.materials = {{"wall", {0.85f, 0.25f, 0.1f}, ""}, {"checkpoint", {0.1f, 0.5f, 0.95f}, ""}, {"ai line", {0.1f, 0.9f, 0.2f}, ""}};

    // Walls: a loop of lines each.
    const std::vector<Runway::WallVertex>& w = road.wall_vertices;
    for (size_t i = 0, n_wall = 0; i < w.size(); ++n_wall) {
        size_t n = w[i].tag & 0xFFFF;
        if (n == 0 || i + n > w.size()) n = w.size() - i;
        gt3r::GlbPlainMesh m;
        m.name = "wall " + std::to_string(n_wall);
        gt3r::GlbPlainAttribute idx{"_GT3R_WALL_POINT", 1, {}}, fl{"_GT3R_WALL_FLAGS", 1, {}};
        gt3r::GlbPlainPrimitive p{2, {}, true};
        p.material = 0;
        for (size_t k = 0; k < n; ++k) {
            const Vec3& v = w[i + k].pos;
            m.positions.insert(m.positions.end(), {v.x, v.y, v.z});
            idx.values.push_back(float(i + k)), fl.values.push_back(float(w[i + k].tag >> 16));
            if (n > 2 || (n == 2 && k == 0)) p.indices.insert(p.indices.end(), {u32(k), u32(k + 1 < n ? k + 1 : 0)});
        }
        m.attributes = {std::move(idx), std::move(fl)};
        m.primitives.push_back(std::move(p));
        l.meshes.push_back(std::move(m));
        i += n;
    }

    // The places.
    for (size_t i = 0; i < road.grid.size(); ++i) l.empties.push_back(place_empty("grid " + std::to_string(i + 1), road.grid[i]));
    for (size_t i = 0; i < road.pit_stops.size(); ++i) l.empties.push_back(place_empty("pit " + std::to_string(i + 1), road.pit_stops[i]));
    if (const u32 n = rd16(rnw4, 0x54), at = rd32(rnw4, 0x9C); at >= 0xA0 && u64(at) + 0x20 * u64(n) <= rnw4.size())
        for (u32 s = 0; s < n; ++s) {
            const size_t rec = at + 0x20 * size_t(s);
            const std::pair<const char*, std::pair<size_t, size_t>> kinds[] = {{"grid", {0x0A, 0x18}}, {"staff", {0x0E, 0x10}}};
            for (const auto& [word, where] : kinds) {
                const u32 count = rd16(rnw4, rec + where.first), from = rd32(rnw4, rec + where.second);
                for (u32 k = 0; k < count && u64(from) + 0x10 * (u64(k) + 1) <= rnw4.size(); ++k) {
                    const size_t o = from + 0x10 * size_t(k);
                    const Runway::Place p{{rdf(rnw4, o), rdf(rnw4, o + 4), rdf(rnw4, o + 8)}, rdf(rnw4, o + 12)};
                    l.empties.push_back(place_empty("section " + std::to_string(s) + " " + word + " " + std::to_string(k + 1), p));
                }
            }
        }

    // Checkpoints: a line each, left to right.
    if (!road.checkpoints.empty()) {
        gt3r::GlbPlainMesh m;
        m.name = "checkpoints";
        gt3r::GlbPlainAttribute idx{"_GT3R_CHECKPOINT", 1, {}}, end{"_GT3R_END", 1, {}}, dist{"_GT3R_DISTANCE", 1, {}};
        gt3r::GlbPlainPrimitive p{1, {}, true};
        for (size_t k = 0; k < road.checkpoints.size(); ++k) {
            const Runway::Checkpoint& c = road.checkpoints[k];
            m.positions.insert(m.positions.end(), {c.left.x, c.left.y, c.left.z, c.right.x, c.right.y, c.right.z});
            for (int e = 0; e < 2; ++e) idx.values.push_back(float(k)), end.values.push_back(float(e)), dist.values.push_back(c.v);
            p.indices.insert(p.indices.end(), {u32(2 * k), u32(2 * k + 1)});
        }
        m.attributes = {std::move(idx), std::move(end), std::move(dist)};
        m.primitives.push_back(std::move(p));
        l.meshes.push_back(std::move(m));
    }

    // The drivers' lines.
    if (!ad.empty())
        if (const std::optional<AdLines> a = ad_lines(ad))
            for (size_t li = 0; li < 8; ++li) {
                const auto& line = a->lines[li];
                if (line.empty()) continue;
                gt3r::GlbPlainMesh m;
                m.name = "ai line " + std::to_string(li);
                gt3r::GlbPlainAttribute idx{"_GT3R_AI_POINT", 1, {}}, rad{"_GT3R_AI_RADIUS", 1, {}};
                gt3r::GlbPlainPrimitive p{2, {}, true};
                for (size_t k = 0; k < line.size(); ++k) {
                    const float x = -pt_f(line[k], 4), z = pt_f(line[k], 8);
                    m.positions.insert(m.positions.end(), {x, road_y(road, x, z), z});
                    idx.values.push_back(float(k)), rad.values.push_back(line[k][0] == 1 ? pt_f(line[k], 0x18) : 0.0f);
                    if (k + 1 < line.size()) p.indices.insert(p.indices.end(), {u32(k), u32(k + 1)});
                }
                m.attributes = {std::move(idx), std::move(rad)};
                if (p.indices.empty()) p.indices = {0, 0};
                m.primitives.push_back(std::move(p));
                l.meshes.push_back(std::move(m));
            }
    return l;
}

Rnw4LayoutFromGlb rnw4_layout_from_glb(ByteSpan glb, ByteSpan rnw4, ByteSpan ad, const Rnw4LayoutOptions& opt) {
    Rnw4LayoutFromGlb out;
    out.rnw4.assign(rnw4.begin(), rnw4.end());
    out.ad.assign(ad.begin(), ad.end());
    const std::vector<std::string> layers = gt3r::glb_layers(glb);
    if (std::find(layers.begin(), layers.end(), "layout") == layers.end()) return out;
    const gt3r::GlbPlainLayer layer = gt3r::glb_plain_layer(glb, "layout");
    gt3r::course::layout_require_lines(layer, rnw4_layout_layer(rnw4, ad));
    const Runway road = Runway::parse(rnw4);
    const bool fresh = opt.always_rebuilt;
    Rnw4Layout edit;

    // --- walls ---
    {
        std::vector<Runway::WallVertex> walls;
        std::vector<long> wall_was;
        for (const LayoutWall& lw : layout_walls(layer, fresh, [&](float x, float z) {
                 float y = 0;
                 return road.height_at(x, z, 1e9f, y);
             })) {
            const std::vector<u32> tags = wall_tags(lw.flags);
            for (size_t i = 0; i < lw.pos.size(); ++i) {
                Runway::WallVertex v{{lw.pos[i][0], lw.pos[i][1], lw.pos[i][2]}, tags[i]};
                // (a point where it was keeps its own bits: -0 kept)
                const long k = lw.number[i];
                long w = -1;
                if (k >= 0 && size_t(k) < road.wall_vertices.size()) {
                    const Vec3& o = road.wall_vertices[size_t(k)].pos;
                    if (o.x == v.pos.x && o.y == v.pos.y && o.z == v.pos.z) v.pos = o, w = k;
                }
                walls.push_back(v), wall_was.push_back(w);
            }
        }
        bool unchanged = walls.size() == road.wall_vertices.size();
        for (size_t i = 0; unchanged && i < walls.size(); ++i)
            unchanged = same(walls[i].pos, road.wall_vertices[i].pos) && walls[i].tag == road.wall_vertices[i].tag;
        if (!unchanged || fresh) edit.walls = std::move(walls), edit.wall_was = std::move(wall_was), out.walls = true;
    }

    // --- places ---
    {
        std::vector<Runway::Place> grid = places_of(layer, "grid", fresh), pits = places_of(layer, "pit", fresh);
        if (!same(grid, road.grid) || fresh) edit.grid = std::move(grid), out.grid = true;
        if (!same(pits, road.pit_stops) || fresh) edit.pit_stops = std::move(pits), out.pit_stops = true;
        if (const u32 n = rd16(rnw4, 0x54), at = rd32(rnw4, 0x9C); at >= 0xA0 && u64(at) + 0x20 * u64(n) <= rnw4.size()) {
            bool changed = false;
            for (u32 s = 0; s < n; ++s) {
                const size_t rec = at + 0x20 * size_t(s);
                Rnw4Layout::SectionPlaces sp;
                const std::pair<std::vector<Runway::Place>*, std::pair<size_t, size_t>> kinds[] = {{&sp.grid, {0x0A, 0x18}}, {&sp.staff, {0x0E, 0x10}}};
                const char* words[] = {"grid", "staff"};
                for (size_t kind = 0; kind < 2; ++kind) {
                    auto& [places, where] = kinds[kind];
                    *places = places_of(layer, "section " + std::to_string(s) + " " + words[kind], fresh);
                    const u32 count = rd16(rnw4, rec + where.first), from = rd32(rnw4, rec + where.second);
                    std::vector<Runway::Place> was;
                    for (u32 k = 0; k < count && u64(from) + 0x10 * (u64(k) + 1) <= rnw4.size(); ++k) {
                        const size_t o = from + 0x10 * size_t(k);
                        was.push_back({{rdf(rnw4, o), rdf(rnw4, o + 4), rdf(rnw4, o + 8)}, rdf(rnw4, o + 12)});
                    }
                    if (places->empty()) *places = was; // (none in the layer: as they are)
                    if (places->size() != was.size())
                        throw FormatError("layout: section " + std::to_string(s) + " has " + std::to_string(was.size()) + " " + words[kind] +
                                          " places and the layer " + std::to_string(places->size()) + " (a section's places can move, not be added or removed)");
                    changed = changed || !same(*places, was);
                }
                edit.sections.push_back(std::move(sp));
            }
            if (changed || fresh) out.sections = true;
            else edit.sections.clear();
        }
    }

    // --- checkpoints ---
    {
        const std::vector<Runway::Checkpoint>& was = road.checkpoints;
        if (!was.empty() && layout_checkpoint_lines(layer, fresh).empty())
            throw FormatError("layer \"layout\" has no checkpoint lines (the mesh \"checkpoints\"): a race measures its laps by them");
        // (the middle rounded once: the disc's are, on every checkpoint)
        auto mid3 = [](const Vec3& a, const Vec3& b) {
            return Vec3{float((double(a.x) + b.x) / 2), float((double(a.y) + b.y) / 2), float((double(a.z) + b.z) / 2)};
        };
        auto step = [](const Vec3& a, const Vec3& b) {
            return std::sqrt(double(b.x - a.x) * (b.x - a.x) + double(b.y - a.y) * (b.y - a.y) + double(b.z - a.z) * (b.z - a.z));
        };
        // (a lap: the length is the ring of the middles; otherwise a run whose length stays)
        double ring_sum = 0;
        for (size_t k = 0; k < was.size(); ++k) ring_sum += step(was[k].middle, was[(k + 1) % was.size()].middle);
        const bool ring = was.empty() || std::fabs(ring_sum - road.length) <= 0.01 * std::max(1.0, ring_sum);
        std::array<float, 2> from{0, 0}, heading{0, 1};
        const std::vector<Runway::Place>& g = edit.grid ? *edit.grid : road.grid;
        if (!g.empty()) from = {g[0].pos.x, g[0].pos.z}, heading = {std::sin(g[0].heading), std::cos(g[0].heading)};
        const std::vector<LayoutCheckpointLine> order = layout_checkpoint_order(layout_checkpoint_lines(layer, fresh), ring, from, heading);
        const size_t n = order.size();
        std::vector<Runway::Checkpoint> cps;
        std::vector<bool> kept(n);
        for (size_t k = 0; k < n; ++k) {
            LayoutCheckpointLine c = order[k];
            if (c.index >= 0 && size_t(c.index) < was.size() && c.ends_known) {
                const Runway::Checkpoint& o = was[size_t(c.index)];
                if (o.left.x == c.a[0] && o.left.y == c.a[1] && o.left.z == c.a[2] && o.right.x == c.b[0] && o.right.y == c.b[1] && o.right.z == c.b[2]) {
                    cps.push_back(o);
                    if (std::isfinite(c.distance) && c.distance != o.v) cps.back().v = c.distance;
                    kept[k] = true;
                    continue;
                }
            }
            if (!c.ends_known && n > 1) {
                // (left and right as a driver sees them: up x (right - left) points along the course)
                const auto mid = [](const LayoutCheckpointLine& l) { return std::array<float, 2>{(l.a[0] + l.b[0]) / 2, (l.a[2] + l.b[2]) / 2}; };
                const auto here = mid(c);
                std::array<float, 2> travel;
                if (k + 1 < n || ring) {
                    const auto there = mid(order[(k + 1) % n]);
                    travel = {there[0] - here[0], there[1] - here[1]};
                } else {
                    const auto before = mid(order[k - 1]);
                    travel = {here[0] - before[0], here[1] - before[1]};
                }
                const float vx = c.b[0] - c.a[0], vz = c.b[2] - c.a[2];
                if (vz * travel[0] - vx * travel[1] < 0) std::swap(c.a, c.b);
            }
            Runway::Checkpoint r;
            r.left = {c.a[0], c.a[1], c.a[2]}, r.right = {c.b[0], c.b[1], c.b[2]}, r.middle = mid3(r.left, r.right);
            r.v = std::isfinite(c.distance) ? c.distance : 0;
            cps.push_back(r);
        }
        bool unchanged = cps.size() == was.size();
        for (size_t k = 0; unchanged && k < cps.size(); ++k)
            unchanged = kept[k] && same(cps[k].left, was[k].left) && same(cps[k].middle, was[k].middle) && same(cps[k].right, was[k].right) &&
                        bits(cps[k].v) == bits(was[k].v);
        if (!unchanged || fresh) {
            // Distances: measured along the middles (3D) from the first checkpoint that is where it was with its distance
            // (else the first with a distance; else the first, at 0).
            size_t anchor = n;
            for (size_t k = 0; k < n && anchor == n; ++k)
                if (kept[k] && std::isfinite(order[k].distance)) anchor = k;
            for (size_t k = 0; k < n && anchor == n; ++k)
                if (std::isfinite(order[k].distance)) anchor = k;
            const double at = anchor < n ? order[anchor].distance : 0;
            anchor = anchor < n ? anchor : 0;
            std::vector<double> along(n, 0);
            for (size_t k = 1; k < n; ++k) along[k] = along[k - 1] + step(cps[k - 1].middle, cps[k].middle);
            const double total = n ? along[n - 1] + (ring && n > 1 ? step(cps[n - 1].middle, cps[0].middle) : 0) : 0;
            for (size_t k = 0; k < n; ++k) {
                double d = at + along[k] - along[anchor];
                if (ring && total > 0) d = std::fmod(std::fmod(d, total) + total, total);
                cps[k].v = float(d);
            }
            edit.length = ring ? float(total) : road.length;
            edit.checkpoints = std::move(cps);
            out.checkpoints = true;
        }
    }

    if (out.walls || out.grid || out.pit_stops || out.sections || out.checkpoints) {
        Rnw4BuildOptions o;
        o.layout = &edit;
        o.every_triangle_walls = fresh;
        out.rnw4 = rnw4_build(rnw4, rnw4_road_mesh(rnw4), nullptr, o);
    }

    // --- the drivers' lines ---
    std::array<const gt3r::GlbPlainMesh*, 8> mesh{};
    for (const gt3r::GlbPlainMesh* m : layout_meshes_named(layer, "ai line")) {
        const long n = layout_name_number(m->name, "ai line");
        if (n >= 0 && n < 8 && !mesh[size_t(n)]) mesh[size_t(n)] = m;
    }
    const bool any_mesh = std::any_of(mesh.begin(), mesh.end(), [](const gt3r::GlbPlainMesh* m) { return m != nullptr; });
    std::optional<AdLines> was;
    if (!ad.empty()) was = ad_lines(ad);
    if (!was) {
        if (any_mesh) throw FormatError(ad.empty() ? "layout: AI lines but no drivers' file to put them in"
                                                   : "layout: the drivers' file's lines are in the older layout, which cannot be edited");
        return out;
    }
    AdLines lines = *was;
    bool any = false;
    for (size_t li = 0; li < 8; ++li) {
        const auto& old = was->lines[li];
        std::vector<std::array<u8, 0x40>> line;
        if (const gt3r::GlbPlainMesh* m = mesh[li]) {
            LayoutAiLine p = layout_ai_line(*m, fresh);
            {
                // A new last point on the first (a loop drawn back to its start) adds no stretch: left out.
                LayoutAiLine q;
                for (size_t i = 0; i < p.pos.size(); ++i) {
                    const bool on_first = i + 1 == p.pos.size() && i > 0 && p.pos.front() == p.pos[i];
                    if (p.number[i] < 0 && on_first) continue;
                    q.pos.push_back(p.pos[i]), q.number.push_back(p.number[i]), q.radius.push_back(p.radius[i]);
                }
                p = std::move(q);
            }
            const size_t n = p.pos.size();
            std::vector<bool> moved(n), radius_given(n);
            for (size_t i = 0; i < n; ++i) {
                const long k = p.number[i];
                std::array<u8, 0x40> r{};
                const bool has = k >= 0 && size_t(k) < old.size();
                if (has) r = old[size_t(k)];
                else r[0x10] = r[0x11] = 0xFF; // (the segment: none)
                const float x = -p.pos[i][0], y = p.pos[i][2];
                bool mv = !has;
                if (!has || pt_f(r, 4) != x || pt_f(r, 8) != y) pt_put(r, 4, x), pt_put(r, 8, y), mv = true; // (== : a 3D program keeps no -0)
                const float rad = p.radius[i], had = r[0] == 1 ? pt_f(r, 0x18) : 0.0f;
                if (std::isfinite(rad) && (!has || rad != had)) {
                    pt_put(r, 0x18, rad), r[0] = rad != 0 ? 1 : 0;
                    radius_given[i] = mv = true;
                }
                line.push_back(r);
                moved[i] = mv;
            }
            // Headings (and the radius of an arc whose ends moved): the direction the line arrives at each point.
            bool closed = false;
            if (n >= 4) closed = std::hypot(double(pt_f(line.front(), 4)) - pt_f(line.back(), 4), double(pt_f(line.front(), 8)) - pt_f(line.back(), 8)) < 250.0;
            std::vector<bool> changed(n);
            for (size_t i = 0; i < n; ++i) changed[i] = moved[i] || (n > 1 && (i || closed) && moved[i ? i - 1 : n - 1]);
            // (in the file's frame: the heading h points (-sin h, cos h), and grows turning left)
            // (a point on the one before it: no direction, NaN)
            auto chord_heading = [&](size_t a, size_t b) {
                if (pt_f(line[b], 4) == pt_f(line[a], 4) && pt_f(line[b], 8) == pt_f(line[a], 8)) return std::nan("");
                return std::atan2(-(double(pt_f(line[b], 4)) - pt_f(line[a], 4)), double(pt_f(line[b], 8)) - pt_f(line[a], 8));
            };
            for (size_t pass = 0; pass < 2; ++pass)
                for (size_t i = 0; i < n; ++i) {
                    if (!changed[i] || n < 2) continue;
                    std::optional<float> near;
                    if (p.number[i] >= 0) near = pt_f(line[i], 0x24);
                    if (i == 0 && !closed) {
                        pt_put(line[i], 0x24, near_turn(chord_heading(0, 1), near));
                        continue;
                    }
                    const size_t pi = i ? i - 1 : n - 1;
                    const double c = chord_heading(pi, i);
                    const double len = std::hypot(double(pt_f(line[i], 4)) - pt_f(line[pi], 4), double(pt_f(line[i], 8)) - pt_f(line[pi], 8));
                    if (line[pi][0] == 1 && len > 0 && radius_given[pi]) {
                        // (an arc of the radius the file gives: its end turned from the chord by half the arc, the shorter one)
                        const double r = pt_f(line[pi], 0x18);
                        const double half = std::asin(std::min(1.0, len / (2 * std::fabs(r)))) * (r > 0 ? 1 : -1);
                        pt_put(line[i], 0x24, near_turn(c + half, near));
                        continue;
                    }
                    if (line[pi][0] == 1 && len > 0) {
                        // (the arc from the point before: its end tangent its start tangent mirrored about the chord)
                        const double h0 = pt_f(line[pi], 0x24), half = wrap(c - h0);
                        if (moved[pi] || moved[i]) {
                            if (std::fabs(std::sin(half)) < 1e-6) line[pi][0] = 0, pt_put(line[pi], 0x18, 0);
                            else pt_put(line[pi], 0x18, float(len / (2 * std::sin(half))));
                        }
                        if (line[pi][0] == 1) {
                            pt_put(line[i], 0x24, near_turn(c + half, near));
                            continue;
                        }
                    }
                    pt_put(line[i], 0x24, near_turn(c, near));
                }
            for (size_t i = 0; i < n; ++i) // (the file's NaN: 0xFFC00000)
                if (changed[i] && std::isnan(pt_f(line[i], 0x24))) line[i][0x24] = line[i][0x25] = 0, line[i][0x26] = 0xC0, line[i][0x27] = 0xFF;
        }
        bool unchanged = line.size() == old.size();
        for (size_t k = 0; unchanged && k < line.size(); ++k) unchanged = line[k] == old[k];
        if (!unchanged || (fresh && mesh[li])) {
            lines.lines[li] = std::move(line);
            lines.present[li] = lines.present[li] || !lines.lines[li].empty();
            out.ai_lines[li] = true;
            any = true;
        }
    }
    if (any) out.ad = ad_with_lines(ad, lines);
    return out;
}

} // namespace gt4r::course
