#include "gt4r/formats/model/mdls_skin.h"

#include "gt4r/formats/model/mdls.h"

#include "base/ee_float.h"

#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

namespace gt4r::mdls {

namespace {

float f32_at(ByteSpan d, size_t o) {
    float f;
    std::memcpy(&f, d.data() + o, 4);
    return f;
}

std::string text_at(ByteSpan d, size_t o) {
    std::string s;
    while (o < d.size() && d[o]) s += char(d[o++]);
    return s;
}

void need(ByteSpan d, size_t at, size_t n) {
    if (at > d.size() || d.size() - at < n) throw FormatError("MDLS skin: data out of range");
}

// A packed block stored as VIF unpacks (docs/formats/model.md "The unpacks' block"): f32 scale, u8 vertices, u8 the normals'
// place, u8 vertices, u8 0xFD; +0x10 a DMA tag with the quadwords after +0x20; from +0x18 VIF codes: for each batch of up to 32
// vertices, s16 position[3], s8 normal[3], 5-bit weights (of 16) and u8 bone[3], four rows of the palette each, 0xFF none.
SkinBlock read_unpacked_block(ByteSpan d, size_t at) {
    need(d, at, 0x20);
    SkinBlock b;
    const float scale = f32_at(d, at);
    const u32 n = d[at + 4];
    b.dest = d[at + 5];
    const size_t end = at + 0x20 + size_t(rd16(d, at + 0x10)) * 16;
    need(d, at, end - at);
    b.vertices.resize(n);
    size_t base = 0, placed = 0;
    for (size_t p = at + 0x18; p + 4 <= end;) {
        const u32 code = rd32(d, p), cmd = code >> 24 & 0x7F, num = code >> 16 & 0xFF;
        p += 4;
        if (cmd < 0x60) { // (STCYCL, NOP)
            if (cmd > 1) throw FormatError("MDLS skin: an unknown VIF code");
            continue;
        }
        const bool positions = cmd == 0x69, bytes = cmd == 0x6A, weights = cmd == 0x6F;
        if (!positions && !bytes && !weights) throw FormatError("MDLS skin: an unknown unpack");
        if (positions) base = placed, placed += num;
        if (!num || base + num > n || placed != base + num) throw FormatError("MDLS skin: batch past the vertex count");
        const size_t each = positions ? 6 : bytes ? 3 : 2;
        need(d, p, each * num);
        for (u32 i = 0; i < num; ++i) {
            SkinVertex& v = b.vertices[base + i];
            const size_t o = p + each * i;
            if (positions) {
                v.packed = true, v.scale = scale, v.weight_unit = 0x3C000000u; // (a weight of 16 unpacks to 128)
                for (int k = 0; k < 3; ++k) v.ipos[k] = s16(rd16(d, o + 2 * size_t(k))), v.pos[k] = float(v.ipos[k]) * scale;
            } else if (weights) {
                for (int k = 0; k < 3; ++k) {
                    v.iweight[k] = s32(rd16(d, o) >> (5 * k) & 0x1F) << 3;
                    v.weights[size_t(k)] = float(v.iweight[k]) / 128.0f;
                }
            } else if (code & 0x4000) { // (unsigned: the bones)
                for (int k = 0; k < 3; ++k) v.bones[size_t(k)] = d[o + size_t(k)] == 0xFF ? u8(0) : u8(d[o + size_t(k)] / 4);
            } else {
                for (int k = 0; k < 3; ++k) v.inormal[k] = std::int8_t(d[o + size_t(k)]), v.normal[k] = float(v.inormal[k]) / 127.0f;
            }
        }
        p += (each * num + 3) & ~size_t(3);
    }
    if (placed != n) throw FormatError("MDLS skin: fewer vertices than counted");
    b.end = end;
    return b;
}

// A vertex no bone moves: by its mesh's transform `own`, its normal made unit length again.
void place_fixed(const gt3r::render::Mat4& own, gt3r::scene::Vertex& v) {
    float p[3], n[3];
    for (int r = 0; r < 3; ++r) {
        p[r] = own.at(r, 0) * v.pos[0] + own.at(r, 1) * v.pos[1] + own.at(r, 2) * v.pos[2] + own.at(r, 3);
        n[r] = own.at(r, 0) * v.normal[0] + own.at(r, 1) * v.normal[1] + own.at(r, 2) * v.normal[2];
    }
    const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
    for (int r = 0; r < 3; ++r) v.pos[r] = p[r], v.normal[r] = len > 1e-6f ? n[r] / len : v.normal[r];
}

} // namespace

std::vector<Bone> read_bones(ByteSpan d) {
    const Header h = read_header(d);
    std::vector<Bone> out;
    if (!h.bones) return out;
    const u32 table = rd32(d, 0x48);
    need(d, table, 0x50 * size_t(h.bones));
    for (u32 i = 0; i < h.bones; ++i) {
        const size_t o = table + 0x50 * size_t(i);
        Bone b;
        for (int k = 0; k < 16; ++k) b.inverse_bind.m[size_t(k)] = f32_at(d, o + 4 * size_t(k));
        b.index = rd32(d, o + 0x40);
        const u32 name = rd32(d, o + 0x44);
        if (name < d.size()) b.name = text_at(d, name);
        out.push_back(std::move(b));
    }
    return out;
}

std::vector<Symbol> read_symbols(ByteSpan d) {
    std::vector<Symbol> out;
    if (d.size() < 0x80) return out;
    const u32 count = rd16(d, 0x2A), table = rd32(d, 0x58);
    if (!count || !table) return out;
    need(d, table, 8 * size_t(count));
    for (u32 i = 0; i < count; ++i) {
        const u32 name = rd32(d, table + 8 * size_t(i));
        out.push_back({name < d.size() ? text_at(d, name) : std::string(), rd32(d, table + 8 * size_t(i) + 4)});
    }
    return out;
}

SkinBlock read_skin_block(ByteSpan d, size_t at, bool packed) {
    SkinBlock b;
    if (packed) {
        // f32 scale, u8 vertices, u8 the normals' place; groups: u8 count (| 0x80: another
        // follows), u8 4, u8 bone[4], then per vertex s16 position[3] x scale, (s8 normal[3] / 127
        // when they have a place), s8 weight[4] / 127.
        need(d, at, 8);
        if (d[at + 7] != 4) return read_unpacked_block(d, at); // (a group's second byte is always 4)
        const float scale = f32_at(d, at);
        const u32 n = d[at + 4];
        b.dest = d[at + 5];
        const size_t stride = b.dest ? 13 : 10;
        size_t p = at + 6;
        for (bool more = true; more && b.vertices.size() < n;) {
            need(d, p, 6);
            const u32 count = d[p] & 0x7F;
            more = (d[p] & 0x80) != 0;
            std::array<u8, 4> bones{d[p + 2], d[p + 3], d[p + 4], d[p + 5]};
            p += 6;
            if (count > n - b.vertices.size()) throw FormatError("MDLS skin: group past the vertex count");
            need(d, p, stride * count);
            for (u32 i = 0; i < count; ++i, p += stride) {
                SkinVertex v;
                v.bones = bones;
                v.packed = true;
                v.scale = scale;
                for (int k = 0; k < 3; ++k) {
                    v.ipos[k] = s16(rd16(d, p + 2 * size_t(k)));
                    v.pos[k] = float(v.ipos[k]) * scale;
                }
                size_t w = p + 6;
                if (b.dest) {
                    for (int k = 0; k < 3; ++k) {
                        v.inormal[k] = std::int8_t(d[p + 6 + size_t(k)]);
                        v.normal[k] = float(v.inormal[k]) / 127.0f;
                    }
                    w = p + 9;
                }
                for (int k = 0; k < 4; ++k) {
                    v.iweight[k] = std::int8_t(d[w + size_t(k)]);
                    v.weights[size_t(k)] = float(v.iweight[k]) / 127.0f;
                }
                b.vertices.push_back(v);
            }
        }
        if (b.vertices.size() != n) throw FormatError("MDLS skin: fewer vertices than counted");
        b.end = p;
        return b;
    }
    // The float layout: u16 vertices, u16 the normals' place; groups: u16 count (| 0x8000:
    // another follows), u16 4, u8 bone[4], then per vertex f32 position[3], normal[3], weight[4].
    need(d, at, 4);
    const u32 n = rd16(d, at);
    b.dest = rd16(d, at + 2);
    size_t p = at + 4;
    for (bool more = true; more && b.vertices.size() < n;) {
        need(d, p, 8);
        const u32 count = rd16(d, p) & 0x7FFF;
        more = (rd16(d, p) & 0x8000) != 0;
        std::array<u8, 4> bones{d[p + 4], d[p + 5], d[p + 6], d[p + 7]};
        p += 8;
        if (count > n - b.vertices.size()) throw FormatError("MDLS skin: group past the vertex count");
        need(d, p, 40 * size_t(count));
        for (u32 i = 0; i < count; ++i, p += 40) {
            SkinVertex v;
            v.bones = bones;
            for (int k = 0; k < 3; ++k) v.pos[k] = f32_at(d, p + 4 * size_t(k)), v.normal[k] = f32_at(d, p + 12 + 4 * size_t(k));
            for (int k = 0; k < 4; ++k) v.weights[size_t(k)] = f32_at(d, p + 24 + 4 * size_t(k));
            b.vertices.push_back(v);
        }
    }
    if (b.vertices.size() != n) throw FormatError("MDLS skin: fewer vertices than counted");
    b.end = p;
    return b;
}

bool SkinTable::Key::operator==(const Key& o) const { return std::memcmp(w, o.w, sizeof w) == 0; }

size_t SkinTable::Hash::operator()(const Key& k) const {
    size_t h = 1469598103934665603ull;
    for (u32 x : k.w) h = (h ^ x) * 1099511628211ull;
    return h;
}

SkinTable SkinTable::of(ByteSpan d) {
    SkinTable t;
    const Header h = read_header(d);
    for (u32 s = 0; s < h.shapes; ++s) {
        const u32 so = rd32(d, h.shape_table + 4 * size_t(s));
        need(d, so, 0x10);
        const u32 flags = rd16(d, so + 8);
        if (!(flags & kShapeSkinned)) continue;
        const u32 count = rd16(d, so + 10);
        need(d, so + 0x10, 8 * size_t(count));
        for (u32 k = 0; k < count; ++k) {
            const size_t e = so + 0x10 + 8 * size_t(k);
            const size_t at = so + rd32(d, e) + size_t(rd16(d, e + 4)) * 16;
            for (const SkinVertex& v : read_skin_block(d, at, (flags & kShapeSkinPacked) != 0).vertices) {
                Key key{};
                std::memcpy(&key.w[0], v.pos, 12);
                std::memcpy(&key.w[3], v.normal, 12);
                t.map_.emplace(key, v);
            }
        }
    }
    return t;
}

const SkinVertex* SkinTable::find(const float pos[3], const float normal[3]) const {
    Key key{};
    std::memcpy(&key.w[0], pos, 12);
    std::memcpy(&key.w[3], normal, 12);
    const auto it = map_.find(key);
    return it == map_.end() ? nullptr : &it->second;
}

void blend(const SkinVertex& v, const Palette& palette, float pos[3], float normal[3]) {
    using gt3r::ee::F;
    static const gt3r::render::Mat4 kIdentity = gt3r::render::Mat4::identity();
    const gt3r::render::Mat4* m[4];
    for (int k = 0; k < 4; ++k) m[k] = v.bones[size_t(k)] < palette.size() ? &palette[v.bones[size_t(k)]] : &kIdentity;
    // Row i of the program's (row-vector) matrix is column i here: lane r of row i = at(r, i).
    auto e = [&](int k, int r, int i) { return F(m[k]->at(r, i)); };
    F w[4], p[3], n[3];
    for (int k = 0; k < 4; ++k)
        w[k] = v.packed ? gt3r::ee::int_to_f(v.iweight[k]) * F::raw(v.weight_unit) : F(v.weights[size_t(k)]);
    const F scale = v.packed ? F(v.scale) : F::raw(0x3F800000u);
    for (int i = 0; i < 3; ++i) {
        p[i] = (v.packed ? gt3r::ee::int_to_f(v.ipos[i]) : F(v.pos[i])) * scale;
        n[i] = v.packed ? gt3r::ee::int_to_f(v.inormal[i]) : F(v.normal[i]);
    }
    F a[4][3], b[4][3];
    for (int k = 0; k < 4; ++k)
        for (int i = 0; i < 3; ++i) a[k][i] = n[i] * w[k], b[k][i] = p[i] * w[k];
    F N[3], P[3];
    for (int r = 0; r < 3; ++r) {
        F acc = e(0, r, 0) * a[0][0];
        F accp = e(0, r, 0) * b[0][0];
        for (int k = 0; k < 4; ++k) {
            for (int i = 0; i < 3; ++i) {
                if (k == 0 && i == 0) continue;
                acc = gt3r::ee::madd(acc, e(k, r, i), a[k][i]);
                accp = gt3r::ee::madd(accp, e(k, r, i), b[k][i]);
            }
            accp = gt3r::ee::madd(accp, e(k, r, 3), w[k]);
        }
        N[r] = acc, P[r] = accp;
    }
    const F l2 = (N[0] * N[0] + N[1] * N[1]) + N[2] * N[2];
    for (int r = 0; r < 3; ++r) pos[r] = P[r].host();
    if (l2.bits & 0x7F800000u) {
        const F q = gt3r::ee::rsqrt(F::raw(0x3F800000u), l2);
        for (int r = 0; r < 3; ++r) normal[r] = (N[r] * q).host();
    } else {
        for (int r = 0; r < 3; ++r) normal[r] = v.normal[r];
    }
}

size_t pose(const std::vector<gt3r::scene::Mesh>& bind, const SkinTable& table, const Palette& palette, std::vector<gt3r::scene::Mesh>& out) {
    using gt3r::render::Mat4;
    out = bind;
    size_t moved = 0;
    for (gt3r::scene::Mesh& m : out) {
        const Mat4 own = Mat4::from(m.transform);
        for (gt3r::scene::Vertex& v : m.vertices) {
            const SkinVertex* s = table.find(v.pos, v.normal);
            if (s) {
                blend(*s, palette, v.pos, v.normal);
                ++moved;
                continue;
            }
            place_fixed(own, v);
        }
        m.transform = Mat4::identity().m;
    }
    return moved;
}

BoundSkin::BoundSkin(const std::vector<gt3r::scene::Mesh>& bind, const SkinTable& table) {
    using gt3r::ee::F;
    using gt3r::render::Mat4;
    meshes_ = bind;
    size_t total_verts = 0;
    for (const gt3r::scene::Mesh& m : meshes_) total_verts += m.vertices.size();
    flat_vertices_.reserve(total_verts);
    mesh_ranges_.reserve(meshes_.size());
    for (size_t mi = 0; mi < meshes_.size(); ++mi) {
        gt3r::scene::Mesh& m = meshes_[mi];
        const u32 mesh_base = u32(flat_vertices_.size());
        const Mat4 own = Mat4::from(m.transform);
        for (size_t vi = 0; vi < m.vertices.size(); ++vi) {
            gt3r::scene::Vertex& v = m.vertices[vi];
            if (const SkinVertex* s = table.find(v.pos, v.normal)) {
                // blend()'s inputs, converted as it converts them. Pack active (non-zero weight)
                // bones at the front so 1-bone and 2-bone vertices skip zero-weight multiplies.
                Skinned k;
                u8 act = 0;
                for (int j = 0; j < 4; ++j) {
                    const float w = (s->packed ? gt3r::ee::int_to_f(s->iweight[j]) * F::raw(s->weight_unit) : F(s->weights[size_t(j)])).host();
                    if (w != 0.0f) {
                        k.bones[act] = s->bones[size_t(j)];
                        k.w[act] = w;
                        ++act;
                    }
                }
                k.active = act;
                const F scale = s->packed ? F(s->scale) : F::raw(0x3F800000u);
                for (int i = 0; i < 3; ++i) {
                    k.p[i] = ((s->packed ? gt3r::ee::int_to_f(s->ipos[i]) : F(s->pos[i])) * scale).host();
                    k.n[i] = (s->packed ? gt3r::ee::int_to_f(s->inormal[i]) : F(s->normal[i])).host();
                    k.bind_normal[i] = s->normal[i];
                }
                skinned_.push_back(k);
                where_.emplace_back(u32(mi), u32(vi));
                flat_index_.push_back(mesh_base + u32(vi));
                flat_vertices_.push_back(v);
                continue;
            }
            // pose()'s fixed vertex: by its mesh's transform, which no palette changes.
            place_fixed(own, v);
            flat_vertices_.push_back(v);
        }
        m.transform = Mat4::identity().m;
        mesh_ranges_.emplace_back(mesh_base, u32(m.vertices.size()));
    }
}

namespace {

inline void skin_vertex_fast(const std::array<u32, 4>& bones, const float w[4], const float p[3], const float n[3],
                             const float bind_normal[3], u8 active, const gt3r::render::Mat4* pal, size_t pal_size,
                             const gt3r::render::Mat4& ident, gt3r::scene::Vertex& v) {
    float P0 = 0.0f, P1 = 0.0f, P2 = 0.0f;
    float N0 = 0.0f, N1 = 0.0f, N2 = 0.0f;
    if (active == 1) {
        const float wb = w[0];
        const float* e = (bones[0] < pal_size ? pal[bones[0]].m : ident.m).data();
        const float px = p[0] * wb, py = p[1] * wb, pz = p[2] * wb;
        const float nx = n[0] * wb, ny = n[1] * wb, nz = n[2] * wb;
        P0 = e[0] * px + e[4] * py + e[8] * pz + e[12] * wb;
        P1 = e[1] * px + e[5] * py + e[9] * pz + e[13] * wb;
        P2 = e[2] * px + e[6] * py + e[10] * pz + e[14] * wb;
        N0 = e[0] * nx + e[4] * ny + e[8] * nz;
        N1 = e[1] * nx + e[5] * ny + e[9] * nz;
        N2 = e[2] * nx + e[6] * ny + e[10] * nz;
    } else {
        for (u8 b = 0; b < active; ++b) {
            const float wb = w[b];
            const float* e = (bones[b] < pal_size ? pal[bones[b]].m : ident.m).data();
            const float px = p[0] * wb, py = p[1] * wb, pz = p[2] * wb;
            const float nx = n[0] * wb, ny = n[1] * wb, nz = n[2] * wb;
            P0 += e[0] * px + e[4] * py + e[8] * pz + e[12] * wb;
            P1 += e[1] * px + e[5] * py + e[9] * pz + e[13] * wb;
            P2 += e[2] * px + e[6] * py + e[10] * pz + e[14] * wb;
            N0 += e[0] * nx + e[4] * ny + e[8] * nz;
            N1 += e[1] * nx + e[5] * ny + e[9] * nz;
            N2 += e[2] * nx + e[6] * ny + e[10] * nz;
        }
    }
    v.pos[0] = P0;
    v.pos[1] = P1;
    v.pos[2] = P2;
    const float l2 = (N0 * N0 + N1 * N1) + N2 * N2;
    if (l2 >= std::numeric_limits<float>::min()) { // (blend(): a normal exponent)
        const float q = 1.0f / std::sqrt(l2);
        v.normal[0] = N0 * q;
        v.normal[1] = N1 * q;
        v.normal[2] = N2 * q;
    } else {
        v.normal[0] = bind_normal[0];
        v.normal[1] = bind_normal[1];
        v.normal[2] = bind_normal[2];
    }
}

} // namespace

void BoundSkin::pose(const Palette& palette, std::vector<gt3r::scene::Mesh>& out) const {
    static const gt3r::render::Mat4 kIdentity = gt3r::render::Mat4::identity();
    if (out.size() != meshes_.size()) out = meshes_;
    const gt3r::render::Mat4* pal = palette.data();
    const size_t pal_size = palette.size();
    for (size_t j = 0; j < skinned_.size(); ++j) {
        const Skinned& k = skinned_[j];
        gt3r::scene::Vertex& v = out[where_[j].first].vertices[where_[j].second];
        skin_vertex_fast(k.bones, k.w, k.p, k.n, k.bind_normal, k.active, pal, pal_size, kIdentity, v);
    }
}

void BoundSkin::pose_flat(const Palette& palette, std::vector<gt3r::scene::Vertex>& out,
                          std::vector<Bounds>* mesh_bounds) const {
    static const gt3r::render::Mat4 kIdentity = gt3r::render::Mat4::identity();
    if (out.size() != flat_vertices_.size()) out = flat_vertices_;
    const gt3r::render::Mat4* pal = palette.data();
    const size_t pal_size = palette.size();
    gt3r::scene::Vertex* verts = out.data();
    const u32* idx = flat_index_.data();
    const Skinned* sk = skinned_.data();
    const size_t n = skinned_.size();
    for (size_t j = 0; j < n; ++j) {
        const Skinned& k = sk[j];
        skin_vertex_fast(k.bones, k.w, k.p, k.n, k.bind_normal, k.active, pal, pal_size, kIdentity, verts[idx[j]]);
    }
    if (mesh_bounds) {
        mesh_bounds->resize(mesh_ranges_.size());
        for (size_t mi = 0; mi < mesh_ranges_.size(); ++mi) {
            const u32 first = mesh_ranges_[mi].first, count = mesh_ranges_[mi].second;
            if (count == 0) {
                (*mesh_bounds)[mi] = {{0, 0, 0}, 0};
                continue;
            }
            const gt3r::scene::Vertex* mv = verts + first;
            float minx = mv[0].pos[0], maxx = minx;
            float miny = mv[0].pos[1], maxy = miny;
            float minz = mv[0].pos[2], maxz = minz;
            for (u32 vi = 1; vi < count; ++vi) {
                const float x = mv[vi].pos[0], y = mv[vi].pos[1], z = mv[vi].pos[2];
                if (x < minx) minx = x;
                if (x > maxx) maxx = x;
                if (y < miny) miny = y;
                if (y > maxy) maxy = y;
                if (z < minz) minz = z;
                if (z > maxz) maxz = z;
            }
            const float cx = 0.5f * (minx + maxx), cy = 0.5f * (miny + maxy), cz = 0.5f * (minz + maxz);
            const float dx = maxx - cx, dy = maxy - cy, dz = maxz - cz;
            (*mesh_bounds)[mi] = {{cx, cy, cz}, std::sqrt(dx * dx + dy * dy + dz * dz)};
        }
    }
}

} // namespace gt4r::mdls
