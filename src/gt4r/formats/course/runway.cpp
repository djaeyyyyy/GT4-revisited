#include "gt4r/formats/course/runway.h"

#include <algorithm>
#include <cmath>

namespace gt4r::course {

namespace {

float rdf(ByteSpan d, size_t o) { return gt3r::read_le<float>(d, o); }
Vec3 vec(ByteSpan d, size_t o) { return {rdf(d, o), rdf(d, o + 4), rdf(d, o + 8)}; }

} // namespace

Runway Runway::parse(ByteSpan d) {
    if (!is_runway(d)) throw FormatError("not an RNW4 road");
    Runway r;
    r.flags = rd32(d, 0x0C), r.version = rd32(d, 0x10);
    r.length = rdf(d, 0x14), r.start_v = rdf(d, 0x18), r.goal_v = rdf(d, 0x1C);
    r.min = vec(d, 0x20), r.max = vec(d, 0x2C);
    const u32 grids = rd16(d, 0x3A), checkpoints = rd16(d, 0x3C), lookups = rd16(d, 0x3E);
    const u32 vertices = rd16(d, 0x46), triangles = rd16(d, 0x48), clusters = rd16(d, 0x4A);
    r.tree_depth = rd16(d, 0x4C);
    const u32 wall_vertices = rd16(d, 0x4E), pit_stops = rd16(d, 0x52);
    const u32 grid_at = rd32(d, 0x5C), checkpoint_at = rd32(d, 0x60), lookup_at = rd32(d, 0x64);
    const u32 vertex_at = rd32(d, 0x74), triangle_at = rd32(d, 0x78), cluster_at = rd32(d, 0x7C), tree_at = rd32(d, 0x80);
    const u32 wall_at = rd32(d, 0x84), wall_indices = rd32(d, 0x88), wall_index_at = rd32(d, 0x8C), pit_at = rd32(d, 0x90);
    auto need = [&](u32 off, u64 bytes) {
        if (off > d.size() || d.size() - off < bytes) throw FormatError("RNW4: table out of range");
    };
    need(grid_at, u64(grids) * 0x10), need(checkpoint_at, u64(checkpoints) * 0x28), need(lookup_at, u64(lookups) * 2);
    need(vertex_at, u64(vertices) * 0x10), need(triangle_at, u64(triangles) * 0x0C), need(cluster_at, u64(clusters) * 0x10);
    need(wall_at, u64(wall_vertices) * 0x10), need(wall_index_at, u64(wall_indices) * 2), need(pit_at, u64(pit_stops) * 0x10);
    if (const u32 lamps = rd16(d, 0x40), lists = rd16(d, 0x42), lamp_at = rd32(d, 0x68), list_at = rd32(d, 0x6C); lamps) {
        need(lamp_at, u64(lamps) * 0x20);
        for (u32 i = 0; i < lamps; ++i) {
            const size_t o = lamp_at + 0x20 * size_t(i);
            r.lamps.push_back({int(rd32(d, o)), vec(d, o + 4), vec(d, o + 0x10), rdf(d, o + 0x1C) != 0});
        }
        r.lamps_per_list = std::min<u32>(rd16(d, 0x50), 9);
        need(list_at, u64(lists) * 2);
        for (u32 i = 0; i < lists; ++i) r.lamp_lists.push_back(s16(rd16(d, list_at + 2 * size_t(i))));
    }
    for (u32 i = 0; i < grids; ++i) r.grid.push_back({vec(d, grid_at + 0x10 * size_t(i)), rdf(d, grid_at + 0x10 * size_t(i) + 12)});
    for (u32 i = 0; i < pit_stops; ++i) r.pit_stops.push_back({vec(d, pit_at + 0x10 * size_t(i)), rdf(d, pit_at + 0x10 * size_t(i) + 12)});
    for (u32 i = 0; i < checkpoints; ++i) {
        const size_t o = checkpoint_at + 0x28 * size_t(i);
        r.checkpoints.push_back({vec(d, o), vec(d, o + 12), vec(d, o + 24), rdf(d, o + 36)});
    }
    for (u32 i = 0; i < lookups; ++i) r.checkpoint_lookup.push_back(u16(rd16(d, lookup_at + 2 * size_t(i))));
    for (u32 i = 0; i < vertices; ++i) {
        const size_t o = vertex_at + 0x10 * size_t(i);
        const Vec3 v = vec(d, o);
        if (!std::isfinite(v.x) || !std::isfinite(v.y) || !std::isfinite(v.z)) throw FormatError("RNW4: invalid vertex");
        r.vertices.push_back({v, s16(rd16(d, o + 12)), d[o + 14], d[o + 15]});
    }
    for (u32 i = 0; i < triangles; ++i) {
        const size_t o = triangle_at + 0x0C * size_t(i);
        Triangle t;
        for (size_t k = 0; k < 3; ++k) {
            t.v[k] = u16(rd16(d, o + 2 * k));
            if (t.v[k] >= vertices) throw FormatError("RNW4: triangle vertex out of range");
        }
        t.bits = d[o + 6], t.kind = d[o + 7], t.flags = rd32(d, o + 8);
        r.triangles.push_back(t);
    }
    size_t references = 0;
    for (u32 i = 0; i < clusters; ++i) {
        const size_t o = cluster_at + 0x10 * size_t(i);
        Cluster c;
        const u32 n = rd16(d, o), at = rd32(d, o + 8);
        c.checkpoint_count = u16(rd16(d, o + 2)), c.checkpoint_first = u16(rd16(d, o + 4));
        need(at, u64(n) * 2);
        references += n;
        if (references > d.size()) throw FormatError("RNW4: too many cluster references");
        for (u32 k = 0; k < n; ++k) {
            const u16 t = u16(rd16(d, at + 2 * size_t(k)));
            if (t >= triangles) throw FormatError("RNW4: cluster triangle out of range");
            c.triangles.push_back(t);
        }
        r.clusters.push_back(std::move(c));
    }
    if (r.tree_depth > 16) throw FormatError("RNW4: tree too deep");
    if (clusters && tree_at) {
        const size_t nodes = (size_t(1) << r.tree_depth) - 1;
        need(tree_at, nodes);
        r.tree.assign(d.begin() + tree_at, d.begin() + tree_at + ptrdiff_t(nodes));
    }
    for (u32 i = 0; i < wall_vertices; ++i) {
        const size_t o = wall_at + 0x10 * size_t(i);
        r.wall_vertices.push_back({vec(d, o), rd32(d, o + 12)});
    }
    for (u32 i = 0; i < wall_indices; ++i) r.wall_indices.push_back(s16(rd16(d, wall_index_at + 2 * size_t(i))));
    r.index_triangles();
    r.index_walls();
    return r;
}

void Runway::index_triangles() {
    cells = {};
    if (triangles.empty() || triangles.size() > 0xFFFF) return;
    float lo[2] = {1e30f, 1e30f}, hi[2] = {-1e30f, -1e30f};
    for (const Triangle& t : triangles)
        for (u16 v : t.v) {
            const Vec3& p = vertices[v].pos;
            lo[0] = std::min(lo[0], p.x), lo[1] = std::min(lo[1], p.z), hi[0] = std::max(hi[0], p.x), hi[1] = std::max(hi[1], p.z);
        }
    Cells c;
    c.x = lo[0] - 1, c.z = lo[1] - 1;
    c.size = std::max({8.0f, (hi[0] - lo[0] + 2) / 256, (hi[1] - lo[1] + 2) / 256});
    if (!std::isfinite(c.size)) return;
    c.nx = int((hi[0] - c.x + 1) / c.size) + 1, c.nz = int((hi[1] - c.z + 1) / c.size) + 1;
    // A triangle's cells: its box with room for height_at's tolerance (a point a little outside counts as on it).
    const auto each = [&](auto&& put) {
        for (size_t i = 0; i < triangles.size(); ++i) {
            const Vec3 &p = vertices[triangles[i].v[0]].pos, &q = vertices[triangles[i].v[1]].pos, &r = vertices[triangles[i].v[2]].pos;
            const float x0 = std::min({p.x, q.x, r.x}), x1 = std::max({p.x, q.x, r.x}), z0 = std::min({p.z, q.z, r.z}), z1 = std::max({p.z, q.z, r.z});
            const float extent = std::max(x1 - x0, z1 - z0), room = 0.01f + 1e-3f * extent;
            if (std::fabs((q.z - r.z) * (p.x - r.x) + (r.x - q.x) * (p.z - r.z)) < 1e-3f * std::max(extent, 1.0f)) {
                put(i, -1, -1, -1, -1);
                continue;
            }
            const auto at = [&](float v, float from, int n) { return std::clamp(int((v - from) / c.size), 0, n - 1); };
            put(i, at(x0 - room, c.x, c.nx), at(x1 + room, c.x, c.nx), at(z0 - room, c.z, c.nz), at(z1 + room, c.z, c.nz));
        }
    };
    c.start.assign(size_t(c.nx) * size_t(c.nz) + 1, 0);
    size_t entries = 0;
    each([&](size_t i, int x0, int x1, int z0, int z1) {
        if (x0 < 0) return c.thin.push_back(u16(i));
        entries += size_t(x1 - x0 + 1) * size_t(z1 - z0 + 1);
        if (entries > 16u << 20) throw FormatError("RNW4: too many grid entries");
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) ++c.start[size_t(z) * size_t(c.nx) + size_t(x) + 1];
    });
    for (size_t k = 1; k < c.start.size(); ++k) c.start[k] += c.start[k - 1];
    c.list.resize(c.start.back());
    std::vector<u32> fill(c.start.begin(), c.start.end() - 1);
    each([&](size_t i, int x0, int x1, int z0, int z1) {
        if (x0 < 0) return;
        for (int z = z0; z <= z1; ++z)
            for (int x = x0; x <= x1; ++x) c.list[fill[size_t(z) * size_t(c.nx) + size_t(x)]++] = u16(i);
    });
    c.triangles = triangles.size();
    cells = std::move(c);
}

int Runway::WallGrid::cell(float v, float origin, int count) const {
    const float at = (v - origin) / size;
    if (!(at > 0)) return 0;
    return at >= float(count) ? count - 1 : int(at);
}

void Runway::index_walls() {
    wall_grid = {};
    if (wall_vertices.empty()) return;
    WallGrid g;
    g.segments = wall_segments();
    if (g.segments.empty()) return;
    float x = wall_vertices.front().pos.x, z = wall_vertices.front().pos.z, xmax = x, zmax = z;
    for (const WallVertex& w : wall_vertices) {
        if (!std::isfinite(w.pos.x) || !std::isfinite(w.pos.z)) return;
        x = std::min(x, w.pos.x), z = std::min(z, w.pos.z);
        xmax = std::max(xmax, w.pos.x), zmax = std::max(zmax, w.pos.z);
    }
    g.x = x, g.z = z;
    g.size = std::max({16.0f, (xmax - x) / 256, (zmax - z) / 256});
    if (!std::isfinite(g.size)) return;
    g.nx = int((xmax - x) / g.size) + 1;
    g.nz = int((zmax - z) / g.size) + 1;
    // Index exactly the closed boxes the original wall loop tests. An oversized grid
    // just takes the original path, so a valid course never needs this optimization.
    const auto each = [&](auto&& put) {
        size_t entries = 0;
        for (size_t i = 0; i < g.segments.size(); ++i) {
            const auto [ia, ib] = g.segments[i];
            const Vec3 &a = wall_vertices[ia].pos, &b = wall_vertices[ib].pos;
            const int x0 = g.cell(std::min(a.x, b.x), x, g.nx), x1 = g.cell(std::max(a.x, b.x), x, g.nx);
            const int z0 = g.cell(std::min(a.z, b.z), z, g.nz), z1 = g.cell(std::max(a.z, b.z), z, g.nz);
            entries += size_t(x1 - x0 + 1) * size_t(z1 - z0 + 1);
            if (entries > 16u << 20) return false;
            for (int cz = z0; cz <= z1; ++cz)
                for (int cx = x0; cx <= x1; ++cx) put(size_t(cz * g.nx + cx), u32(i));
        }
        return true;
    };
    g.start.assign(size_t(g.nx * g.nz) + 1, 0);
    if (!each([&](size_t cell, u32) { ++g.start[cell + 1]; })) return;
    for (size_t i = 1; i < g.start.size(); ++i) g.start[i] += g.start[i - 1];
    g.list.resize(g.start.back());
    auto fill = g.start;
    each([&](size_t cell, u32 i) { g.list[fill[cell]++] = i; });
    g.wall_vertices = wall_vertices.size();
    wall_grid = std::move(g);
}

std::span<const u32> Runway::WallGrid::candidates(float x0, float z0, float x1, float z1, std::vector<u32>& scratch) const {
    if (start.empty() || x0 > x1 || z0 > z1) return {};
    const int ax = cell(x0, x, nx), bx = cell(x1, x, nx), az = cell(z0, z, nz), bz = cell(z1, z, nz);
    if (ax == bx && az == bz) {
        const size_t i = size_t(az * nx + ax);
        return std::span<const u32>(list).subspan(start[i], start[i + 1] - start[i]);
    }
    scratch.clear();
    for (int cz = az; cz <= bz; ++cz) {
        const size_t row = size_t(cz * nx);
        scratch.insert(scratch.end(), list.begin() + start[row + ax], list.begin() + start[row + bx + 1]);
    }
    // A body responds to the first wall it meets, even when several are in reach.
    std::sort(scratch.begin(), scratch.end());
    scratch.erase(std::unique(scratch.begin(), scratch.end()), scratch.end());
    return scratch;
}

int Runway::cluster_at(float x, float z, std::optional<float> y) const {
    if (tree.empty() || clusters.empty()) return -1;
    float lo[3] = {min.x, min.y, min.z}, hi[3] = {max.x, max.y, max.z};
    const float p[3] = {x, y.value_or(0), z};
    size_t node = 0, leaf = 0;
    // A subtree of depth d holds 2^d - 1 nodes: the left child is the next byte, the right one
    // comes after the left subtree.
    for (u32 depth = tree_depth; depth > 0; --depth) {
        const u8 b = tree[node];
        const u32 axis = b >> 6;
        if (axis == 1 && !y) return -1;
        const size_t below = (size_t(1) << (depth - 1)) - 1; // nodes of each child's subtree
        bool right = false;
        if (axis < 3) {
            const float split = lo[axis] + (hi[axis] - lo[axis]) * (float(b & 63) + 0.5f) / 64.0f;
            right = p[axis] >= split;
            (right ? lo[axis] : hi[axis]) = split;
        }
        leaf = leaf * 2 + (right ? 1 : 0);
        node += 1 + (right ? below : 0);
    }
    return leaf < clusters.size() ? int(leaf) : -1;
}

bool Runway::light_at(float x, float z, float y_max, float& sun, float& sky) const {
    sun = sky = 1;
    float y = 0;
    int tri = -1;
    if (gtrw || !height_at(x, z, y_max, y, &tri) || tri < 0) return false;
    const Triangle& t = triangles[size_t(tri)];
    const Vertex *va = &vertices[t.v[0]], *vb = &vertices[t.v[1]], *vc = &vertices[t.v[2]];
    const Vec3 &a = va->pos, &b = vb->pos, &c = vc->pos;
    const float det = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
    if (std::fabs(det) < 1e-9f) return false;
    const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / det, v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / det, w = 1 - u - v;
    sun = std::clamp((u * float(va->b) + v * float(vb->b) + w * float(vc->b)) / 255.0f, 0.0f, 1.0f);
    sky = std::clamp((u * float(va->c & 0x7F) + v * float(vb->c & 0x7F) + w * float(vc->c & 0x7F)) / 127.0f, 0.0f, 1.0f);
    return true;
}

bool Runway::height_at(float x, float z, float y_max, float& y, int* triangle) const {
    bool found = false;
    auto test = [&](int ti) {
        const Triangle& t = triangles[size_t(ti)];
        const Vec3& a = vertices[t.v[0]].pos;
        const Vec3& b = vertices[t.v[1]].pos;
        const Vec3& c = vertices[t.v[2]].pos;
        const float det = (b.z - c.z) * (a.x - c.x) + (c.x - b.x) * (a.z - c.z);
        if (std::fabs(det) < 1e-9f) return;
        const float u = ((b.z - c.z) * (x - c.x) + (c.x - b.x) * (z - c.z)) / det;
        const float v = ((c.z - a.z) * (x - c.x) + (a.x - c.x) * (z - c.z)) / det;
        const float w = 1 - u - v;
        const float e = -1e-4f;
        if (u < e || v < e || w < e) return;
        const float h = u * a.y + v * b.y + w * c.y;
        if (h > y_max || (found && h <= y)) return;
        found = true, y = h;
        if (triangle) *triangle = ti;
    };
    // A vertical search can cross a split on Y. In that case the ground cell below covers
    // every level, so a tunnel can't hide the sunlit road above it.
    const int c = cluster_at(x, z);
    if (c >= 0)
        for (u16 t : clusters[size_t(c)].triangles) test(int(t));
    if (found) return true;
    // A point on a cell's edge or off the road, or a road without a tree.
    if (cells.triangles != triangles.size() || cells.start.empty()) {
        for (size_t t = 0; t < triangles.size(); ++t) test(int(t));
        return found;
    }
    const float cx = (x - cells.x) / cells.size, cz = (z - cells.z) / cells.size;
    const u16 *a = nullptr, *a_end = nullptr, *b = cells.thin.data(), *b_end = b + cells.thin.size();
    if (cx >= 0 && cz >= 0 && cx < float(cells.nx) && cz < float(cells.nz)) {
        const size_t k = size_t(cz) * size_t(cells.nx) + size_t(cx);
        a = cells.list.data() + cells.start[k], a_end = cells.list.data() + cells.start[k + 1];
    }
    while (a != a_end || b != b_end) test(int(b == b_end || (a != a_end && *a < *b) ? *a++ : *b++)); // (in their order)
    return found;
}

std::vector<std::pair<u32, u32>> Runway::wall_segments() const {
    std::vector<std::pair<u32, u32>> out;
    const u32 n = u32(wall_vertices.size());
    for (u32 i = 0; i < n; ++i) {
        const s32 link = s16(wall_vertices[i].tag & 0xFFFF);
        if (link < 0) { // the chain's last vertex: back to its first
            const s64 first = s64(i) + link + 1;
            if (first >= 0 && first < i) out.emplace_back(i, u32(first));
        } else if (i + 1 < n) {
            out.emplace_back(i, i + 1);
        }
    }
    return out;
}

gt3r::scene::Mesh make_road_mesh(const Runway& r) {
    gt3r::scene::Mesh mesh;
    mesh.name = "road";
    // A colour per kind of triangle, spread over the hues so neighbours differ.
    auto color = [](u32 kind) {
        static const u32 kPalette[] = {0xFF808080u, 0xFF40B040u, 0xFF30A0E0u, 0xFF4060C0u, 0xFFC0A040u, 0xFF3030C0u,
                                       0xFFC060C0u, 0xFF60C0C0u, 0xFF2080F0u, 0xFFA0A0A0u, 0xFF207020u, 0xFF8040A0u};
        return kPalette[kind % (sizeof kPalette / sizeof kPalette[0])];
    };
    for (const Runway::Triangle& t : r.triangles) {
        const u32 base = u32(mesh.vertices.size());
        for (u16 i : t.v) {
            gt3r::scene::Vertex v;
            const Vec3& p = r.vertices[i].pos;
            v.pos[0] = p.x, v.pos[1] = p.y + 0.05f, v.pos[2] = p.z;
            v.normal[1] = 1;
            v.color = color(t.kind);
            mesh.vertices.push_back(v);
        }
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2});
    }
    mesh.primitives.push_back({0, u32(mesh.indices.size()), -1, gt3r::scene::kUnlit | gt3r::scene::kDoubleSided});
    return mesh;
}

gt3r::scene::Mesh make_wall_mesh(const Runway& r, float height) {
    gt3r::scene::Mesh mesh;
    mesh.name = "walls";
    auto quad = [&](const Vec3& a, const Vec3& b, float h, u32 color) {
        const u32 base = u32(mesh.vertices.size());
        for (int k = 0; k < 4; ++k) {
            const Vec3& p = (k & 1) ? b : a;
            gt3r::scene::Vertex v;
            v.pos[0] = p.x, v.pos[1] = p.y + ((k & 2) ? h : 0.0f), v.pos[2] = p.z;
            v.normal[1] = 1;
            v.color = color;
            mesh.vertices.push_back(v);
        }
        mesh.indices.insert(mesh.indices.end(), {base, base + 1, base + 2, base + 1, base + 3, base + 2});
    };
    for (const auto& [from, to] : r.wall_segments())
        quad(r.wall_vertices[from].pos, r.wall_vertices[to].pos, height, 0xFF4040E0u);
    for (const Runway::Place& g : r.grid) { // a marker along the heading
        const Vec3 tip{g.pos.x + std::sin(g.heading) * 4.0f, g.pos.y, g.pos.z + std::cos(g.heading) * 4.0f};
        quad(g.pos, tip, 1.5f, 0xFF40E0E0u);
    }
    mesh.primitives.push_back({0, u32(mesh.indices.size()), -1, gt3r::scene::kUnlit | gt3r::scene::kDoubleSided});
    return mesh;
}

} // namespace gt4r::course
