#include "gt4r/race/car_visual.h"
#include "gt4r/race/car_lods.h"

#include "base/log.h"
#include "formats/course/course_model.h"
#include "formats/json.h"
#include "formats/model/brake_model.h"
#include "formats/model/gltf.h"
#include "formats/model/livery_transfer.h"
#include "gt4r/race/car_liveries.h"
#include "formats/model/rim_light.h"
#include "formats/model/wheel_model.h"
#include "race/cinema_scene.h"
#include "race/wheel_fx.h"
#include "gt4r/race/car_lamps.h"
#include "gt4r/race/car_pose.h"
#include "gt4r/race/driver_figure.h"
#include "gt4r/race/picture_scale.h"
#include "gt4r/race/race_particles.h"
#include "gt4r/race/rim_texture_transfer.h"
#include "gt4r/formats/model/mdls_skin.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstring>
#include <map>
#include <optional>
#include <set>
#include <unordered_map>

namespace gt4r::race {

namespace {

namespace scene = gt3r::scene;
using render::Mat4;

thread_local bool t_unuploaded = false; // make_unuploaded is building
thread_local const gt3r::texture_pack::Pack* t_livery = nullptr; // the livery of the car being built (car_options)

// Gives every set a car's constructor decodes its livery (Options::livery).
struct LiveryScope {
    explicit LiveryScope(const gt3r::texture_pack::Pack* p) : was(t_livery) { t_livery = p; }
    ~LiveryScope() { t_livery = was; }
    const gt3r::texture_pack::Pack* was;
};

// The livery from a model's nearest level on its farther ones where they have textures of their own.
void carry_livery(scene::Model& m) {
    if (!t_livery || std::none_of(m.meshes.begin(), m.meshes.end(), [](const scene::Mesh& x) { return x.lod >= 1; })) return;
    scene::Model nearest;
    nearest.textures = m.textures;
    for (const scene::Mesh& mesh : m.meshes)
        if (mesh.lod == 0) nearest.meshes.push_back(mesh);
    gt3r::livery_transfer::apply(m, nearest);
}

constexpr int kSkip = 99;       // a callback value no switch has a case for: the construct is left out
constexpr int kWheelLevels = 2; // the body's levels whose wheels are items of their own (the far level draws its own)

// Row-vector 4 x 4 matrices (v' = v M), as the decoder places the shapes.
using RowMatrix = std::array<float, 16>;
RowMatrix row_mul(const RowMatrix& a, const RowMatrix& b) {
    RowMatrix r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k) r[size_t(i * 4 + j)] += a[size_t(i * 4 + k)] * b[size_t(k * 4 + j)];
    return r;
}
// The inverse of a matrix of turns, scales and a translation (row vectors).
RowMatrix inverse_affine(const RowMatrix& m) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    RowMatrix r{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
    if (std::fabs(det) < 1e-12f) return r;
    r[0] = (e * i - f * h) / det, r[1] = (c * h - b * i) / det, r[2] = (b * f - c * e) / det;
    r[4] = (f * g - d * i) / det, r[5] = (a * i - c * g) / det, r[6] = (c * d - a * f) / det;
    r[8] = (d * h - e * g) / det, r[9] = (b * g - a * h) / det, r[10] = (a * e - b * d) / det;
    for (int j = 0; j < 3; ++j) r[size_t(12 + j)] = -(m[12] * r[size_t(j)] + m[13] * r[size_t(4 + j)] + m[14] * r[size_t(8 + j)]);
    return r;
}

render::Vec3 v3(const course::Vec3& v) { return {v.x, v.y, v.z}; }

// The callback values of a car's body for the race view's draws: the wheels' constructs are left
// out (the wheels are items of their own), the spoiler is as built.
mdls::Scene body_scene(bool brake, int lamp_level, int spoiler = 0) {
    mdls::Scene s;
    s.resolve_callbacks = true;
    s.callback_default = 0;
    s.callback_values[0] = brake ? 1 : 0;
    s.callback_values[7] = lamp_level;
    for (u16 id = 11; id <= 18; ++id) s.callback_values[id] = kSkip;
    for (u16 id = 20; id <= 39; ++id) s.callback_values[id] = kSkip;
    s.callback_values[47] = spoiler; // 0 as built, 1 a wing fitted, 2 the spoiler taken off
    s.car_turns = true;              // (the steering wheel, 8, and the lever, 9: parts of their own)
    return s;
}

// What model 0's draw program reaches: every level switch (0x07) with the stack's depth there, in address order, and
// whether it calls callback 46 (0x59 46 or a 0x06 on it: the far level's wheels drawn as shapes of the body).
struct ProgramWalk {
    struct Switch : BodyLods::Switch {
        int depth = 0;
    };
    std::vector<Switch> switches;
    bool wheel_face = false;
};
ProgramWalk walk_program(ByteSpan b) {
    ProgramWalk out;
    const mdls::Header h = mdls::read_header(b);
    if (!h.models || h.model_table + 0x1C > b.size()) return out;
    std::vector<std::pair<size_t, int>> work{{rd32(b, h.model_table + 0x18), 0}};
    std::set<size_t> seen;
    const auto rel = [&](size_t at) { return size_t(s64(at) + s64(s16(rd16(b, at)))); };
    while (!work.empty()) {
        auto [pc, depth] = work.back();
        work.pop_back();
        while (pc && pc < b.size() && seen.insert(pc).second) {
            const u8 op = b[pc];
            const size_t a = pc + 1;
            if (op == 0x00) break;
            if (op == 0x06 || op == 0x4D) {
                if (a + 3 > b.size()) break;
                const u32 n = b[a + 2];
                if (op == 0x06 && rd16(b, a) == 46) out.wheel_face = true;
                for (u32 k = 0; k < n && a + 5 + 2 * k <= b.size(); ++k) work.push_back({rel(a + 3 + 2 * k), depth});
                pc = a + 3 + 2 * size_t(n);
            } else if (op == 0x07) {
                if (a + 17 > b.size()) break;
                ProgramWalk::Switch sw;
                float f[4];
                std::memcpy(f, b.data() + a, 16);
                sw.at = u32(pc), sw.centre[0] = f[0], sw.centre[1] = f[1], sw.centre[2] = f[2], sw.size = f[3], sw.levels = b[a + 16];
                sw.depth = depth;
                out.switches.push_back(sw);
                for (int k = 0; k < sw.levels && a + 19 + 2 * size_t(k) <= b.size(); ++k) work.push_back({rel(a + 17 + 2 * size_t(k)), depth});
                if (sw.levels) break;
                pc = a + 17;
            } else if (op == 0x08) {
                if (a >= b.size()) break;
                pc = size_t(s64(a) + std::int8_t(b[a]));
            } else if (op == 0x09) {
                if (a + 2 > b.size()) break;
                pc = rel(a);
            } else if (op == 0x0A) {
                if (a >= b.size()) break;
                const size_t skip = a + 1 + 12 * size_t(b[a]);
                if (skip + 2 > b.size()) break;
                work.push_back({rel(skip), depth});
                pc = skip + 2;
            } else {
                const int k = mdls::command_operand_bytes(op);
                if (k < 0) break;
                if (op == 0x59 && a < b.size() && b[a] == 46) out.wheel_face = true;
                depth += op == 0x0C ? 1 : op == 0x0D ? -1 : 0;
                pc = a + size_t(k);
            }
        }
    }
    std::sort(out.switches.begin(), out.switches.end(), [](const ProgramWalk::Switch& x, const ProgramWalk::Switch& y) { return x.at < y.at; });
    return out;
}

// The body's level of detail switch (0x07: centre, size, levels): the first one at the program's top level, outside
// every push (on 785 of the 807 race bodies the program's first command after the render states without operands;
// on the other 22, after the four wheels' constructs, which have switches of their own). `at` 0: none.
using LodSwitch = BodyLods::Switch;
LodSwitch lod_switch(ByteSpan body) {
    for (const ProgramWalk::Switch& sw : walk_program(body).switches)
        if (sw.depth == 0) return sw;
    return {};
}

// A car's sets as the shared engine decodes its own cars': the programs' alpha test cuts the wheel
// arches and grilles out, the reflection passes are weighted by the paint's own alpha, the
// pictures are sampled at full size.
gt3r::gtm1::Options car_options(bool frame_alpha = false) {
    gt3r::gtm1::Options o;
    o.program_alpha_test = true;
    o.weighted_reflection = true;
    o.frame_alpha_reflection = frame_alpha;
    o.gs_mip_levels = true;
    // Parts the program draws with culling off are seen from both sides (a fitted wing's stays,
    // callback 47's case 1: each a flat shape, the far one seen from its inner face).
    o.program_cull = true;
    o.livery = t_livery;
    use_node_fog(o);
    return o;
}

// The reflection passes' weights: those the program draws with its constant factors (0x57, marked C1 = -0 by
// mdls::to_gtm1) keep C0 = 1, C1 = 0; the others take the draw's (Options::reflection_by_draw, reflection_c0 / _c1).
void weigh_reflections(scene::Model& m, bool by_draw, float c0, float c1) {
    for (scene::Mesh& mesh : m.meshes)
        for (scene::Primitive& p : mesh.primitives) {
            if (!(p.flags & scene::kEnvironmentMap) || !p.env_rows || p.env_c0[0] != 1 || p.env_c1[0] != 0) continue;
            if (std::signbit(p.env_c1[0])) {
                for (float& c : p.env_c1) c = 0;
            } else if (c0 >= 0) {
                for (int i = 0; i < 3; ++i) p.env_c0[i] = c0, p.env_c1[i] = c1;
            } else if (by_draw) {
                p.env_rows = false;
            }
        }
}

// A set's model at every level of detail it has (at most `levels`) as one model, the meshes
// tagged with their level.
scene::Model build_levels(mdls::Converted& set, int model, int levels, int texture_list, const std::string& name, bool frame_alpha = false) {
    scene::Model out;
    out.name = name;
    for (int lod = 0; lod < levels; ++lod) {
        gt3r::gtm1::Options o = car_options(frame_alpha);
        o.node = model;
        o.run.lod = lod;
        o.run.texture_lod = texture_list;
        scene::Model m = set.build(o, name);
        for (scene::Mesh& mesh : m.meshes) mesh.lod = lod;
        gt3r::course::append_model(out, std::move(m));
    }
    return out;
}

// The tire shape every car shares, made the car's size (in units of the rim's radius): as wide
// as the tire, the inside at 1 and the outside at R / r.
void reshape_tire(scene::Model& tire, float width, float rim_radius, float tire_radius) {
    float r_in = 1e9f, r_out = 0, x_max = 0;
    for (const scene::Mesh& mesh : tire.meshes)
        for (const scene::Vertex& v : mesh.vertices) {
            const float d = std::hypot(v.pos[1], v.pos[2]);
            r_in = std::min(r_in, d), r_out = std::max(r_out, d), x_max = std::max(x_max, std::fabs(v.pos[0]));
        }
    if (r_out <= r_in || x_max <= 0 || rim_radius <= 0) return;
    const float kx = (width / rim_radius) / x_max, kr = ((tire_radius - rim_radius) / rim_radius) / (r_out - r_in);
    for (scene::Mesh& mesh : tire.meshes)
        for (scene::Vertex& v : mesh.vertices) {
            const float d = std::hypot(v.pos[1], v.pos[2]);
            const float to = 1 + (d - r_in) * kr;
            v.pos[0] *= kx;
            if (d > 1e-6f) v.pos[1] *= to / d, v.pos[2] *= to / d;
        }
}

// A mod car's tire picture ([model] tire, mod_car_body.h) on a tire built from the car file's tire set: each of the set's
// pictures replaced by it, sampled as the set's (repeating round the tire, clamped across, the set's filtering).
//
// The picture is laid out as Gran Turismo 3 Revisited's (its MODDING.md, "The tires' picture"), whatever the set's own
// UVs: down the picture, the tread from its inner edge (the top row) to its outer edge (the middle row), the shoulder over
// the next eighth, the sidewall over the bottom three eighths down to the rim (the bottom row); the inner side the same
// rows as the outer. Across it, round the tire, the set's own U (as many times round as the car file's picture).
// Each triangle gets vertices of its own, its rows from its place: the tread's (on the tread's cylinder) or a side's;
// each level of detail measured on its own.
void lay_out_tire_rows(scene::Model& tire, int lod) {
    float r_out = 0, r_in = 1e9f, x0 = 1e9f, x1 = -1e9f;
    for (const scene::Mesh& mesh : tire.meshes)
        if (mesh.lod == lod)
            for (const scene::Vertex& v : mesh.vertices) {
                const float r = std::hypot(v.pos[1], v.pos[2]);
                r_out = std::max(r_out, r), r_in = std::min(r_in, r), x0 = std::min(x0, v.pos[0]), x1 = std::max(x1, v.pos[0]);
            }
    if (r_out <= r_in || x1 <= x0) return;
    const float eps = 0.01f * (r_out - r_in);
    // The tread: the cylinder at the outer radius, from xt0 (on the outer face's side, x0) to xt1. Each side's face: its top
    // (the highest point within 3 % of the width of it).
    float xt0 = 1e9f, xt1 = -1e9f, top[2] = {r_in, r_in};
    const float near_face = 0.03f * (x1 - x0);
    for (const scene::Mesh& mesh : tire.meshes)
        if (mesh.lod == lod)
            for (const scene::Vertex& v : mesh.vertices) {
                const float r = std::hypot(v.pos[1], v.pos[2]);
                if (r >= r_out - eps) xt0 = std::min(xt0, v.pos[0]), xt1 = std::max(xt1, v.pos[0]);
                if (v.pos[0] - x0 <= near_face) top[0] = std::max(top[0], r);
                if (x1 - v.pos[0] <= near_face) top[1] = std::max(top[1], r);
            }
    if (xt1 <= xt0) return;
    const float middle = 0.5f * (xt0 + xt1);
    // A side's row: along the profile from the tread's edge, over the shoulder to the face's top, then down the face to the rim.
    const auto side_row = [&](const scene::Vertex& v, int side) {
        const float r = std::hypot(v.pos[1], v.pos[2]);
        const float d = side ? x1 - v.pos[0] : v.pos[0] - x0, edge = side ? x1 - xt1 : xt0 - x0; // (from the face)
        const float shoulder = std::max(1e-4f, edge + (r_out - top[side])), whole = std::max(shoulder + 1e-4f, edge + (r_out - r_in));
        const float l = std::max(0.0f, (edge - d) + (r_out - r));
        return l <= shoulder ? 0.5f + 0.125f * l / shoulder : std::min(1.0f, 0.625f + 0.375f * (l - shoulder) / (whole - shoulder));
    };
    for (scene::Mesh& mesh : tire.meshes) {
        if (mesh.lod != lod) continue;
        std::vector<scene::Vertex> vertices;
        std::vector<u32> indices;
        vertices.reserve(mesh.indices.size()), indices.reserve(mesh.indices.size());
        for (scene::Primitive& p : mesh.primitives) {
            const u32 first = u32(indices.size());
            for (u32 k = p.first_index; k + 2 < p.first_index + p.index_count && k + 2 < mesh.indices.size(); k += 3) {
                const scene::Vertex* t[3] = {&mesh.vertices[mesh.indices[k]], &mesh.vertices[mesh.indices[k + 1]], &mesh.vertices[mesh.indices[k + 2]]};
                float cr = 0, cx = 0;
                for (const scene::Vertex* v : t) cr += std::hypot(v->pos[1], v->pos[2]) / 3, cx += v->pos[0] / 3;
                const bool tread = cr >= r_out - eps;
                for (const scene::Vertex* v : t) {
                    scene::Vertex o = *v;
                    o.uv[1] = tread ? std::clamp(0.5f * (xt1 - o.pos[0]) / (xt1 - xt0), 0.0f, 0.5f) : side_row(o, cx < middle ? 0 : 1);
                    indices.push_back(u32(vertices.size()));
                    vertices.push_back(o);
                }
            }
            p.first_index = first, p.index_count = u32(indices.size()) - first;
        }
        mesh.vertices = std::move(vertices), mesh.indices = std::move(indices);
    }
}

void wear_tire_picture(scene::Model& tire, const scene::Texture* picture) {
    if (!picture) return;
    std::set<int> lods;
    for (const scene::Mesh& mesh : tire.meshes) lods.insert(mesh.lod);
    for (const int lod : lods) lay_out_tire_rows(tire, lod);
    for (scene::Texture& t : tire.textures) {
        t.name = picture->name;
        t.width = picture->width, t.height = picture->height;
        t.rgba = picture->rgba;
        t.livery_cover.reset();
    }
}

// A model put together from several decodes of a set (its levels of detail, its lit and unlit lamps) holds the set's
// pictures once for each: the pictures its shapes use, each kept once.
void share_textures(scene::Model& m) {
    const auto same = [](const scene::Texture& a, const scene::Texture& b) {
        return a.width == b.width && a.height == b.height && a.clamp_u == b.clamp_u && a.clamp_v == b.clamp_v && a.no_mips == b.no_mips && a.nearest == b.nearest &&
               a.livery_cover == b.livery_cover && a.rgba == b.rgba;
    };
    std::vector<int> to(m.textures.size(), -1);
    std::vector<scene::Texture> kept;
    for (scene::Mesh& mesh : m.meshes)
        for (scene::Primitive& p : mesh.primitives) {
            if (p.texture < 0 || size_t(p.texture) >= to.size()) continue;
            int& at = to[size_t(p.texture)];
            if (at < 0) {
                scene::Texture& t = m.textures[size_t(p.texture)];
                const auto it = std::find_if(kept.begin(), kept.end(), [&](const scene::Texture& k) { return same(k, t); });
                at = int(it - kept.begin());
                if (it == kept.end()) kept.push_back(std::move(t));
            }
            p.texture = at;
        }
    m.textures = std::move(kept);
}

// Mirrors a model front to back (a wheel whose right side is the left's mirror image).
void mirror_z(scene::Model& m) {
    for (scene::Mesh& mesh : m.meshes) {
        for (scene::Vertex& v : mesh.vertices) v.pos[2] = -v.pos[2], v.normal[2] = -v.normal[2];
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) std::swap(mesh.indices[i + 1], mesh.indices[i + 2]);
    }
}

// A menus' rim's highlight layers (lit by the specular-only program whose byte is not clamped: scene::Material::
// specular_local) as ordinary clamped highlights: made for the showroom's light, under a course's stronger one their bytes
// pass 255 and the GS's low 8 bits wrap each channel on its own (magenta, green, cyan and yellow on the spokes' edges). The
// lights' specular terms alone, clamped, from the infinite viewer: N.H's lobe wants about four times the exponent of the
// reflected ray's, so the shininess is four times the layer's; the lighting's exponent steps (4, 8, 16) then give 16 for a
// layer's shininess of 3 up, 8 from 1.5, else 4 (four times the layer's own step only from 3 to 6). Returns how many it changed.
int clamp_rim_highlights(scene::Model& m) {
    int n = 0;
    for (scene::Mesh& mesh : m.meshes)
        for (scene::Primitive& p : mesh.primitives) {
            scene::Material& mat = p.material;
            if (!mat.valid || !mat.specular_local) continue;
            for (int k = 0; k < 3; ++k) mat.ambient[k] = mat.diffuse[k] = mat.emission[k] = mat.lamp_emission[k] = 0;
            mat.shininess *= 4;
            mat.specular_local = false;
            ++n;
        }
    return n;
}

// Whether the wheel set's symbols name model `model` a mirror image ("SYM").
bool is_mirror_model(ByteSpan set, u32 model) {
    if (set.size() < 0x60) return false;
    const u32 n = rd16(set, 0x2A), table = rd32(set, 0x58);
    for (u32 i = 0; i < n && table + 8 * size_t(i) + 8 <= set.size(); ++i) {
        const u32 name = rd32(set, table + 8 * size_t(i)), value = rd32(set, table + 8 * size_t(i) + 4);
        if (value == model && name + 4 <= set.size() && std::memcmp(set.data() + name, "SYM", 4) == 0) return true;
    }
    return false;
}

// A model set with one more texture set in each of its lists, `tex1` (a Tex1 set of another file):
// the new set's number is the set's count of sets before. Its lists and the set go after the block.
Bytes with_texture_set(ByteSpan set, ByteSpan tex1, int& index) {
    const mdls::Header h = mdls::read_header(set);
    index = int(h.texture_sets);
    const u32 tex_size = tex1.size() >= 0x10 ? std::min<u32>(rd32(tex1, 0x0C), u32(tex1.size())) : 0;
    Bytes out(set.begin(), set.begin() + std::min<size_t>(h.size ? h.size : set.size(), set.size()));
    auto align = [&] { out.resize((out.size() + 15) & ~size_t(15), 0); };
    auto put32 = [&](size_t at, u32 v) { std::memcpy(out.data() + at, &v, 4); };
    align();
    const u32 tex_at = u32(out.size());
    out.insert(out.end(), tex1.begin(), tex1.begin() + tex_size);
    for (u32 l = 0; l < h.texture_lists; ++l) {
        align();
        const u32 list = u32(out.size());
        const u32 old_list = rd32(set, h.texture_table + 4 * l);
        for (u32 k = 0; k < h.texture_sets; ++k) {
            const u32 v = old_list + 4 * k + 4 <= set.size() ? rd32(set, old_list + 4 * k) : 0;
            out.resize(out.size() + 4), put32(out.size() - 4, v);
        }
        out.resize(out.size() + 4), put32(out.size() - 4, tex_at);
        put32(h.texture_table + 4 * l, list);
    }
    align();
    const u16 sets = u16(h.texture_sets + 1);
    std::memcpy(out.data() + 0x1C, &sets, 2);
    put32(0x10, u32(out.size()));
    return out;
}

} // namespace

// A fitted (.glb) rim's face, for the spin blur's smear (LodView::focus): an opaque, alpha-tested or plainly alpha-blended
// textured primitive (no other blending: added, multiplied, alpha-only, depth-only, reflection or glass passes) whose
// picture turning about its middle is the same as the primitive turning about the axle (+x, through y = z = 0), so the
// rim blur's turned copies of the picture (DrawItem::wheel_blur 2) show it spinning:
// - its picture: every vertex's angle about (0.5, 0.5) in the picture its angle about the axle plus one offset, within a
//   degree, one way round or the other (a right wheel's mirrored rim); its radius in the picture may follow the rim's any
//   way. An atlas (a picture laid out in pieces, as most modelled rims' are) does not fit;
// - its shape: a shape of revolution of any profile (flat, dished, a cone, a lip's wall), every vertex's radius and place
//   along the axle found again at two or more other angles (within 1 % of the radius; 95 % of the vertices away from the
//   axle), and its vertices all the way round (each 45-degree sector).
// Vertices within 5 % of the radius of the axle, or within 0.01 of the picture's middle, are not weighed; at least 6 must be.
// (The vertices are met once each, and the shape is matched through a grid of cells of the tolerance: it takes about as
// long as the primitive's vertices, not their square.)
bool rim_face_picture(const scene::Mesh& mesh, const scene::Primitive& p) {
    constexpr u32 kOtherBlends = scene::kAdditive | scene::kAlphaFailBlend | scene::kMultiplyDest | scene::kAlphaOnly | scene::kDestAlphaAdd |
                                 scene::kDepthOnly | scene::kDestAlphaTest | scene::kEnvironmentMap | scene::kGlass;
    if (p.texture < 0 || (p.flags & kOtherBlends) || p.index_count < 3) return false;
    const size_t end = std::min<size_t>(size_t(p.first_index) + p.index_count, mesh.indices.size());
    if (size_t(p.first_index) >= end) return false;
    std::vector<u32> used(mesh.indices.begin() + p.first_index, mesh.indices.begin() + std::ptrdiff_t(end));
    std::sort(used.begin(), used.end());
    used.erase(std::unique(used.begin(), used.end()), used.end());
    if (used.back() >= mesh.vertices.size()) return false;
    const std::array<float, 16>& t = mesh.transform; // (column-major)
    struct Point {
        float x, r, a, u, v; // along the axle, radius, angle about it; the picture's offsets from its middle
    };
    std::vector<Point> pts;
    pts.reserve(used.size());
    float radius = 0;
    for (const u32 i : used) {
        const scene::Vertex& q = mesh.vertices[i];
        const float x = t[0] * q.pos[0] + t[4] * q.pos[1] + t[8] * q.pos[2] + t[12];
        const float y = t[1] * q.pos[0] + t[5] * q.pos[1] + t[9] * q.pos[2] + t[13];
        const float z = t[2] * q.pos[0] + t[6] * q.pos[1] + t[10] * q.pos[2] + t[14];
        pts.push_back({x, std::hypot(y, z), std::atan2(z, y), q.uv[0] - 0.5f, q.uv[1] - 0.5f});
        radius = std::max(radius, pts.back().r);
    }
    if (!(radius > 0) || !std::isfinite(radius)) return false;
    constexpr float kPi = 3.14159265f;
    const auto wrap = [kPi](float a) { return std::remainder(a, 2 * kPi); };
    // The picture turning with it (first: it turns most primitives away at once).
    bool turns = false;
    for (const float way : {1.0f, -1.0f}) {
        bool have = false, fits = true;
        float offset = 0;
        int n = 0;
        for (const Point& q : pts) {
            if (q.r < 0.05f * radius || std::hypot(q.u, q.v) < 0.01f) continue;
            const float d = wrap(std::atan2(q.v, q.u) - way * q.a);
            if (!have) offset = d, have = true;
            else if (std::fabs(wrap(d - offset)) > kPi / 180) {
                fits = false;
                break;
            }
            ++n;
        }
        if (fits && n >= 6) {
            turns = true;
            break;
        }
    }
    if (!turns) return false;
    // The shape of revolution: each vertex's matches lie in its cell of (x, r) or the ones next to it.
    const float tol = 0.01f * radius;
    const auto cell = [tol](float c) { return s64(std::floor(c / tol)); };
    const auto key = [](s64 cx, s64 cr) { return (u64(cx) << 32) ^ u64(u32(cr)); };
    std::unordered_map<u64, std::vector<u32>> grid;
    grid.reserve(pts.size());
    for (u32 k = 0; k < pts.size(); ++k) grid[key(cell(pts[k].x), cell(pts[k].r))].push_back(k);
    size_t weighed = 0, matched = 0;
    u32 sectors = 0;
    for (const Point& q : pts) {
        if (q.r < 0.05f * radius) continue;
        ++weighed;
        sectors |= 1u << (int(std::floor((q.a + kPi) / (kPi / 4))) & 7);
        int others = 0;
        const s64 cx = cell(q.x), cr = cell(q.r);
        for (s64 dx = -1; dx <= 1 && others < 2; ++dx)
            for (s64 dr = -1; dr <= 1 && others < 2; ++dr) {
                const auto found = grid.find(key(cx + dx, cr + dr));
                if (found == grid.end()) continue;
                for (const u32 k : found->second) {
                    const Point& o = pts[k];
                    if (std::fabs(o.r - q.r) < tol && std::fabs(o.x - q.x) < tol && std::fabs(wrap(o.a - q.a)) > kPi / 18 && ++others >= 2) break;
                }
            }
        matched += others >= 2;
    }
    return weighed >= 6 && sectors == 0xFF && matched >= weighed * 95 / 100;
}

namespace {

std::vector<std::string> lower_tokens(const std::string& name) {
    std::vector<std::string> out;
    std::string cur;
    for (unsigned char ch : name) {
        if (std::isalnum(ch)) {
            cur.push_back(char(std::tolower(ch)));
        } else if (!cur.empty()) {
            out.push_back(std::move(cur));
            cur.clear();
        }
    }
    if (!cur.empty()) out.push_back(std::move(cur));
    return out;
}

// Classifies a glTF wheel node name: 0..3 for FL/FR/RL/RR, 4 for front axle, 5 for rear axle, -1 otherwise. The place stands at
// the name's start, after `wheel` or not (wheel_fl, front_left, wheel_rear_lip): further in, it is part of another name (a
// material's `..._STYLE1_FL`), and the file is one rim as before. An axle alone counts only as the whole name or after
// `wheel` (front, wheel_front_lip): a single rim's parts named `front_face` and `rear_barrel` stay one rim.
int glb_wheel_slot(const std::string& name) {
    std::vector<std::string> t = lower_tokens(name);
    const bool wheel = !t.empty() && t[0] == "wheel";
    if (wheel) t.erase(t.begin());
    if (t.empty()) return -1;
    if (t[0] == "fl") return 0;
    if (t[0] == "fr") return 1;
    if (t[0] == "rl") return 2;
    if (t[0] == "rr") return 3;
    if (t[0] != "front" && t[0] != "rear") return -1;
    const int axle = t[0] == "front" ? 0 : 1;
    if (t.size() > 1 && (t[1] == "left" || t[1] == "l")) return axle * 2;
    if (t.size() > 1 && (t[1] == "right" || t[1] == "r")) return axle * 2 + 1;
    return wheel || t.size() == 1 ? 4 + axle : -1;
}

constexpr int kUnnamed = 6; // the meshes under no wheel's name

// The JSON chunk of a .glb, whose header is 12 bytes and each chunk's 8.
std::string_view glb_json(ByteSpan glb) {
    if (glb.size() < 20) throw FormatError("glTF: truncated file");
    const size_t size = rd32(glb, 12);
    if (size > glb.size() - 20) throw FormatError("glTF: truncated file");
    return {reinterpret_cast<const char*>(glb.data()) + 20, size};
}

// Each node's wheel: its own name's, else that of the nearest node above it.
std::vector<int> glb_node_slots(const gt3r::json::Value& doc) {
    const std::vector<gt3r::json::Value>& nodes = doc["nodes"].items();
    std::vector<int> parent(nodes.size(), -1), slots(nodes.size(), kUnnamed);
    for (size_t i = 0; i < nodes.size(); ++i)
        for (const gt3r::json::Value& c : nodes[i]["children"].items())
            if (const int k = c.integer(-1); k >= 0 && size_t(k) < nodes.size()) parent[size_t(k)] = int(i);
    for (size_t i = 0; i < nodes.size(); ++i) {
        int at = int(i);
        for (int depth = 0; at >= 0 && depth <= 64; ++depth, at = parent[size_t(at)])
            if (const int slot = glb_wheel_slot(nodes[size_t(at)]["name"].string()); slot >= 0) {
                slots[i] = slot;
                break;
            }
    }
    return slots;
}

// The same .glb with the meshes of one wheel's nodes alone (every node keeps its place).
Bytes glb_of_slot(ByteSpan glb, const gt3r::json::Value& doc, const std::vector<int>& slots, int slot) {
    gt3r::json::Value own = doc;
    gt3r::json::Value* nodes = own.member("nodes");
    for (size_t i = 0; i < slots.size(); ++i)
        if (slots[i] != slot) nodes->item(i)->erase("mesh");
    std::string text = own.dump();
    text.resize((text.size() + 3) & ~size_t(3), ' ');
    const ByteSpan rest = glb.subspan(20 + glb_json(glb).size());
    Bytes out(glb.begin(), glb.begin() + 20);
    out.insert(out.end(), text.begin(), text.end());
    out.insert(out.end(), rest.begin(), rest.end());
    const u32 total = u32(out.size()), size = u32(text.size());
    std::memcpy(out.data() + 8, &total, 4), std::memcpy(out.data() + 12, &size, 4);
    return out;
}

} // namespace

GlbWheelSet load_glb_wheels(ByteSpan glb, const gt3r::GlbOptions& options, const gt3r::RimShape& shape) {
    const auto load = [&](ByteSpan file) {
        scene::Model rim = gt3r::load_glb(file, options, "wheel");
        if (rim.meshes.empty()) throw FormatError("GLB rim has no drawable meshes");
        if (shape.any()) gt3r::apply_rim_shape(rim, shape);
        for (scene::Mesh& mesh : rim.meshes) mesh.name = "wheel";
        return rim;
    };
    const gt3r::json::Value doc = gt3r::json::Value::parse(glb_json(glb));
    const std::vector<int> slots = glb_node_slots(doc);
    std::array<bool, 7> has{}; // 0..3 FL/FR/RL/RR, 4 front axle, 5 rear axle, kUnnamed
    for (size_t i = 0; i < slots.size(); ++i)
        if (doc["nodes"][i].has("mesh")) has[size_t(slots[i])] = true;

    GlbWheelSet out;
    out.mirror = {false, true, false, true};
    if (std::none_of(has.begin(), has.begin() + kUnnamed, [](bool h) { return h; })) {
        out.rim.fill(load(glb)); // (one rim, as made)
        return out;
    }
    // Which nodes each wheel shows: its own, its axle's, the other side's mirrored; an axle without any the unnamed
    // meshes, else the other axle's.
    std::array<int, 4> from{-1, -1, -1, -1};
    for (int axle = 0; axle < 2; ++axle) {
        const size_t l = size_t(axle) * 2, r = l + 1;
        const bool pair = has[size_t(4 + axle)];
        if (has[l]) from[l] = int(l);
        else if (pair) from[l] = 4 + axle;
        else if (has[r]) from[l] = int(r), out.mirror[l] = true;
        if (has[r]) from[r] = int(r), out.mirror[r] = false;
        else if (pair) from[r] = 4 + axle;
        else if (has[l]) from[r] = int(l);
    }
    for (size_t axle = 0; axle < 2; ++axle) {
        const size_t l = axle * 2, other = (1 - axle) * 2;
        if (from[l] >= 0) continue;
        if (has[kUnnamed]) from[l] = from[l + 1] = kUnnamed;
        else
            for (size_t side = 0; side < 2; ++side) from[l + side] = from[other + side], out.mirror[l + side] = out.mirror[other + side];
    }
    std::map<int, scene::Model> rims;
    for (size_t w = 0; w < 4; ++w) {
        auto it = rims.find(from[w]);
        if (it == rims.end()) it = rims.emplace(from[w], load(glb_of_slot(glb, doc, slots, from[w]))).first;
        out.rim[w] = it->second;
    }
    return out;
}

gt3r::GlbRoleLooks own_body_looks() {
    gt3r::GlbRoleLooks l;
    // ambient, diffuse, specular, shininess (exponent 8), emission, reflection: Gran Turismo 4's race bodies (car_visual.h)
    l.paint = {1, 1, 1, 8, 0, 128.0f / 255.0f};
    l.glass = {1, 1, 0, 0, 0, 128.0f / 255.0f};
    l.metal = {1, 1, 0, 0, 0, 76.0f / 255.0f};
    l.brake_lamp = {1, 1, 0, 0, 1, 0};
    l.lamp = {1, 1, 0, 0, 1, 0};
    l.plain = {1, 1, 0, 0, 0, 0};
    return l;
}

// load_glb merges nodes by LOD. Select the variant before loading, while the roots are still distinct.
std::string wing_body_layer(ByteSpan glb) {
    const auto layers = gt3r::glb_layers(glb);
    return std::find(layers.begin(), layers.end(), "wing_body") != layers.end() ? "wing_body" : "";
}

std::vector<SpeedPose> speed_poses(ByteSpan glb, const gt3r::GlbOptions& options, const scene::Model& rest) {
    std::vector<SpeedPose> poses;
    const auto layers = gt3r::glb_layers(glb);
    for (u16 slot = 0; slot < 4; ++slot) {
        const std::string layer = (options.layer == "wing_body" ? "wing_speed_part_" : "speed_part_") + std::to_string(slot);
        if (std::find(layers.begin(), layers.end(), layer) == layers.end()) continue;
        auto opt = options;
        opt.layer = layer;
        // (Only the levels the file holds: generated levels are simplified from each pose's own shape, so they never pair.)
        opt.generate_lods = false;
        scene::Model end = gt3r::load_glb(glb, opt);
        // split_band pairs the vertices by index, including those of the reflection passes.
        if (end.meshes.size() > rest.meshes.size()) throw FormatError(layer + ": different mesh count");
        for (size_t i = 0; i < end.meshes.size(); ++i) {
            const auto &a = rest.meshes[i], &b = end.meshes[i];
            if (a.lod != b.lod || a.name != b.name || a.vertices.size() != b.vertices.size() || a.indices != b.indices)
                throw FormatError(layer + ": different mesh topology");
        }
        // The rest pose's levels past the pose's: those the loader generated (after the file's), drawn at rest. An empty
        // mesh in their place pairs with none of their vertices.
        if (end.meshes.size() < rest.meshes.size()) {
            const bool generated = options.generate_lods && std::all_of(end.meshes.begin(), end.meshes.end(), [](const scene::Mesh& m) { return m.lod <= 0; }) &&
                                   std::all_of(rest.meshes.begin() + ptrdiff_t(end.meshes.size()), rest.meshes.end(), [](const scene::Mesh& m) { return m.lod > 0; });
            if (!generated) throw FormatError(layer + ": different mesh count");
            end.meshes.resize(rest.meshes.size());
        }
        end.textures.clear();
        poses.push_back({slot, std::move(end)});
    }
    return poses;
}

scene::Model race_body_and_rim(ByteSpan stored, u32 paint, int lod) {
    if (!car::CarFile::is_car(stored)) throw FormatError("not a Gran Turismo 4 car file");
    const car::CarFile c = car::CarFile::parse(stored);
    const Bytes painted = car::painted_file(stored, {}, paint);
    const ByteSpan file = painted, body = file.subspan(c.body);
    scene::Model out;
    gt3r::gtm1::Options o = car_options();
    o.node = 0;
    o.run.lod = lod;
    scene::Model b = mdls::Converted(body, body_scene(false, 0)).build(o, "body");
    for (scene::Mesh& mesh : b.meshes) mesh.name = "body";
    gt3r::course::append_model(out, std::move(b));
    if (c.wheel) {
        mdls::Scene ws;
        ws.resolve_callbacks = true;
        ws.outside_sets[mdls::kWheelFaceSlot] = mdls::kWheelFaceSet + 2 * lod;
        scene::Model w = mdls::Converted(file.subspan(c.wheel), ws).build(o, "wheel");
        for (scene::Mesh& mesh : w.meshes) mesh.name = "wheel";
        gt3r::course::append_model(out, std::move(w));
    }
    return out;
}

namespace {

// A point of the body's frame where gt3r::fit_body puts the body's (the lamps, the camera places).
render::Vec3 fit_point(const gt3r::BodyFit& f, render::Vec3 p) {
    if (f.from_wheelbase <= 0 || f.to_wheelbase <= 0 || f.from_width <= 0 || f.from_height <= 0) return p;
    const float hw0 = f.from_wheelbase * 0.0005f, hw1 = f.to_wheelbase * 0.0005f;
    const float oh0 = f.from_length - f.from_wheelbase, oh1 = f.to_length - f.to_wheelbase;
    const float kz = hw1 / hw0, ko = oh0 > 1 && oh1 > 1 ? oh1 / oh0 : kz;
    const float a = std::fabs(p.z);
    p.z = a <= hw0 ? p.z * kz : std::copysign(hw1 + (a - hw0) * ko, p.z);
    p.x *= f.to_width / f.from_width, p.y *= f.to_height / f.from_height;
    return p;
}

// A mod's body of its own in place of the model's (a glTF: origin on the ground, the car facing +z, meters; the loader turns
// it to this frame), moved down to the body frame's height (the ride height above the road: car_pose.cpp body_matrix). Keeps
// any modder-authored LOD 0/1/2 nodes and generates LOD 1/2 automatically for single-LOD high-poly bodies. Its reflection
// passes are weighed as the model's own paint's are: the course's factors, as GT4 draws a car (weigh_reflections), except a
// material whose settings give its pass rows of its own ([material.<name>] reflection_c0 / _c1), like a draw's own factors.
scene::Model own_body(const ModCarBody& b, const CarSpec& spec, const std::string& name, bool generate_lods, int spoiler, std::vector<SpeedPose>& poses) {
    gt3r::GlbOptions go;
    go.paint = b.paint;
    go.generate_lods = generate_lods;
    go.materials = b.materials;
    go.car_body = true; // (an exported car's wheel nodes are left out: the car draws its own)
    go.looks = own_body_looks(); // (Gran Turismo 4's own surfaces, for materials without settings of their own)
    go.reflection_rows = std::array<float, 2>{1, 0}; // (the rows the course's factors take the place of)
    go.livery = t_livery; // (keyed by the body's embedded images: every level draws the same ones)
    if (t_livery) go.livery_paint = b.paint; // (the livery's paint, what its pictures were painted over)
    if (spoiler != 0) go.layer = wing_body_layer(*b.glb);
    scene::Model m = gt3r::load_glb(*b.glb, go, name + "/own");
    try {
        poses = speed_poses(*b.glb, go, m);
    } catch (const FormatError& e) {
        LOG_WARN("Car %s: %s; using the static body", name.c_str(), e.what());
    }
    const float down = 0.5f * (spec.ride_height[0] + spec.ride_height[1]) + b.lower;
    const auto lower = [&](scene::Model& model) {
        for (scene::Mesh& mesh : model.meshes) {
            if (mesh.lod < 0) mesh.lod = 0;
            for (scene::Vertex& v : mesh.vertices) v.pos[1] -= down;
        }
    };
    lower(m);
    for (auto& pose : poses) lower(pose.model);
    m.compute_bounds();
    return m;
}

} // namespace

// A menus' rim's image lit from one side past this (its brightness's first harmonic round the axle over its mean,
// rim_light_one_sidedness): the light painted in, which would turn with the wheel. The engine's measure puts Gran Turismo 3's
// painted stock rims at about 0.04 and the wheel shop's at about 0.015; an image under 0.02 is taken as evenly lit.
constexpr double kOneSidedRim = 0.02;

// (The engine's profile leaves out a Gran Turismo 3 file's "node" meshes, which a Gran Turismo 4 car file's body is named: the
// level is handed over as the body.)
gt3r::race::HoodCameraProfile hood_camera_profile(const scene::Model& body, float wheelbase) {
    scene::Model nearest;
    for (const scene::Mesh& m : body.meshes)
        if (m.lod == 0) nearest.meshes.push_back(m), nearest.meshes.back().name = "body";
    return gt3r::race::make_hood_camera_profile(nearest, wheelbase);
}

CarVisual::CarVisual(render::GpuContext& ctx, ByteSpan stored, ByteSpan pat, const CarSpec& spec, const Options& opt, const std::string& name)
    : spec_(spec), ctx_(&ctx) {
    const LiveryScope livery(opt.livery.get());
    if (!car::CarFile::is_car(stored) && is_gt3_car(stored)) {
        build_gt3(stored, opt, name); // (Prologue's cars)
        return;
    }
    reflection_by_draw_ = opt.reflection_by_draw, reflection_c0_ = opt.reflection_c0, reflection_c1_ = opt.reflection_c1;
    lamp_level_ = opt.lamp_level;
    const car::CarFile c = car::CarFile::parse(stored);
    pat = c.body_table(stored, pat);
    Bytes recoloured;
    if (opt.computed) recoloured = computed_pat(pat, *opt.computed), pat = recoloured;
    const Bytes painted = c.painted(stored, pat, opt.paint);
    const ByteSpan file = painted, body = file.subspan(c.body);
    const u32 body_models = mdls::read_header(body).models;
    gt3r::gtm1::SharedBuilds shared; // the small texture sets and cut-outs the car's sets have in common

    if (const LodSwitch sw = lod_switch(body); sw.at) lod_centre_ = {sw.centre[0], sw.centre[1], sw.centre[2]}, lod_size_ = sw.size, lod_levels_ = sw.levels;
    far_wheel_face_ = walk_program(body).wheel_face;
    // A fitted wing (wing/lod/<label>): the stock spoiler's case 1 of callback 47; the wing set's
    // model 0 is drawn before the body at the parts block's place (+0xD0), scaled by half its width
    // (+0xDC) (0x4533A8).
    const int spoiler = opt.wing.empty() ? 0 : 1;
    if (!opt.wing.empty()) {
        const ModCarBody* const mb = opt.mod_body.get();
        const gt3r::BodyFit* const pf = mb ? mb->point_fit() : nullptr;
        bool have_wing_mount = false;
        if (mb && mb->glb && mb->wing) {
            const float ground = 0.5f * (spec.ride_height[0] + spec.ride_height[1]) + mb->lower;
            wing_place_ = {-mb->wing->pos[0], mb->wing->pos[1] - ground, -mb->wing->pos[2]};
            wing_scale_ = mb->wing->width * 0.5f;
            have_wing_mount = true;
        } else if (c.info && c.info + 0x58 <= file.size()) {
            const u32 parts = rd32(file, c.info + 0x50);
            if (parts && parts + 0xE0 <= file.size()) {
                float f[4];
                std::memcpy(f, file.data() + parts + 0xD0, 16);
                wing_place_ = {f[0], f[1], f[2]}, wing_scale_ = f[3] * 0.5f;
                if (pf) {
                    wing_place_ = fit_point(*pf, wing_place_);
                    if (pf->from_width > 0) wing_scale_ *= pf->to_width / pf->from_width;
                }
                have_wing_mount = true;
            }
        }
        if (have_wing_mount) {
            mdls::Scene ws;
            ws.resolve_callbacks = true;
            mdls::Converted wing(opt.wing, ws, &shared);
            scene::Model m = build_levels(wing, 0, 3, 0, name + "/wing", opt.frame_alpha);
            for (const scene::Mesh& mesh : m.meshes) wing_lods_ = std::max(wing_lods_, mesh.lod + 1);
            if (!m.meshes.empty()) to_gpu(wing_, std::move(m));
        }
    }
    // The body with its lamps unlit and lit, at its three levels of detail. The far level draws its
    // wheels as shapes of its own with the picture callback 46 binds to slot 2: the wheel set's last
    // texture set (its far level's turning face), given to the body as a set of its own here. A body
    // without callback 46 (22 of the 807: their wheels' constructs come first, each with a switch of its
    // own) draws its wheels by their callbacks at every level, and its far level is built as the others.
    const int kLevels = far_wheel_face_ ? kWheelLevels : std::clamp(lod_levels_, 1, 3);
    part_levels_ = kLevels;
    Bytes far_body;
    int far_set = -1;
    // The wheel set: a fitted wheel's, else the car file's own.
    const auto glb_rim = [&](ByteSpan bytes) -> std::optional<GlbWheelSet> {
        if (bytes.empty() || mdls::is_mdls(bytes)) return std::nullopt;
        try {
            gt3r::RimShape shape;
            const ByteSpan data = gt3r::unwrap_rim(bytes, &shape);
            if (!gt3r::is_glb_rim(data)) return std::nullopt;
            gt3r::GlbOptions g;
            g.reflections = car_options(opt.frame_alpha).reflection;
            return load_glb_wheels(data, g, shape);
        } catch (const std::exception& error) {
            LOG_WARN("Car %s: fitted GLB wheel: %s", name.c_str(), error.what());
            return std::nullopt;
        }
    };
    const auto fitted_rim = glb_rim(opt.wheel);
    const auto fitted_blur = fitted_rim ? glb_rim(opt.wheel_blur) : std::nullopt; // (its turning rim, when it has one)
    const ByteSpan stock_wheel = c.wheel ? file.subspan(c.wheel) : ByteSpan{};
    const ByteSpan wheel_set = mdls::is_mdls(opt.wheel) ? opt.wheel : stock_wheel;
    // Each axle's: the front's above, the rear's its own (Options::own_rear_wheel) or the front's.
    const auto rear_rim = opt.own_rear_wheel ? glb_rim(opt.wheel_rear) : std::nullopt;
    const auto rear_blur = rear_rim ? glb_rim(opt.wheel_rear_blur) : std::nullopt;
    const std::array<const GlbWheelSet*, 2> axle_rim{fitted_rim ? &*fitted_rim : nullptr,
                                                     opt.own_rear_wheel ? (rear_rim ? &*rear_rim : nullptr) : (fitted_rim ? &*fitted_rim : nullptr)};
    const std::array<const GlbWheelSet*, 2> axle_blur{fitted_blur ? &*fitted_blur : nullptr,
                                                      opt.own_rear_wheel ? (rear_blur ? &*rear_blur : nullptr) : (fitted_blur ? &*fitted_blur : nullptr)};
    const std::array<ByteSpan, 2> axle_set{wheel_set, !opt.own_rear_wheel ? wheel_set : mdls::is_mdls(opt.wheel_rear) ? opt.wheel_rear : stock_wheel};
    const auto axle_models = [&](int axle) -> u32 { return axle_rim[size_t(axle)] ? 4 : axle_set[size_t(axle)].empty() ? 0 : mdls::read_header(axle_set[size_t(axle)]).models; };
    if (!fitted_rim && !wheel_set.empty()) {
        const mdls::Header wh = mdls::read_header(wheel_set);
        const u32 list = wh.texture_lists ? rd32(wheel_set, wh.texture_table) : 0;
        const u32 last = wh.texture_sets && list + 4 * wh.texture_sets <= wheel_set.size() ? rd32(wheel_set, list + 4 * (wh.texture_sets - 1)) : 0;
        if (far_wheel_face_ && lod_levels_ >= 3 && last && last + 0x20 <= wheel_set.size()) far_body = with_texture_set(body, wheel_set.subspan(last), far_set);
    }
    // A scripted body (docs/formats/model.md "What a car's script reads"): the brake lamps by script, and on a few cars
    // moving parts, the shapes under a turn by a register (0x48: the 1886 Benz's flywheel and belts) and those blended by
    // a register's weight (0x4C: a pace car's light bar).
    mdls::Script script;
    try {
        script = mdls::Script::parse(body);
    } catch (const std::exception&) {
    }
    // A scripted body's registers for its still draws, the brake off and on (the brake lamps by script: their lenses under
    // 0x54's `gtala`, 1 while `brake` is above 0).
    std::array<std::vector<u32>, 2> still_registers;
    for (int brake = 0; brake < 2; ++brake) {
        const std::pair<std::string, float> hosts[] = {{"brake", brake ? 1.0f : 0.0f}, {"taillamp", brake ? 1.0f : 0.0f}, {"timezone", float(opt.lamp_level)}};
        still_registers[size_t(brake)] = mdls::still_registers(script, hosts);
    }
    mdls::RegisterReads reads;
    try {
        reads = mdls::register_reads(body, 0, true);
    } catch (const std::exception&) {
    }
    // The wheels the body draws: each where its program calls callback 11 + wheel, in the program's matrix there (the
    // three-wheelers leave the front right out; the Daimler draws its front axle as wheel 0, moved to the middle).
    // A body that calls none of them has all four.
    bool any_wheel = false;
    for (u16 w = 0; w < 4; ++w) any_wheel |= reads.callbacks.count(u16(11 + w)) != 0;
    for (u16 w = 0; w < 4 && any_wheel; ++w) {
        const auto it = reads.callbacks.find(u16(11 + w));
        wheel_drawn_[w] = it != reads.callbacks.end();
        if (wheel_drawn_[w]) wheel_program_[w] = Mat4::from(it->second); // (row vectors: the same order as Mat4's columns)
    }
    // (Without a script only the car's own values move parts: the car value callbacks' weights (the 787B's wiper, mud flaps,
    // rising spoilers) and the turning callbacks (steering wheels, levers).)
    if (script.empty()) {
        std::erase_if(reads.turns, [](const mdls::RegisterTurn& t) { return t.op != 0x06; });
        std::erase_if(reads.weights, [](u16 c) { return !mdls::is_car_value_cell(c); });
    }
    if (!reads.turns.empty() || !reads.weights.empty()) {
        moving_ = std::make_unique<Moving>();
        Moving& mv = *moving_;
        mv.script = script;
        mv.time_cell = script.host_cell("time"), mv.rpm_cell = script.host_cell("engineRPM"), mv.brake_cell = script.host_cell("brake");
        mv.left_cell = script.host_cell("pedalLeft"), mv.right_cell = script.host_cell("pedalRight");
        mv.taillamp_cell = script.host_cell("taillamp"), mv.timezone_cell = script.host_cell("timezone");
        mv.weights = reads.weights;
        for (const mdls::RegisterTurn& t : reads.turns) {
            Moving::Part part;
            part.op = t.op, part.cell = t.cell, part.pivot = t.pivot;
            part.pivot_inverse = inverse_affine(t.pivot);
            mv.parts.push_back(std::move(part));
        }
    }
    const auto body_levels = [&](int brake, int turned, const std::map<u16, float>& weights = {}) {
        mdls::Scene base = body_scene(brake != 0, opt.lamp_level, spoiler);
        base.morph_weights = weights;
        base.registers = still_registers[size_t(brake)];
        base.turned = turned;
        mdls::Converted converted(body, base, &shared);
        scene::Model m = build_levels(converted, 0, kLevels, 0, name, opt.frame_alpha);
        if (!far_body.empty()) {
            mdls::Scene sc = base;
            sc.outside_sets[mdls::kWheelFaceSlot] = far_set;
            gt3r::gtm1::Options o = car_options(opt.frame_alpha);
            o.node = 0;
            o.run.lod = 2;
            scene::Model far = mdls::Converted(far_body, sc, &shared).build(o, name);
            for (scene::Mesh& mesh : far.meshes) mesh.lod = 2;
            gt3r::course::append_model(m, std::move(far));
        }
        carry_livery(m);
        return m;
    };
    const ModCarBody* mod = opt.mod_body.get();
    std::optional<scene::Model> own;
    std::vector<SpeedPose> poses;
    if (mod && mod->glb) try {
            own = own_body(*mod, spec, name, opt.generate_mod_lods, spoiler, poses);
            moving_.reset(); // (the model's moving parts are its body's)
            if (!poses.empty()) {
                moving_ = std::make_unique<Moving>();
                for (const auto& pose : poses) moving_->weights.push_back(mdls::kSpeedPartCell + pose.slot);
            }
            own_body_ = true;
        } catch (const std::exception& e) {
            LOG_WARN("Car %s: its body of its own (%s): %s; the model's is drawn", name.c_str(), mod->glb_path.c_str(), e.what());
        }
    // A mod .glb body uses shader lamp_emission rather than a second baked mesh for brake lamps,
    // so uploading only body_[0] avoids duplicating its geometry and textures in GPU memory.
    for (int brake = 0; brake < (own ? 1 : 2); ++brake) {
        // With turned parts: the body without them, and each part alone.
        const int turned = moving_ && !moving_->parts.empty() ? -1 : -2;
        scene::Model m = own ? std::move(*own) : body_levels(brake, turned);
        if (!own && mod && mod->fit) gt3r::fit_body(m, *mod->fit);
        if (moving_ && !moving_->weights.empty()) {
            std::vector<scene::Model> ends;
            if (own) {
                for (auto& pose : poses) ends.push_back(std::move(pose.model));
            } else {
                for (u16 w : moving_->weights) {
                    ends.push_back(body_levels(brake, turned, {{w, 1.0f}}));
                    if (mod && mod->fit) gt3r::fit_body(ends.back(), *mod->fit);
                }
            }
            split_band(m, ends, moving_->band[size_t(brake)]);
        }
        if (moving_)
            for (Moving::Part& part : moving_->parts) {
                scene::Model pm = body_levels(brake, int(part.cell));
                if (mod && mod->fit) gt3r::fit_body(pm, *mod->fit);
                to_gpu(part.gpu[size_t(brake)], std::move(pm));
            }
        if (m.meshes.empty()) throw FormatError("The car's body has nothing to draw.");
        if (brake == 0) {
            m.compute_bounds();
            min_ = {m.bounds_min[0], m.bounds_min[1], m.bounds_min[2]};
            max_ = {m.bounds_max[0], m.bounds_max[1], m.bounds_max[2]};
            std::array<size_t, 4> triangles{};
            for (const scene::Mesh& mesh : m.meshes) {
                lods_ = std::max(lods_, mesh.lod + 1);
                if (mesh.lod >= 0 && mesh.lod < int(triangles.size())) triangles[size_t(mesh.lod)] += mesh.indices.size() / 3;
            }
            if (own) far_wheel_face_ = false; // a mod .glb does not bake wheels into LOD 2
            for (size_t l = 0; l < triangles.size(); ++l)
                body_shown_[l] = own ? (triangles[l] > 0) : draws_body(int(triangles[l]), int(triangles[0]));
            const int occluder_lod = (own && triangles[0] > 20000 && triangles[1] > 0) ? 1 : 0;
            occluder_.add(m, occluder_lod);
            occluder_.build();
            // The car's caster in the shadow maps of the optional lighting (BodyItems::caster): one mesh, drawn in one call,
            // of the most detailed level's triangles: the body, its windows (kGlass), wing, fenders and diffuser,
            // without the thin parts (whip antennas, wires, mirror stalks, wing stays) that would cast long spikes.
            {
                auto vpos = [](const scene::Mesh& mesh, u32 idx) -> render::Vec3 {
                    const scene::Vertex& v = mesh.vertices[idx];
                    const auto& t = mesh.transform;
                    return {t[0] * v.pos[0] + t[4] * v.pos[1] + t[8] * v.pos[2] + t[12],
                            t[1] * v.pos[0] + t[5] * v.pos[1] + t[9] * v.pos[2] + t[13],
                            t[2] * v.pos[0] + t[6] * v.pos[1] + t[10] * v.pos[2] + t[14]};
                };
                // A triangle's mean texture alpha at 7 points (its corners, its edges' middles, its center): low on the
                // alpha-tested cards antennas and decals are drawn on, high on the bodywork and tinted glass.
                auto tri_alpha_avg = [&](const scene::Primitive& p, const scene::Mesh& mesh, u32 i0, u32 i1, u32 i2) -> float {
                    if (p.texture < 0 || size_t(p.texture) >= m.textures.size()) return 1.0f;
                    const scene::Texture& t = m.textures[size_t(p.texture)];
                    if (!t.width || !t.height || t.rgba.size() < size_t(t.width) * t.height) return 1.0f;
                    const scene::Vertex& v0 = mesh.vertices[i0];
                    const scene::Vertex& v1 = mesh.vertices[i1];
                    const scene::Vertex& v2 = mesh.vertices[i2];
                    auto sample_a = [&](float u, float v) -> float {
                        const float su = t.clamp_u ? std::clamp(u, 0.0f, 1.0f) : u - std::floor(u);
                        const float sv = t.clamp_v ? std::clamp(v, 0.0f, 1.0f) : v - std::floor(v);
                        const u32 tx = u32(std::clamp(su * float(t.width), 0.0f, float(t.width - 1)));
                        const u32 ty = u32(std::clamp(sv * float(t.height), 0.0f, float(t.height - 1)));
                        return float(t.rgba[size_t(ty) * t.width + tx] >> 24) * (1.0f / 255.0f);
                    };
                    static constexpr float kW[7][3] = {
                        {1, 0, 0}, {0, 1, 0}, {0, 0, 1},
                        {0.5f, 0.5f, 0}, {0, 0.5f, 0.5f}, {0.5f, 0, 0.5f},
                        {1.0f / 3.0f, 1.0f / 3.0f, 1.0f / 3.0f}};
                    float sum = 0.0f;
                    for (const auto& w : kW) {
                        const float u = w[0] * v0.uv[0] + w[1] * v1.uv[0] + w[2] * v2.uv[0];
                        const float v = w[0] * v0.uv[1] + w[1] * v1.uv[1] + w[2] * v2.uv[1];
                        sum += sample_a(u, v);
                    }
                    return sum * (1.0f / 7.0f);
                };
                // The top of the solid roof or wing: the highest opaque triangle at least 6 cm across its longest edge
                // (alpha-tested ones with a mean alpha of 0.45 or more).
                float solid_roof_y = 0.0f;
                for (const scene::Mesh& mesh : m.meshes) {
                    if (mesh.lod != 0) continue;
                    for (const scene::Primitive& p : mesh.primitives) {
                        if (p.flags & (scene::kAdditive | scene::kAlphaOnly | scene::kMultiplyDest | scene::kDepthOnly)) continue;
                        const bool is_opaque = !(p.flags & (scene::kAlphaBlend | scene::kNoDepthWrite));
                        if (!is_opaque) continue;
                        const u32 end = std::min(p.first_index + p.index_count, u32(mesh.indices.size()));
                        for (u32 k = p.first_index; k + 2 < end; k += 3) {
                            const u32 i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
                            const render::Vec3 a = vpos(mesh, i0), b = vpos(mesh, i1), c = vpos(mesh, i2);
                            const float e0 = render::length(b - a), e1 = render::length(c - b), e2 = render::length(a - c);
                            const float emax = std::max({e0, e1, e2});
                            if (emax < 1e-4f) continue;
                            const float h_perp = render::length(render::cross(b - a, c - a)) / emax;
                            if (h_perp >= 0.06f) {
                                if ((p.flags & scene::kAlphaTest) && tri_alpha_avg(p, mesh, i0, i1, i2) < 0.45f) continue;
                                solid_roof_y = std::max({solid_roof_y, a.y, b.y, c.y});
                            }
                        }
                    }
                }
                // The candidates: the body, the windows and the wings, less the alpha-tested cards, the antennas and
                // the thin wires and stays.
                struct CandTri {
                    render::Vec3 v[3];
                };
                std::vector<CandTri> cands;
                cands.reserve(8192);
                size_t stripped_wire = 0;
                float body_min_z = 1e9f, body_max_z = -1e9f;
                for (const scene::Mesh& mesh : m.meshes) {
                    if (mesh.lod != 0) continue;
                    for (const scene::Primitive& p : mesh.primitives) {
                        if (p.flags & (scene::kAdditive | scene::kAlphaOnly | scene::kMultiplyDest | scene::kDepthOnly)) continue;
                        const bool is_blend = (p.flags & (scene::kAlphaBlend | scene::kNoDepthWrite)) != 0;
                        const bool is_glass = (p.flags & scene::kGlass) != 0;
                        const u32 end = std::min(p.first_index + p.index_count, u32(mesh.indices.size()));
                        for (u32 k = p.first_index; k + 2 < end; k += 3) {
                            const u32 i0 = mesh.indices[k], i1 = mesh.indices[k + 1], i2 = mesh.indices[k + 2];
                            const render::Vec3 a = vpos(mesh, i0), b = vpos(mesh, i1), c = vpos(mesh, i2);
                            const float e0 = render::length(b - a), e1 = render::length(c - b), e2 = render::length(a - c);
                            const float emax = std::max({e0, e1, e2});
                            if (emax < 1e-4f) continue;
                            const float h_perp = render::length(render::cross(b - a, c - a)) / emax;
                            const float max_y = std::max({a.y, b.y, c.y});
                            // Alpha-tested cards that are mostly transparent (mean alpha under 0.4), such as antennas.
                            if (!is_blend && (p.flags & scene::kAlphaTest) && tri_alpha_avg(p, mesh, i0, i1, i2) < 0.40f) {
                                ++stripped_wire;
                                continue;
                            }
                            // Blended primitives not marked as glass (tinted windows): the panes higher than 0.35 m, 3.5 cm
                            // across or more and not nearly transparent, so the cabin's shadow has no holes; small decals not.
                            if (is_blend && !is_glass) {
                                if (max_y < 0.35f || h_perp < 0.035f) continue;
                                if (tri_alpha_avg(p, mesh, i0, i1, i2) < 0.12f) continue;
                            }
                            // Left out: what reaches more than 5 cm above the roof or wing (antennas), and thin needles,
                            // wires and stays.
                            const bool above_roof = (solid_roof_y > 0.5f) && (max_y > solid_roof_y + 0.05f);
                            const bool needle = (max_y > 0.45f) && (h_perp < 0.028f) && (emax > 0.050f);
                            const bool tiny_high_bit = (max_y > 0.85f) && (h_perp < 0.018f);
                            if (above_roof || needle || tiny_high_bit) {
                                ++stripped_wire;
                                continue;
                            }
                            if (h_perp >= 0.04f && !is_blend) {
                                body_min_z = std::min({body_min_z, a.z, b.z, c.z});
                                body_max_z = std::max({body_max_z, a.z, b.z, c.z});
                            }
                            cands.push_back({{a, b, c}});
                        }
                    }
                }
                // Small parts standing apart (mirrors, door handles, wipers, antenna bases, tow hooks): the triangles are
                // joined where their corners meet on a 1/65 m grid (about 1.5 cm), and the pieces smaller than 0.38 x 0.30 x
                // 0.42 m whose top is above 0.5 m are left out. A rear wing is wider than that and stays.
                std::vector<uint8_t> keep(cands.size(), 1);
                size_t stripped_comp = 0, stripped_mirror = 0;
                if (!cands.empty()) {
                    struct Key {
                        int x, y, z;
                        bool operator==(const Key&) const = default;
                    };
                    struct KeyHash {
                        size_t operator()(const Key& k) const noexcept {
                            return size_t(k.x) * 73856093u ^ size_t(k.y) * 19349663u ^ size_t(k.z) * 83492791u;
                        }
                    };
                    std::unordered_map<Key, uint32_t, KeyHash> vmap;
                    vmap.reserve(cands.size() * 2);
                    std::vector<uint32_t> parent(cands.size());
                    for (uint32_t i = 0; i < cands.size(); ++i) parent[i] = i;
                    auto find_r = [&](uint32_t x) {
                        while (parent[x] != x) x = parent[x] = parent[parent[x]];
                        return x;
                    };
                    auto unite = [&](uint32_t a, uint32_t b) {
                        a = find_r(a), b = find_r(b);
                        if (a != b) parent[a] = b;
                    };
                    for (uint32_t i = 0; i < cands.size(); ++i) {
                        for (int j = 0; j < 3; ++j) {
                            const render::Vec3& p = cands[i].v[j];
                            Key key{int(std::lround(p.x * 65.0f)), int(std::lround(p.y * 65.0f)), int(std::lround(p.z * 65.0f))};
                            auto [it, ins] = vmap.emplace(key, i);
                            if (!ins) unite(i, it->second);
                        }
                    }
                    struct CompBox {
                        float minx = 1e9f, maxx = -1e9f, miny = 1e9f, maxy = -1e9f, minz = 1e9f, maxz = -1e9f;
                    };
                    std::unordered_map<uint32_t, CompBox> boxes;
                    for (uint32_t i = 0; i < cands.size(); ++i) {
                        CompBox& b = boxes[find_r(i)];
                        for (int j = 0; j < 3; ++j) {
                            const render::Vec3& p = cands[i].v[j];
                            b.minx = std::min(b.minx, p.x), b.maxx = std::max(b.maxx, p.x);
                            b.miny = std::min(b.miny, p.y), b.maxy = std::max(b.maxy, p.y);
                            b.minz = std::min(b.minz, p.z), b.maxz = std::max(b.maxz, p.z);
                        }
                    }
                    for (uint32_t i = 0; i < cands.size(); ++i) {
                        const CompBox& b = boxes[find_r(i)];
                        const float dx = b.maxx - b.minx, dy = b.maxy - b.miny, dz = b.maxz - b.minz;
                        const bool small_appendage = (dx < 0.38f && dy < 0.30f && dz < 0.42f && b.maxy > 0.50f);
                        if (small_appendage) {
                            keep[i] = 0;
                            ++stripped_comp;
                        }
                    }
                    // Mirrors joined to the body: above the beltline (0.58 of the roof's height, at least 0.72 m) the cabin
                    // narrows smoothly, so a triangle there reaching more than 4.5 cm past its slice's smoothed width (24
                    // slices along the car) is a mirror.
                    const float z_len = body_max_z - body_min_z;
                    const float belt_y = std::max(0.58f * solid_roof_y, 0.72f);
                    if (solid_roof_y > 0.85f && z_len > 2.0f) {
                        constexpr int kSlices = 24;
                        std::array<float, kSlices> slice_w{};
                        for (uint32_t i = 0; i < cands.size(); ++i) {
                            if (!keep[i]) continue;
                            const float cy = (cands[i].v[0].y + cands[i].v[1].y + cands[i].v[2].y) * (1.0f / 3.0f);
                            if (cy < belt_y) continue;
                            const float cz = (cands[i].v[0].z + cands[i].v[1].z + cands[i].v[2].z) * (1.0f / 3.0f);
                            const int s = std::clamp(int((cz - body_min_z) / z_len * kSlices), 0, kSlices - 1);
                            const float ax = std::max({std::fabs(cands[i].v[0].x), std::fabs(cands[i].v[1].x), std::fabs(cands[i].v[2].x)});
                            slice_w[size_t(s)] = std::max(slice_w[size_t(s)], ax);
                        }
                        // The smoothed width: a slice no wider than the narrower of its neighbors one, or two, slices away.
                        std::array<float, kSlices> smooth_w = slice_w;
                        for (int s = 2; s < kSlices - 2; ++s) {
                            const float nb = std::max(std::min(slice_w[size_t(s - 2)], slice_w[size_t(s + 2)]),
                                                      std::min(slice_w[size_t(s - 1)], slice_w[size_t(s + 1)]));
                            if (nb > 0.35f) smooth_w[size_t(s)] = std::min(slice_w[size_t(s)], nb);
                        }
                        // Only between 18 % of the length from the nose and from the tail, clear of the wings and splitters.
                        const float z_lo = body_min_z + 0.18f * z_len;
                        const float z_hi = body_max_z - 0.18f * z_len;
                        for (uint32_t i = 0; i < cands.size(); ++i) {
                            if (!keep[i]) continue;
                            const float min_y = std::min({cands[i].v[0].y, cands[i].v[1].y, cands[i].v[2].y});
                            const float cz = (cands[i].v[0].z + cands[i].v[1].z + cands[i].v[2].z) * (1.0f / 3.0f);
                            if (min_y < belt_y || cz < z_lo || cz > z_hi) continue;
                            const int s = std::clamp(int((cz - body_min_z) / z_len * kSlices), 0, kSlices - 1);
                            const float max_ax = std::max({std::fabs(cands[i].v[0].x), std::fabs(cands[i].v[1].x), std::fabs(cands[i].v[2].x)});
                            if (smooth_w[size_t(s)] > 0.35f && max_ax > smooth_w[size_t(s)] + 0.045f) {
                                keep[i] = 0;
                                ++stripped_mirror;
                            }
                        }
                    }
                }
                scene::Model csm_m;
                csm_m.name = name + "/csm_body";
                scene::Mesh cm;
                cm.name = "csm_body";
                cm.lod = 0;
                for (size_t i = 0; i < cands.size(); ++i) {
                    if (!keep[i]) continue;
                    const u32 base = u32(cm.vertices.size());
                    for (int j = 0; j < 3; ++j) {
                        scene::Vertex v{};
                        v.pos[0] = cands[i].v[j].x, v.pos[1] = cands[i].v[j].y, v.pos[2] = cands[i].v[j].z;
                        cm.vertices.push_back(v);
                    }
                    cm.indices.push_back(base);
                    cm.indices.push_back(base + 1);
                    cm.indices.push_back(base + 2);
                }
                if (!cm.indices.empty()) {
                    scene::Primitive cp{};
                    cp.first_index = 0;
                    cp.index_count = u32(cm.indices.size());
                    cp.texture = -1;
                    cp.flags = scene::kDoubleSided;
                    cm.primitives.push_back(cp);
                    csm_m.meshes.push_back(std::move(cm));
                    csm_m.compute_bounds();
                    to_gpu(csm_body_, std::move(csm_m));
                    LOG_INFO("Car %s: CSM body caster built (roof_y=%.2fm, stripped %zu wires + %zu appendages + %zu mirror tris)",
                             name.c_str(), solid_roof_y, stripped_wire, stripped_comp, stripped_mirror);
                }
            }
            if (opt.hood_profile) hood_ = hood_camera_profile(m, spec.wheelbase);
            if (!opt.showroom_car.empty()) build_rim_cover(m, occluder_lod); // (the rims the body hides: rim_hidden)
        }
        // The band: a model of its own (the body's pictures it draws with), drawn at rest without a Motion.
        if (moving_ && !moving_->band[size_t(brake)].meshes.empty()) {
            Moving::Band& band = moving_->band[size_t(brake)];
            scene::Model bm;
            bm.name = name + "/band";
            bm.textures = m.textures;
            bm.meshes = band.meshes;
            weigh_reflections(bm, reflection_by_draw_, reflection_c0_, reflection_c1_);
            share_textures(bm);
            band.meshes = bm.meshes;
            to_gpu(band.gpu, std::move(bm), true);
        }
        to_gpu(body_[size_t(brake)], std::move(m));
    }
    if (moving_) {
        // The parts at rest: the still registers' turns (the steering wheel straight, the lever as made).
        mdls::ScriptState st(moving_->script);
        st.registers = still_registers[0];
        moving_->still_turns = part_matrices(st, MotionInput{});
    }
    // The brake parts: the shapes the body's program draws in each wheel's frame.
    for (u16 w = 0; w < 4; ++w) {
        mdls::Scene sc = body_scene(false, opt.lamp_level);
        sc.callback_values[u16(11 + w)] = 0;
        sc.only_inside = 11 + w;
        mdls::Converted parts(body, sc, &shared);
        scene::Model m = build_levels(parts, 0, kLevels, 0, name + "/brake", opt.frame_alpha);
        // The disc's glow: the added shapes among them, which the program draws under the colour scale
        // (1, 1, 1, glow) callback 11 + w sets (0x453798); an item of its own whose alpha is the glow.
        scene::Model glow = m;
        bool any = false, any_glow = false;
        for (scene::Mesh& mesh : m.meshes) {
            std::erase_if(mesh.primitives, [](const scene::Primitive& p) { return (p.flags & scene::kAdditive) != 0; });
            any |= !mesh.primitives.empty();
        }
        for (scene::Mesh& mesh : glow.meshes) {
            std::erase_if(mesh.primitives, [](const scene::Primitive& p) { return (p.flags & scene::kAdditive) == 0; });
            any_glow |= !mesh.primitives.empty();
        }
        if (any) to_gpu(brakes_[w], std::move(m));
        if (any_glow) to_gpu(glows_[w], std::move(glow));
    }
    // The suspension links' parts: the shapes the body's program draws under callback 20 + link.
    links_ = car::suspension_links(file, c);
    {
        const car::TireTops tops = car::tire_tops(file, c);
        for (int a = 0; a < 2; ++a) spec_.tire_top[a] = tops.top[a];
    }
    link_parts_.resize(links_.size());
    for (size_t k = 0; k < links_.size(); ++k) {
        mdls::Scene sc = body_scene(false, opt.lamp_level);
        sc.callback_values[u16(20 + k)] = 0;
        sc.only_inside = int(20 + k);
        mdls::Converted parts(body, sc, &shared);
        scene::Model m = build_levels(parts, 0, kLevels, 0, name + "/link", opt.frame_alpha);
        bool any = false;
        for (const scene::Mesh& mesh : m.meshes) any |= !mesh.indices.empty();
        if (any) to_gpu(link_parts_[k], std::move(m));
    }
    // A mod car's tire pictures ([model] tire), read here, on the thread that builds the model.
    // (each axle's, still and turning)
    std::array<std::array<std::shared_ptr<const scene::Texture>, 2>, 2> mod_tire{};
    if (mod) mod_tire = {mod->tire_pictures(0), mod->tire_pictures(1)};
    // Wheels and tires, still and turning. Both sets are in units of the rim's radius, modelled
    // as a left wheel with the outer face at x = 0.
    if (axle_models(0) || axle_models(1)) {
        std::map<u32, mdls::Converted> tires;                                                   // by the set's place in the file
        std::array<std::array<std::optional<mdls::Converted>, 2 * kWheelLevels>, 2> wheels; // by the axle's set, level and turning
        for (u32 w = 0; w < 4; ++w) {
            const int axle = int(w / 2), side = int(w & 1);
            if (w >= axle_models(axle)) continue;
            const GlbWheelSet* const fitted = axle_rim[size_t(axle)];
            const GlbWheelSet* const blur = axle_blur[size_t(axle)];
            const ByteSpan set = axle_set[size_t(axle)];
            const size_t own_set = opt.own_rear_wheel && axle == 1 ? 1 : 0;
            const u32 tire_at = c.tire[axle] ? c.tire[axle] : c.tire[0];
            // The tire, still and turning, and the wheel's levels with each face set.
            std::array<std::optional<scene::Model>, 2> tire_of;
            std::array<std::array<scene::Model, kWheelLevels>, 2> wheel_of;
            for (int turning = 0; turning < 2; ++turning) {
                if (tire_at) {
                    const ByteSpan tire_set = file.subspan(tire_at);
                    const mdls::Header th = mdls::read_header(tire_set);
                    mdls::Scene ts;
                    ts.resolve_callbacks = true;
                    // The turning tire is the set's second list of pictures.
                    mdls::Converted& converted = tires.try_emplace(tire_at, tire_set, ts, &shared).first->second;
                    scene::Model tire = build_levels(converted, th.models > u32(side) ? side : 0, kWheelLevels, th.texture_lists > 1 ? turning : 0, "tire", opt.frame_alpha);
                    wear_tire_picture(tire, mod_tire[size_t(axle)][size_t(turning)].get());
                    reshape_tire(tire, spec.tire_width[axle], spec.rim_radius[axle], spec.tire_radius[axle]);
                    tire_of[size_t(turning)] = std::move(tire);
                }
                // The face is drawn through outside slot 2: the still picture the level asks for or the
                // one after it, the turning one (sets 3 / 4 for the nearest level, 5 / 6, 7 / 8; on a set
                // with 15, the rear wheels' 9 / 10, 11 / 12, 13 / 14).
                for (int lod = 0; lod < kWheelLevels; ++lod) {
                    mdls::Scene ws;
                    ws.resolve_callbacks = true;
                    ws.outside_sets[mdls::kWheelFaceSlot] = mdls::kWheelFaceSet + 2 * lod + turning;
                    ws.wheel_face = turning; // the set the level asks for (the rear wheels' own on some sets)
                    std::optional<mdls::Converted>& converted = wheels[own_set][size_t(2 * lod + turning)];
                    if (!fitted && !converted) converted.emplace(set, ws, &shared);
                    gt3r::gtm1::Options o = car_options(opt.frame_alpha);
                    o.node = int(w);
                    o.run.lod = lod;
                    scene::Model wheel = fitted ? (turning && blur ? blur->rim[w] : fitted->rim[w]) : converted->build(o, "wheel");
                    for (scene::Mesh& mesh : wheel.meshes) mesh.lod = lod;
                    if (fitted ? (turning && blur ? blur->mirror[w] : fitted->mirror[w]) : is_mirror_model(set, w)) mirror_z(wheel);
                    if (opt.clamp_rim_highlights) clamp_rim_highlights(wheel);
                    wheel_of[size_t(turning)][size_t(lod)] = std::move(wheel);
                }
            }
            const auto upload = [&](std::unique_ptr<render::GpuModel>& to, scene::Model& m) {
                std::erase_if(m.meshes, [](const scene::Mesh& mesh) { return mesh.primitives.empty(); });
                bool any = false;
                for (const scene::Mesh& mesh : m.meshes) any |= !mesh.indices.empty();
                scale_wheel_normals(m, spec.rim_radius[axle]);
                if (any) to_gpu(to, std::move(m));
            };
            // The still wheel's face: the primitives whose picture the turning face set changes (the game smears the
            // picture slot 2 binds, 0x453BB0). A fitted rim's face is found by its pictures instead (below).
            std::array<scene::Model, kWheelLevels> unfaced, face;
            bool faced = false;
            if (fitted_rim) {
                // A fitted rim: the primitives whose picture turned about its middle is the rim turned about the axle
                // (rim_face_picture: shapes of revolution mapped round the picture's middle, not an atlas). The others,
                // and a rim with none, keep its turning rim past 5 degrees.
                for (int lod = 0; lod < kWheelLevels; ++lod) {
                    const scene::Model& a = wheel_of[0][size_t(lod)];
                    unfaced[size_t(lod)] = a, face[size_t(lod)] = a;
                    float width = 0;
                    for (size_t j = 0; j < a.meshes.size(); ++j) {
                        std::vector<scene::Primitive> kept, faces;
                        for (const scene::Primitive& pr : a.meshes[j].primitives) {
                            const bool flat = rim_face_picture(a.meshes[j], pr) && size_t(pr.texture) < a.textures.size();
                            (flat ? faces : kept).push_back(pr);
                            if (flat) width = std::max(width, float(a.textures[size_t(pr.texture)].width));
                        }
                        faced |= !faces.empty();
                        unfaced[size_t(lod)].meshes[j].primitives = std::move(kept);
                        face[size_t(lod)].meshes[j].primitives = std::move(faces);
                    }
                    face_blur_lod_[w][size_t(lod)] = gt3r::race::rim_blur_lod(u32(width));
                }
            } else
                for (int lod = 0; lod < kWheelLevels; ++lod) {
                    const scene::Model& a = wheel_of[0][size_t(lod)];
                    const scene::Model& b = wheel_of[1][size_t(lod)];
                    unfaced[size_t(lod)] = a, face[size_t(lod)] = a;
                    for (scene::Mesh& mesh : face[size_t(lod)].meshes) mesh.primitives.clear();
                    if (a.meshes.size() != b.meshes.size()) continue;
                    float width = 0;
                    for (size_t j = 0; j < a.meshes.size(); ++j) {
                        const std::vector<scene::Primitive>& pa = a.meshes[j].primitives;
                        const std::vector<scene::Primitive>& pb = b.meshes[j].primitives;
                        if (pa.size() != pb.size()) continue;
                        std::vector<scene::Primitive> kept, faces;
                        for (size_t k = 0; k < pa.size(); ++k) {
                            const int ta = pa[k].texture, tb = pb[k].texture;
                            const bool differs = ta >= 0 && tb >= 0 && size_t(ta) < a.textures.size() && size_t(tb) < b.textures.size() &&
                                                 !(a.textures[size_t(ta)].width == b.textures[size_t(tb)].width &&
                                                   a.textures[size_t(ta)].height == b.textures[size_t(tb)].height &&
                                                   a.textures[size_t(ta)].rgba == b.textures[size_t(tb)].rgba);
                            (differs ? faces : kept).push_back(pa[k]);
                            if (differs) width = std::max(width, float(a.textures[size_t(ta)].width));
                        }
                        if (faces.empty()) continue;
                        unfaced[size_t(lod)].meshes[j].primitives = std::move(kept);
                        face[size_t(lod)].meshes[j].primitives = std::move(faces);
                        faced = true;
                    }
                    face_blur_lod_[w][size_t(lod)] = gt3r::race::rim_blur_lod(u32(width));
                }
            for (int turning = 0; turning < 2; ++turning) {
                scene::Model both, spun;
                both.name = spun.name = name + "/wheel";
                if (tire_of[size_t(turning)]) {
                    if (faced) gt3r::course::append_model(spun, scene::Model(*tire_of[size_t(turning)]));
                    gt3r::course::append_model(both, std::move(*tire_of[size_t(turning)]));
                }
                for (int lod = 0; lod < kWheelLevels; ++lod) {
                    if (faced) gt3r::course::append_model(spun, scene::Model(unfaced[size_t(lod)]));
                    gt3r::course::append_model(both, std::move(wheel_of[size_t(turning)][size_t(lod)]));
                }
                upload(wheels_[w][size_t(turning)], both);
                if (faced) upload(wheels_unfaced_[w][size_t(turning)], spun);
            }
            if (faced) {
                scene::Model faces;
                faces.name = name + "/wheel face";
                for (int lod = 0; lod < kWheelLevels; ++lod) gt3r::course::append_model(faces, std::move(face[size_t(lod)]));
                upload(faces_[w], faces);
            }
        }
    }
    // Showroom wheels (ours): the nearest level's tire and wheel from the showroom model, in the same units and place.
    if ((axle_models(0) || axle_models(1)) && car::CarFile::is_car(opt.showroom_car)) try {
            const Bytes menu_painted = car::painted_file(opt.showroom_car, {}, opt.paint);
            const ByteSpan menu = menu_painted;
            const car::CarFile mc = car::CarFile::parse(menu);
            // Each axle's (the rear's when it has its own, Options::own_rear_wheel): a fitted wheel's showroom file, else the
            // race's; the car's own: the showroom model's wheel set.
            struct Near {
                std::optional<GlbWheelSet> menu_rim;
                const GlbWheelSet* rim = nullptr;
                ByteSpan set;
                u32 models = 0;
                bool menu_set = false, race_texture = false;
                std::optional<mdls::Converted> wheels;
            };
            std::array<Near, 2> nears;
            for (size_t a = 0; a < (opt.own_rear_wheel ? 2 : 1); ++a) {
                Near& n = nears[a];
                const ByteSpan showroom = a ? opt.showroom_wheel_rear : opt.showroom_wheel, fitted = a ? opt.wheel_rear : opt.wheel;
                n.menu_rim = glb_rim(showroom);
                n.rim = n.menu_rim ? &*n.menu_rim : axle_rim[a];
                n.set = mdls::is_mdls(showroom) ? showroom : fitted.empty() && mc.wheel ? menu.subspan(mc.wheel) : axle_set[a];
                n.models = n.rim ? 4 : n.set.empty() ? 0 : mdls::read_header(n.set).models;
                // (the menus' rim from the disc: the showroom wheel's file or the showroom model's own set; not a mod's GLB
                // rim, whose picture is its own, nor the race's set standing in)
                n.menu_set = !n.rim && !n.set.empty() && n.set.data() != axle_set[a].data();
                n.race_texture = a ? opt.showroom_rim_race_texture_rear : opt.showroom_rim_race_texture;
                if (!n.rim && n.models) {
                    mdls::Scene ws;
                    ws.resolve_callbacks = true;
                    ws.outside_sets[mdls::kWheelFaceSlot] = mdls::kWheelFaceSet;
                    n.wheels.emplace(n.set, ws, &shared);
                }
            }
            std::map<u32, mdls::Converted> tires; // by the set's place in the file
            for (u32 w = 0; w < 4; ++w) {
                const int axle = int(w / 2), side = int(w & 1);
                Near& n = nears[opt.own_rear_wheel && axle == 1 ? 1 : 0];
                if (w >= n.models) continue;
                const GlbWheelSet* const near_rim = n.rim;
                const ByteSpan near_set = n.set, race_set = axle_set[size_t(axle)];
                const GlbWheelSet* const fitted = axle_rim[size_t(axle)];
                const bool menu_set = n.menu_set;
                const u32 tire_at = mc.tire[axle] ? mc.tire[axle] : mc.tire[0];
                scene::Model both, tire, wheel;
                both.name = name + "/showroom_wheel";
                if (tire_at) {
                    const ByteSpan tire_set = menu.subspan(tire_at);
                    const mdls::Header th = mdls::read_header(tire_set);
                    mdls::Scene ts;
                    ts.resolve_callbacks = true;
                    mdls::Converted& converted = tires.try_emplace(tire_at, tire_set, ts, &shared).first->second;
                    tire = build_levels(converted, th.models > u32(side) ? side : 0, 1, 0, "tire", opt.frame_alpha);
                    wear_tire_picture(tire, mod_tire[size_t(axle)][0].get());
                    reshape_tire(tire, spec.tire_width[axle], spec.rim_radius[axle], spec.tire_radius[axle]);
                }
                {
                    gt3r::gtm1::Options o = car_options(opt.frame_alpha);
                    o.node = int(w);
                    wheel = near_rim ? near_rim->rim[w] : n.wheels->build(o, "wheel");
                    for (scene::Mesh& mesh : wheel.meshes) mesh.lod = 0;
                    // A menus' rim whose image is lit from one side (formats/model/rim_light.h: the menus never turn their
                    // rims): that light evened out round the axle (+x), as the rim turns here; an evenly lit one is left.
                    if (menu_set)
                        if (const std::optional<double> lit = gt3r::rim_light_one_sidedness(wheel); lit && *lit > kOneSidedRim) gt3r::even_rim_light(wheel);
                    if (near_rim ? near_rim->mirror[w] : is_mirror_model(near_set, w)) mirror_z(wheel);
                    if (menu_set || opt.clamp_rim_highlights)
                        if (const int n = clamp_rim_highlights(wheel); n > 0 && w == 0)
                            LOG_INFO("Car %s: the showroom wheels' highlight layers clamped (%d)", name.c_str(), n);
                }
                // The race wheel's colors on the showroom rim (race/rim_texture_transfer.h): the same wheel's nearest level,
                // its still face, built and placed as the race's. A showroom rim from the disc, or a mod wheel's GLB showroom
                // rim when its .ini asks (race_texture = yes); the race wheel a fitted GLB rim (as the race draws it) or the
                // disc's set.
                const bool race_rim = fitted ? true : !race_set.empty() && w < mdls::read_header(race_set).models;
                if ((menu_set || (n.menu_rim && n.race_texture)) && !opt.showroom_rim_own_colors && race_rim) try {
                        scene::Model race;
                        if (fitted) {
                            race = fitted->rim[w];
                            if (fitted->mirror[w]) mirror_z(race);
                        } else {
                            mdls::Scene rs;
                            rs.resolve_callbacks = true;
                            rs.outside_sets[mdls::kWheelFaceSlot] = mdls::kWheelFaceSet;
                            rs.wheel_face = 0;
                            gt3r::gtm1::Options o = car_options(opt.frame_alpha);
                            o.node = int(w);
                            o.run.lod = 0;
                            race = mdls::build_model(race_set, o, rs, "wheel");
                            if (is_mirror_model(race_set, w)) mirror_z(race);
                        }
                        // (the tire's width in units of the rim's radius)
                        const float width = spec.rim_radius[axle] > 0 ? spec.tire_width[axle] / spec.rim_radius[axle] : 1.0f;
                        const RimTransfer t = take_race_rim_colors(wheel, race, width);
                        if (t.culled)
                            LOG_INFO("Car %s: showroom wheel %u: lined up %.0f degrees as the renderer culls (match %.2f; as modelled %.2f), %zu texels "
                                     "with the race wheel's color",
                                     name.c_str(), w, t.turn, t.culled_match, t.match, t.texels);
                        else
                            LOG_INFO("Car %s: showroom wheel %u: lined up %.0f degrees as modelled (match %.2f), %zu texels with the race wheel's color",
                                     name.c_str(), w, t.turn, t.match, t.texels);
                    } catch (const std::exception& e) {
                        LOG_WARN("Car %s: the race wheel's colors for showroom wheel %u: %s", name.c_str(), w, e.what());
                    }
                // The spin blur's filter masks: the rim's disc a little beyond its farthest vertex (half a centimetre, in
                // units of the rim's radius), with a sidewall to the tire's inner ring.
                const gt3r::race::RimDisc disc = gt3r::race::rim_disc(wheel);
                const gt3r::race::TyreRing ring = gt3r::race::tyre_inner_ring(tire);
                const float out = spec.rim_radius[axle] > 0 ? 0.005f / spec.rim_radius[axle] : 0.0f;
                gt3r::course::append_model(both, std::move(tire));
                gt3r::course::append_model(both, std::move(wheel));
                bool any = false;
                for (const scene::Mesh& mesh : both.meshes) any |= !mesh.indices.empty();
                if (!any) continue;
                to_gpu(showroom_wheels_[w], std::move(both));
                rim_discs_[w] = disc;
                if (disc.radius > 0)
                    for (int face = 0; face < 2; ++face) to_gpu(spin_masks_[w][size_t(face)], gt3r::race::spin_mask_shape(disc, ring, face == 0, out));
            }
        } catch (const std::exception& e) {
            LOG_WARN("Car %s: the showroom wheels: %s", name.c_str(), e.what());
        }
    // The shadows: model 1, the body's shape, which the race throws flat along the light, and
    // model 2, the shadow under the car (flat, at y = 0). Black shapes whose vertex alpha is
    // their strength. (A mod car's are its body car's, at its own dimensions, under a body of its own too.)
    const gt3r::BodyFit* const point_fit = mod ? mod->point_fit() : nullptr;
    mdls::Converted shadows(body, body_scene(false, 1), &shared);
    for (u32 k = 0; k < 3 && body_models > k + 1; ++k) {
        gt3r::gtm1::Options o;
        o.node = int(k + 1);
        shadow_src_[k] = shadows.build(o, name + "/shadow");
    }
    if (mod) mod->fit_shadows(shadow_src_);
    mounts_ = read_camera_mounts(file);
    if (point_fit)
        for (size_t i = 0; i < mounts_.size(); ++i) // (the chase view is no place on the body: the disc's cars have it 6 m back at nearly any length)
            if (i != size_t(DriveCamera::kChase)) mounts_[i].pos = fit_point(*point_fit, mounts_[i].pos);
    if (own) {
        // The mod's own camera places, in its body's frame (own_body's drop).
        const float ground = 0.5f * (spec.ride_height[0] + spec.ride_height[1]) + mod->lower;
        const auto put = [&](const db::ModCarCameraPlace& p, const db::ModCarCamera& c) {
            const int place = opt.spec_ii_places ? p.spec_ii : p.place;
            if (place < 0) return; // (no such view on this disc)
            if (mounts_.size() <= size_t(place)) mounts_.resize(size_t(place) + 1);
            CameraMount& m = mounts_[size_t(place)];
            const auto zoom = [](float degrees) { return 1.0f / std::tan(degrees * 0.5f * 3.14159265f / 180.0f); };
            if (m.flags == 0) m.pitch = -p.pitch, m.yaw = p.yaw, m.roll = 0, m.zoom = zoom(p.fov), m.flags = p.flags;
            if (p.steady_view) m.yaw = m.roll = 0, m.flags = p.flags;
            m.pos = {-c.pos[0], c.pos[1] - ground, -c.pos[2]};
            if (c.pitch) m.pitch = -*c.pitch;
            if (c.fov) m.zoom = zoom(*c.fov);
            if (c.yaw) m.yaw = *c.yaw;
        };
        const auto camera = [&](std::string_view name) -> const std::optional<db::ModCarCamera>& {
            size_t i = 0;
            while (name != db::kModCarCameras[i].name) ++i;
            return mod->cameras[i];
        };
        for (size_t i = 0; i < db::kModCarCameraCount; ++i) {
            const db::ModCarCameraPlace& p = db::kModCarCameras[i];
            if (mod->cameras[i]) put(p, *mod->cameras[i]);
            else if (camera("driver") && (p.place == 10 || p.place == 11)) put(p, {camera("driver")->pos, {}, {}, {}}); // (the driver's eye, looking aside)
        }
        if (opt.spec_ii_places && camera("interior")) own_interior_eye_ = mounts_[size_t(DriveCamera::kSpecInterior)].pos;
    }
    if (own && !mod->exhausts.empty()) {
        const float ground = 0.5f * (spec.ride_height[0] + spec.ride_height[1]) + mod->lower;
        for (const ModCarBody::ExhaustSpec& es : mod->exhausts) {
            ExhaustEnd e;
            e.pos = {-es.pos[0], es.pos[1] - ground, -es.pos[2]};
            render::Vec3 d{-es.dir[0], es.dir[1], -es.dir[2]};
            const float len = render::length(d);
            e.dir = len > 1e-6f ? d * (1.0f / len) : render::Vec3{0, 0, 1};
            exhausts_.push_back(e);
        }
    } else {
        exhausts_ = read_exhaust_ends(file);
        if (point_fit)
            for (ExhaustEnd& e : exhausts_) e.pos = fit_point(*point_fit, e.pos);
    }
    spark_points_ = read_spark_points(file);
    if (point_fit)
        for (render::Vec3& p : spark_points_) p = fit_point(*point_fit, p);
    if (!mod || mod->show_driver)
        build_driver(opt.cockpit.empty() ? file : opt.cockpit, opt, name, 0.5f * (spec.ride_height[0] + spec.ride_height[1]) + (mod ? mod->lower : 0.0f));
    // The lamps (info +0x18, +0x20, +0x28; car_lamps.h), a stretched body's moved as it is, a body of its own's
    // where its [lamps] puts them (each list written in place of the model's: car_lamp_list.h), in the body's frame
    // (own_body's drop). A lamp of the stock spoiler is out with a wing fitted.
    gt3r::race::LampDefs lamps = read_car_lamps(file, c.info);
    if (mod && mod->fit)
        for (auto& list : lamps)
            for (gt3r::race::LampDef& d : list) d.rec.pos = fit_point(*mod->fit, d.rec.pos), d.rec.test = fit_point(*mod->fit, d.rec.test);
    if (own && mod->lamps.any()) {
        std::vector<std::string> warnings;
        lamps = gt3r::race::resolve_lamps(mod->lamps, lamps, 0.5f * (spec.ride_height[0] + spec.ride_height[1]) + mod->lower, &warnings);
        for (const std::string& w : warnings) LOG_WARN("Car %s: %s", name.c_str(), w.c_str());
        LOG_INFO("Car %s: [lamps] %zu head, %zu tail, %zu brake", name.c_str(), lamps[0].size(), lamps[1].size(), lamps[2].size());
    }
    std::vector<gt3r::race::CarLampRecord>* const lists[3] = {&lamps_.head, &lamps_.tail, &lamps_.brake};
    for (size_t l = 0; l < 3; ++l)
        for (const gt3r::race::LampDef& d : lamps[l]) {
            if (d.spoiler && spoiler != 0) continue;
            gt3r::race::CarLampRecord r = d.rec;
            r.exponent = std::min(r.exponent, 32);
            lists[l]->push_back(r);
            lamp_colors_[l].push_back(r.rgb);
            lamp_powers_[l].push_back(float(d.rec.exponent));
            if (l == 0) lamp_flash_.push_back({d.flash, d.flash_phase});
        }
}

void CarVisual::build_driver(ByteSpan file, const Options& opt, const std::string& name, float ground) {
    const car::CarFile c = car::CarFile::parse(file);
    if (!opt.driver) return;
    const ByteSpan set = c.driver ? file.subspan(c.driver) : opt.driver_set;
    if (set.empty() || !mdls::is_mdls(set)) return;
    try {
        const CockpitBytes cockpit = read_cockpit_bytes(file);
        const posture::FigureClass cls = posture::figure_class(cockpit.kind);
        if (cls == posture::FigureClass::None) return;
        for (int seat = 0; seat < (cockpit.co_driver ? 2 : 1); ++seat) cockpits_.push_back(posture::read_posture_cockpit(file, seat == 1));
        // A mod car's own body with its driver on the other side ([model] driver, [car] driver_side): the seats moved across.
        if (const ModCarBody* mb = opt.mod_body.get(); mb && mb->driver_left) posture::seat_driver(cockpits_, *mb->driver_left);
        // Where its [model] driver_seat and steering_wheel put him.
        if (const ModCarBody* mb = opt.mod_body.get(); mb && !opt.cockpit.empty()) {
            const auto place = [&](const std::array<float, 3>& p) { return posture::V3{posture::f(-p[0]), posture::f(p[1] - ground), posture::f(-p[2])}; };
            if (mb->driver_seat) posture::move_seats(cockpits_, place(*mb->driver_seat));
            if (mb->steering_wheel) cockpits_[0].wheel = place(*mb->steering_wheel);
            if (mb->steering_wheel_radius) cockpits_[0].wheel_radius = posture::f(*mb->steering_wheel_radius);
            if (mb->steering_wheel_tilt) { // (its axis, toward the driver)
                const float a = *mb->steering_wheel_tilt * 3.14159265f / 180.0f;
                cockpits_[0].column = posture::V3{posture::f(0), posture::f(std::sin(a)), posture::f(std::cos(a))};
            }
        }
        driver_models_ = std::make_unique<DriverModels>(*ctx_, set, name, opt.frame_alpha, t_unuploaded ? &unuploaded_ : nullptr);
        moving_driver_ = cls != posture::FigureClass::Board;
        if (moving_driver_) return;
        for (const posture::Cockpit& k : cockpits_) {
            still_.push_back(std::make_unique<DriverFigure>(*driver_models_));
            still_.back()->pose(posture::still_posture(k));
        }
    } catch (const std::exception& e) {
        LOG_WARN("Car %s: driver: %s", name.c_str(), e.what());
        still_.clear();
        driver_models_.reset();
        moving_driver_ = false;
    }
}

bool CarVisual::driver_shows(const CarState& s, const render::Vec3& eye, const LodView* view) const {
    const render::Vec3 at = v3(s.position) - eye;
    // From a mod body's own interior place a still driver would be in the way: the figure sits where the body car's does.
    if (own_interior_eye_ && !moving_driver_) {
        // (measured from the body's origin, where DriveCamera::pose puts the place)
        const Mat4 body = body_matrix(s);
        const render::Vec3 e = eye - render::Vec3{body.at(0, 3), body.at(1, 3), body.at(2, 3)};
        const render::Vec3 d = render::Vec3{render::dot(e, v3(s.right)), render::dot(e, v3(s.up)), -render::dot(e, v3(s.forward))} - *own_interior_eye_;
        if (render::length(d) < 0.15f) return false;
    }
    const float depth = std::max(view && view->k > 0 ? render::dot(at, view->forward) : render::length(at), 0.0001f);
    const float k = view && view->k > 0 ? view->k : 721.2f; // (the chase view's)
    return k / depth / 420.0f >= 0.025f;
}

namespace {
// The flashing patterns (0x391778 fills them once into 0x844348): a period, flashes in it, the time from one to the next, a
// flash's length (seconds). Pattern 1 one flash of 0.25 s every 0.4 s; pattern 2 five of 0.05 s, 0.05 s apart, every 0.9 s.
struct FlashPattern {
    float period;
    int count;
    float interval, length;
};
constexpr FlashPattern kFlashPatterns[2] = {{0.4f, 1, 0.5f, 0.25f}, {0.9f, 5, 0.05f, 0.05f}};
// A pattern's strength at its time `t` and a lamp's `phase` (0x3916E0): wrapped once by the period, 0 after the pattern's
// flashes or between them, inside a flash 1 - x^2 for x from -1 to 1 over its length.
float flash_strength(const FlashPattern& p, float t, float phase) {
    t += phase;
    if (p.period < t) t -= p.period;
    const int k = int(t / p.interval);
    if (k >= p.count) return 0;
    t -= float(k) * p.interval;
    if (p.length < t) return 0;
    const float x = t / (p.length * 0.5f) - 1;
    return 1 - x * x;
}
} // namespace

void CarVisual::set_lamp_strengths(float head, float brake, float tail) {
    // The glow's color is the course's lamp color times the lamp's own (record +0x54) times the list's strength (RaceCarModel::vf36
    // 0x3911D0: Env0 +0x1794 the lights, +0x1798 the brake lamps, +0x179C the tail lamps).
    std::vector<gt3r::race::CarLampRecord>* const lists[3] = {&lamps_.head, &lamps_.tail, &lamps_.brake};
    const float k[3] = {head, tail, brake};
    for (size_t l = 0; l < 3; ++l)
        for (size_t i = 0; i < lists[l]->size() && i < lamp_colors_[l].size(); ++i)
            for (int c = 0; c < 3; ++c) (*lists[l])[i].rgb[size_t(c)] = lamp_colors_[l][i][size_t(c)] * k[l];
}

void CarVisual::set_lamp_type_factor(float factor) {
    // The directional factor's power: the record's (+0x60) x the course's (Env0 +0x17A0, 0 read as 1: 0x397C38), rounded as the EE
    // does (+ 0.5, toward zero), at most 32; a negative one is no directional factor (0x3B8460).
    std::vector<gt3r::race::CarLampRecord>* const lists[3] = {&lamps_.head, &lamps_.tail, &lamps_.brake};
    for (size_t l = 0; l < 3; ++l)
        for (size_t i = 0; i < lists[l]->size() && i < lamp_powers_[l].size(); ++i) (*lists[l])[i].exponent = lamp_power(lamp_powers_[l][i], factor);
}

int lamp_power(float power, float factor) {
    if (factor == 0) factor = 1;
    const float e = power * factor;
    return e < 0 ? 0 : std::min(int(e + 0.5f), 32);
}

CarVisual::~CarVisual() = default;

std::unique_ptr<CarVisual> CarVisual::make_unuploaded(render::GpuContext& ctx, ByteSpan file, ByteSpan pat, const CarSpec& spec, const Options& opt,
                                                      const std::string& name) {
    struct Flag {
        Flag() { t_unuploaded = true; }
        ~Flag() { t_unuploaded = false; }
    } flag;
    return std::make_unique<CarVisual>(ctx, file, pat, spec, opt, name);
}

void CarVisual::to_gpu(std::unique_ptr<render::GpuModel>& slot, scene::Model m, bool prepared) {
    if (!prepared) {
        weigh_reflections(m, reflection_by_draw_, reflection_c0_, reflection_c1_);
        share_textures(m);
    }
    if (t_unuploaded) unuploaded_.emplace_back(&slot, render::GpuModel::prepare(*ctx_, m));
    else slot = std::make_unique<render::GpuModel>(*ctx_, m);
}

void CarVisual::streak_lamps(float brake_ramp, bool braking, std::vector<StreakLamp>& out) const {
    out.clear();
    if (lamp_level_ == 0) return;
    auto add = [&](const gt3r::race::CarLampRecord& r, const std::array<float, 3>& rgb, float strength) {
        StreakLamp l;
        l.pos = r.pos, l.into = r.view_axis, l.size = r.a, l.rgb = rgb, l.strength = strength;
        out.push_back(l);
    };
    for (size_t i = 0; i < lamps_.head.size() && i < lamp_colors_[0].size(); ++i) {
        float k = 1;
        if (i < lamp_flash_.size())
            if (const auto [pattern, phase] = lamp_flash_[i]; pattern >= 1 && pattern <= 2)
                k = flash_strength(kFlashPatterns[pattern - 1], flash_time_[size_t(pattern - 1)], phase);
        add(lamps_.head[i], lamp_colors_[0][i], k);
    }
    if (brake_ramp > 0)
        for (size_t i = 0; i < lamps_.brake.size() && i < lamp_colors_[2].size(); ++i) {
            const gt3r::race::CarLampRecord& r = lamps_.brake[i];
            if (r.fade) add(r, lamp_colors_[2][i], brake_ramp);
            else if (braking) add(r, lamp_colors_[2][i], 1);
        }
    for (size_t i = 0; i < lamps_.tail.size() && i < lamp_colors_[1].size(); ++i) add(lamps_.tail[i], lamp_colors_[1][i], 0.3f);
}

void CarVisual::restart_animation() { flash_time_ = {}; }

void CarVisual::animate(float seconds) {
    // The flashing lamps' patterns (RaceCarModel::vf3 0x390DD8: each pattern's time a frame on, wrapped by its period), and
    // their lamps' strengths (vf36: the pattern's, in place of the course's for the lit list).
    if (lamp_flash_.empty()) return;
    for (size_t k = 0; k < 2; ++k) {
        flash_time_[k] += seconds;
        if (kFlashPatterns[k].period < flash_time_[k]) flash_time_[k] -= kFlashPatterns[k].period;
    }
    for (size_t i = 0; i < lamp_flash_.size() && i < lamps_.head.size() && i < lamp_colors_[0].size(); ++i) {
        const auto [pattern, phase] = lamp_flash_[i];
        if (pattern < 1 || pattern > 2) continue;
        const float k = flash_strength(kFlashPatterns[pattern - 1], flash_time_[size_t(pattern - 1)], phase);
        for (int c = 0; c < 3; ++c) lamps_.head[i].rgb[size_t(c)] = lamp_colors_[0][i][size_t(c)] * k;
    }
}

std::unique_ptr<CarVisual::Motion> CarVisual::make_motion() const {
    if (!moving_) return nullptr;
    auto m = std::make_unique<Motion>();
    restart_motion(*m);
    return m;
}

void CarVisual::restart_motion(Motion& m) const {
    if (!moving_) return;
    m.state = mdls::ScriptState(moving_->script);
    m.time_ms = 0;
    for (const mdls::Script::Entries& e : moving_->script.models)
        if (e.setup >= 0) mdls::run_script(moving_->script, e.setup, m.state);
    m.turns = moving_->still_turns;
    m.shown.assign(moving_->weights.size(), 0.0f);
    for (auto& band : m.band) band.reset();
}

// Each turned part's matrix in the model's frame from the registers: the shapes as decoded stand where the program's matrix
// put them without the turn; taken back into the frame the turn is made in (its matrix there), turned, and put back.
std::vector<render::Mat4> CarVisual::part_matrices(const mdls::ScriptState& st, const MotionInput& in) const {
    std::vector<render::Mat4> out;
    const auto f = [&](u32 cell) { return st.register_f(cell); };
    for (const Moving::Part& part : moving_->parts) {
        const u32 c = part.cell;
        std::array<float, 16> r{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        switch (part.op) {
        case 0x48: r = mdls::register_turn(f(c), f(c + 1), f(c + 2), f(c + 3)); break;
        case 0x49: r = mdls::register_turn(f(c), 1, 0, 0); break;
        case 0x4A: r = mdls::register_turn(f(c), 0, 1, 0); break;
        case 0x4B: r = mdls::register_turn(f(c), 0, 0, 1); break;
        case 0x45: r[12] = f(c), r[13] = f(c + 1), r[14] = f(c + 2); break;
        case 0x46: r[0] = f(c), r[5] = f(c + 1), r[10] = f(c + 2); break;
        case 0x44:
            for (u32 k = 0; k < 16; ++k) r[k] = f(c + k);
            break;
        case 0x06: // (callback 8: about z by CarModel +0x60 x 57.2958 degrees, 0x4A79D8; 9: CarModel +0x578, 0x4A7698)
            if (c == mdls::kSteeringWheelTurn) r = mdls::register_turn(in.steering_wheel * 57.2958f, 0, 0, 1);
            else if (c == mdls::kLeverTurn) r = in.lever;
            break;
        default: break;
        }
        // (Row vectors: v' = v P^-1 R P; a row-vector matrix is the column-vector one in Mat4's column-major order.)
        out.push_back(Mat4::from(row_mul(row_mul(part.pivot_inverse, r), part.pivot)));
    }
    return out;
}

void CarVisual::step_motion(Motion& m, float seconds, const MotionInput& in) const {
    if (!moving_) return;
    const Moving& mv = *moving_;
    // The model's time in milliseconds, trunc(1000 x the step) a step (0x451110); the game's values; the per-step and draw
    // scripts.
    m.time_ms += u32(std::max(0.0f, seconds * 1000.0f));
    m.state.set_host(mv.time_cell, m.time_ms);
    m.state.set_host(mv.timezone_cell, u32(lamp_level_));
    m.state.set_host_f(mv.rpm_cell, in.engine_rpm);
    m.state.set_host_f(mv.brake_cell, in.brake);
    m.state.set_host_f(mv.taillamp_cell, in.brake_lamps ? 1.0f : 0.0f);
    m.state.set_host_f(mv.left_cell, in.pedal_left);
    m.state.set_host_f(mv.right_cell, in.pedal_right);
    for (const mdls::Script::Entries& e : mv.script.models)
        if (e.tick >= 0) mdls::run_script(mv.script, e.tick, m.state);
    for (const mdls::Script::Entries& e : mv.script.models)
        if (e.draw >= 0) mdls::run_script(mv.script, e.draw, m.state);
    if (!mv.parts.empty()) m.turns = part_matrices(m.state, in);
    if (mv.weights.empty()) return;
    // The blended shapes, in a small model of this car's own drawn with the band's pictures, when a weight changes.
    bool changed = false;
    for (size_t k = 0; k < mv.weights.size(); ++k) {
        // (A car value callback's, clamped (CarModel::Callback 0x453698, 0x456850): 1-4 0.5 + 0.5 x the slot's flap; 6 and
        // 42-45 the speed part slot's value.)
        const u16 cell = mv.weights[k];
        const float raw = mdls::is_wheel_flap_cell(cell)   ? 0.5f + 0.5f * in.flaps[cell - mdls::kWheelFlapCell]
                          : mdls::is_speed_part_cell(cell) ? in.speed_parts[cell - mdls::kSpeedPartCell]
                                                           : m.state.register_f(cell);
        const float w = std::clamp(raw, 0.0f, 1.0f);
        if (std::isfinite(w) && w != m.shown[k]) m.shown[k] = w, changed = true;
    }
    if (!changed) return;
    for (size_t b = 0; b < 2; ++b) {
        const Moving::Band& band = mv.band[b];
        if (band.meshes.empty() || !band.gpu) continue;
        if (!m.band[b]) m.band[b] = std::make_unique<render::GpuModel>(*ctx_, *band.gpu);
        std::vector<scene::Mesh> meshes = band.meshes;
        for (size_t k = 0; k < mv.weights.size(); ++k) {
            const float w = m.shown[k];
            if (w == 0) continue;
            for (size_t i = 0; i < meshes.size() && i < band.ends[k].size(); ++i)
                for (size_t v = 0; v < meshes[i].vertices.size() && v < band.ends[k][i].size(); ++v) {
                    scene::Vertex& x = meshes[i].vertices[v];
                    const scene::Vertex &from = band.meshes[i].vertices[v], &e = band.ends[k][i][v];
                    for (int j = 0; j < 3; ++j) x.pos[j] += (e.pos[j] - from.pos[j]) * w, x.normal[j] += (e.normal[j] - from.normal[j]) * w;
                    for (int j = 0; j < 2; ++j) x.uv[j] += (e.uv[j] - from.uv[j]) * w;
                }
        }
        m.band[b]->update_geometry(meshes);
    }
}

// The shapes of `m` that the blend weights move (their vertices differ in an end: the body at a weight's 1): their triangles
// taken out of the body into `band`, with each end's vertices beside them.
void CarVisual::split_band(scene::Model& m, const std::vector<scene::Model>& ends, Moving::Band& band) {
    band.ends.assign(ends.size(), {});
    for (size_t mi = 0; mi < m.meshes.size(); ++mi) {
        scene::Mesh& mesh = m.meshes[mi];
        std::vector<bool> moved(mesh.vertices.size(), false);
        bool any = false;
        for (const scene::Model& other : ends) {
            if (mi >= other.meshes.size() || other.meshes[mi].vertices.size() != mesh.vertices.size()) continue;
            const scene::Mesh& end = other.meshes[mi];
            for (size_t i = 0; i < mesh.vertices.size(); ++i) {
                const scene::Vertex &a = mesh.vertices[i], &b = end.vertices[i];
                for (int k = 0; k < 3; ++k) moved[i] = moved[i] || std::fabs(a.pos[k] - b.pos[k]) > 1e-6f;
                for (int k = 0; k < 2; ++k) moved[i] = moved[i] || std::fabs(a.uv[k] - b.uv[k]) > 1e-6f;
                any = any || moved[i];
            }
        }
        if (!any) continue;
        scene::Mesh part;
        part.name = mesh.name + "/band", part.lod = mesh.lod, part.node = mesh.node, part.transform = mesh.transform;
        std::vector<u32> taken; // the band's vertices: their numbers in the mesh
        std::map<u32, u32> renumber;
        const auto take = [&](u32 v) {
            const auto [at, fresh] = renumber.try_emplace(v, u32(part.vertices.size()));
            if (fresh) part.vertices.push_back(mesh.vertices[v]), taken.push_back(v);
            return at->second;
        };
        std::vector<u32> kept;
        for (scene::Primitive& p : mesh.primitives) {
            scene::Primitive q = p;
            q.first_index = u32(part.indices.size()), q.index_count = 0;
            const u32 first = u32(kept.size());
            for (u32 t = p.first_index; t + 2 < p.first_index + p.index_count; t += 3) {
                const u32 a = mesh.indices[t], b = mesh.indices[t + 1], c = mesh.indices[t + 2];
                if (moved[a] || moved[b] || moved[c]) {
                    part.indices.push_back(take(a)), part.indices.push_back(take(b)), part.indices.push_back(take(c));
                    q.index_count += 3;
                } else kept.push_back(a), kept.push_back(b), kept.push_back(c);
            }
            p.first_index = first, p.index_count = u32(kept.size()) - first;
            if (q.index_count) part.primitives.push_back(q);
        }
        mesh.indices = std::move(kept);
        std::erase_if(mesh.primitives, [](const scene::Primitive& p) { return p.index_count == 0; });
        for (size_t k = 0; k < ends.size(); ++k) {
            std::vector<scene::Vertex> e;
            const bool same = mi < ends[k].meshes.size() && ends[k].meshes[mi].vertices.size() == mesh.vertices.size();
            for (u32 v : taken) e.push_back(same ? ends[k].meshes[mi].vertices[v] : mesh.vertices[v]);
            band.ends[k].push_back(std::move(e));
        }
        band.meshes.push_back(std::move(part));
    }
}

void CarVisual::upload() {
    while (upload_one()) {
    }
}

bool CarVisual::upload_one() {
    if (unuploaded_.empty()) return false;
    auto& [slot, m] = unuploaded_.front();
    if (!uploading_) uploading_ = std::make_unique<render::GpuModel>(*ctx_, std::move(m), true);
    if (!uploading_->step()) return true; // (a piece of it a call: GpuModel::step)
    *slot = std::move(uploading_);
    unuploaded_.erase(unuploaded_.begin());
    return !unuploaded_.empty();
}

void CarVisual::flush_upload() {
    if (uploading_) uploading_->flush();
}

namespace {

// The shape's vertex alpha gives the shadow its soft edge.
scene::Model shadow_model(scene::Model m, u32 rgb, float factor) {
    for (scene::Mesh& mesh : m.meshes) {
        for (scene::Vertex& v : mesh.vertices) {
            const u32 a = u32(std::clamp(float(v.color >> 24) * factor, 0.0f, 255.0f));
            v.color = rgb | a << 24;
        }
        for (scene::Primitive& p : mesh.primitives) {
            p.flags |= scene::kAlphaBlend | scene::kNoDepthWrite | scene::kUnlit | scene::kDoubleSided;
            p.flags &= ~u32(scene::kAdditive | scene::kEnvironmentMap | scene::kAlphaTest);
        }
    }
    return m;
}

} // namespace

void CarVisual::add_icon_shadow(std::vector<render::DrawItem>& items, const Mat4& ground) {
    // CarIconMaker (0x394394) draws body model 2 alone, in black at full strength, before the car.
    if (shadow_src_[1].meshes.empty()) return;
    if (!icon_shadow_) icon_shadow_ = std::make_unique<render::GpuModel>(*ctx_, shadow_model(shadow_src_[1], 0, 1));
    render::DrawItem shadow{icon_shadow_.get(), ground, 0};
    shadow.in_order = true;
    items.push_back(shadow);
}

void CarVisual::set_shadow(const Shadow& s) {
    shadow_look_ = s;
    shadow_depth_.reset();
    if (s.on && s.depth_pass && !shadow_src_[0].meshes.empty()) {
        scene::Model m = shadow_src_[0];
        for (scene::Mesh& mesh : m.meshes)
            for (scene::Primitive& p : mesh.primitives) {
                p.flags |= scene::kDepthOnly | scene::kDoubleSided;
                p.flags &= ~u32(scene::kNoDepthWrite | scene::kAlphaBlend | scene::kAdditive | scene::kEnvironmentMap | scene::kAlphaTest);
            }
        shadow_depth_ = std::make_unique<render::GpuModel>(*ctx_, m);
    }
    const auto pack = [](const float* c) {
        return u32(std::clamp(c[0], 0.0f, 1.0f) * 255) | u32(std::clamp(c[1], 0.0f, 1.0f) * 255) << 8 | u32(std::clamp(c[2], 0.0f, 1.0f) * 255) << 16;
    };
    const u32 rgb = pack(s.rgb);
    lamp_shadows_.clear();
    lamp_shadow_of_ = {-1, -1, -1, -1};
    std::vector<u32> lamp_colors;
    for (size_t k = 0; k < 3; ++k) {
        shadow_[k].reset();
        if (!s.on || shadow_src_[k].meshes.empty()) continue;
        if (k == 2) {
            // The headlamps' light on the road: its own colors, added, at the course's strength.
            if (s.headlamps <= 0) continue;
            scene::Model m = shadow_src_[k];
            for (scene::Mesh& mesh : m.meshes) {
                for (scene::Vertex& v : mesh.vertices) {
                    const u32 a = u32(std::clamp(float(v.color >> 24) * s.headlamps, 0.0f, 255.0f));
                    v.color = (v.color & 0x00FFFFFFu) | a << 24;
                }
                for (scene::Primitive& p : mesh.primitives) {
                    p.flags |= scene::kAdditive | scene::kNoDepthWrite | scene::kUnlit | scene::kDoubleSided;
                    p.flags &= ~u32(scene::kAlphaBlend | scene::kEnvironmentMap | scene::kAlphaTest);
                }
            }
            shadow_[k] = std::make_unique<render::GpuModel>(*ctx_, m);
            continue;
        }
        // The shape's own alpha is the shadow's strength; its color is the course's.
        const float factor = s.alpha * (k == 0 ? s.light_factor : 1.0f);
        const scene::Model m = shadow_model(shadow_src_[k], rgb, factor);
        shadow_[k] = std::make_unique<render::GpuModel>(*ctx_, m);
        // The lamps' thrown shapes in their records' colors: the same alphas, one model a color other than the course's.
        if (k != 0 || !s.lamps) continue;
        for (size_t t = 0; t < s.lamp_rgb.size(); ++t) {
            const u32 c = pack(s.lamp_rgb[t].data());
            if (c == rgb) continue;
            const auto have = std::find(lamp_colors.begin(), lamp_colors.end(), c);
            if (have != lamp_colors.end()) {
                lamp_shadow_of_[t] = int(have - lamp_colors.begin());
                continue;
            }
            scene::Model lm = m;
            for (scene::Mesh& mesh : lm.meshes)
                for (scene::Vertex& v : mesh.vertices) v.color = c | (v.color & 0xFF000000u);
            lamp_shadow_of_[t] = int(lamp_shadows_.size());
            lamp_colors.push_back(c);
            lamp_shadows_.push_back(std::make_unique<render::GpuModel>(*ctx_, lm));
        }
    }
}

Mat4 CarVisual::body_matrix(const CarState& s) const { return race::body_matrix(s, spec_); }

Mat4 CarVisual::by_wheel_program(int w, const Mat4& body, const Mat4& m) const {
    const Mat4& program = wheel_program_[size_t(w)];
    return program.m != Mat4{}.m ? body * program * render::inverse(body) * m : m;
}

gt3r::race::CarOccluder CarVisual::occluder(const CarState& s) const {
    const Mat4 body = body_matrix(s);
    gt3r::race::CarOccluder out(occluder_, body);
    for (int w = 0; w < 4; ++w)
        if (wheel_drawn_[size_t(w)])
            out.add_wheel(by_wheel_program(w, body, tire_middle(s, spec_, w)), spec_.tire_radius[w / 2], spec_.tire_width[w / 2]);
    return out;
}
void CarVisual::set_still_skeleton(size_t seat, const posture::Skeleton& s) {
    if (seat < still_.size()) still_[seat]->set_skeleton(s);
}

int CarVisual::level(const CarState& s, const render::Vec3& eye, const LodView* view) const {
    const auto shown = [&](int level) { return own_body_ ? own_level(level, body_shown_.data(), int(body_shown_.size())) : shown_level(level, lods_, body_shown_.data(), int(body_shown_.size())); };
    if (view && view->nearest) return shown(0);
    if (!view) return shown(render::length(v3(s.position) - eye) < 30.0f ? 0 : 1);
    // The program's choice (0x07 with the car's callback, 0x4539A8): the view's level if it gives one, else by the size
    // K x size / depth of the switch's centre.
    return shown(view->forced >= 0 ? view->forced : size_level(screen_size(s, eye, *view), view->limit));
}

float CarVisual::screen_size(const CarState& s, const render::Vec3& eye, const LodView& view) const {
    const render::Vec3 c = body_matrix(s).transform_point(lod_centre_);
    return view.k * view.across * (lod_size_ > 0 ? lod_size_ : 3.0f) / std::max(render::dot(c - eye, view.forward), 0.0001f);
}

size_t CarVisual::triangles(const CarState& s, int lod, int copies, float step) const {
    size_t n = 0;
    const auto add = [&n](const render::GpuModel* m, int level, int times = 1) {
        if (!m) return;
        for (const render::GpuModel::MeshInfo& mesh : m->meshes())
            if (mesh.lod == level)
                for (const gt3r::scene::Primitive& p : mesh.primitives) n += size_t(p.index_count / 3) * size_t(times);
    };
    const int part_lod = own_body_ ? std::min(lod, part_levels_ - 1) : lod; // (as add_items)
    const size_t b = s.brake_lamps && !own_body_ ? 1 : 0;
    add(wing_.get(), std::min(lod, wing_lods_ - 1));
    add(body_[b && body_[1] ? 1 : 0].get(), lod);
    if (moving_) {
        add(moving_->band[b].gpu.get(), lod);
        for (const auto& part : moving_->parts) add(part.gpu[b].get(), lod);
    }
    for (const auto& part : link_parts_) add(part.get(), part_lod);
    for (size_t w = 0; w < 4; ++w) {
        if (lod >= kWheelLevels && far_wheel_face_) break;
        add(brakes_[w].get(), gt3_file_ ? 0 : part_lod);
        if (!wheel_drawn_[w]) continue;
        const bool turning = gt3r::race::rim_spinning_image(wheel_turn(s.wheels[w], step), gt3r::race::kGt4SpinningImage);
        if (lod == 0 && showroom_wheels_[w]) add(showroom_wheels_[w].get(), 0, turning ? copies : 1);
        else add(wheels_[w][turning && wheels_[w][1] ? 1 : 0].get(), std::min(lod, kWheelLevels - 1));
    }
    return n;
}

CarVisual::BodyItems CarVisual::add_items(std::vector<render::DrawItem>& items, const CarState& s, const render::Vec3& eye, float step,
                                          const LodView* view, bool wheels, const Motion* motion) const {
    const Mat4 body = body_matrix(s);
    const int lod = level(s, eye, view);
    // (a mod's body of its own draws no wheels at any level: its far level keeps the parts the car's has at its last)
    const int part_lod = own_body_ ? std::min(lod, part_levels_ - 1) : lod;
    std::optional<Mat4> to_body; // (for rim_hidden, made when a rim asks)
    if (wing_) {
        render::DrawItem it{wing_.get(), body * render::translate(wing_place_) * render::scale({wing_scale_, wing_scale_, wing_scale_}), std::min(lod, wing_lods_ - 1)};
        it.far_whole = true;
        items.push_back(it);
    }
    // The driver (in the car's frame), before the body and its glass.
    if (!still_.empty() && driver_shows(s, eye, view))
        for (const std::unique_ptr<DriverFigure>& d : still_) d->add_items(items, body);
    const size_t body_first = items.size();
    if (const render::GpuModel* m = body_[s.brake_lamps && body_[1] ? 1 : 0].get()) {
        render::DrawItem it{m, body, lod};
        it.far_whole = true;
        // Every pass in model order, as the car's program draws (a part drawn after a decal covers it), and the opaque ones'
        // depth first (the cars are drawn far to near: what the nearer ones hide is not shaded). Not a mod's body of its own:
        // its file lists its parts in any order, so its see-through ones are drawn after the solid ones.
        it.model_order = it.depth_prepass = !own_body_;
        items.push_back(it);
        // (The shapes the body's script moves: a pace car's light bar; the 1886 Benz's flywheel and belts.)
        if (moving_) {
            const size_t b = s.brake_lamps && !own_body_ ? 1 : 0;
            const render::GpuModel* band = motion && motion->band[b] ? motion->band[b].get() : moving_->band[b].gpu.get();
            if (band && band->valid()) {
                render::DrawItem it{band, body, lod};
                it.far_whole = true;
                it.model_order = it.depth_prepass = !own_body_;
                items.push_back(it);
            }
            const std::vector<Mat4>& turns = motion ? motion->turns : moving_->still_turns;
            for (size_t k = 0; k < moving_->parts.size() && k < turns.size(); ++k)
                if (const render::GpuModel* part = moving_->parts[k].gpu[b].get(); part && part->valid()) {
                    render::DrawItem it{part, body * turns[k], lod};
                    it.far_whole = true;
                    it.model_order = it.depth_prepass = true;
                    items.push_back(it);
                }
        }
    }
    const size_t body_end = items.size();
    if (!link_parts_.empty()) {
        const std::vector<Mat4> frames = link_frames(s, spec_, links_);
        for (size_t k = 0; k < link_parts_.size() && k < frames.size(); ++k)
            if (link_parts_[k]) items.push_back({link_parts_[k].get(), body * frames[k], part_lod});
    }
    for (int w = 0; w < 4; ++w) {
        // The brake parts in the wheel's frame; the tire and the wheel turned and scaled in it, with
        // their turning pictures when the wheel turns fast enough.
        if (lod >= kWheelLevels && far_wheel_face_) break; // the far level draws its wheels itself
        if (gt3_file_) {
            bool parts = false;
            if (gt3_brakes_shown(s, w, eye, view, parts)) {
                // (behind a showroom rim, the parts moved in for it)
                const bool near = lod == 0 && showroom_wheels_[size_t(w)];
                const render::GpuModel* brake = near && showroom_brakes_[size_t(w)] ? showroom_brakes_[size_t(w)].get() : brakes_[size_t(w)].get();
                const render::GpuModel* hot = near && showroom_glows_[size_t(w)] ? showroom_glows_[size_t(w)].get() : glows_[size_t(w)].get();
                if (parts && brake) {
                    render::DrawItem it{brake, wheel_frame(s, spec_, w), 0};
                    it.in_order = true;
                    items.push_back(it);
                }
                if (const float fix = gt3r::brake_glow_fix(s.wheels[w].brake_heat, glow_gain_); fix > 0 && hot) {
                    render::DrawItem it{hot, wheel_frame(s, spec_, w) * render::rotate_x(-s.wheels[w].spin), 0};
                    it.tint = fix, it.no_fog = true;
                    items.push_back(it);
                }
            }
        } else {
            add_brake_items(items, brakes_[size_t(w)].get(), glows_[size_t(w)].get(), brake_glow(s.wheels[w].brake_heat), wheel_frame(s, spec_, w), part_lod);
        }
        if (!wheels || !wheel_drawn_[size_t(w)]) continue;
        const Mat4 m = by_wheel_program(w, body, wheel_matrix(s, spec_, w));
        // The wheel's turn this step (RaceCarParamSponsor::vf14 x the course's factor). In the main view the camera's car
        // weighs it by exp(-20 x how far the wheel's centre moved on screen since the last frame, 0x4522D8) and smears its
        // still face round the axle by it (blur kind 16, 0x453BB0: the mean of 16 copies turned by every sum of a subset
        // of |turn| / 2, / 4, / 8, / 16); the tire, and the other cars' faces, show their turning pictures past 5 degrees.
        float turn = wheel_turn(s.wheels[w], step);
        bool smear = false;
        if (view && view->view_proj && view->hubs) {
            const float moved = hub_moved(*view->hubs, w, view->frame, *view->view_proj, m.transform_point({0, 0, 0}));
            if (view->focus) turn *= std::exp(-20.0f * moved * view->moved_scale), smear = faces_[size_t(w)] && wheels_unfaced_[size_t(w)][0];
        }
        const bool turning = gt3r::race::rim_spinning_image(turn, gt3r::race::kGt4SpinningImage);
        const render::GpuModel* wheel = wheels_[size_t(w)][turning ? 1 : 0] ? wheels_[size_t(w)][turning ? 1 : 0].get() : wheels_[size_t(w)][0].get();
        if (const render::GpuModel* near = showroom_wheels_[size_t(w)].get(); near && lod == 0) {
            // The showroom wheel, its turning shown by copies of it turned back over the wheel's turn above about its axle
            // (+x; the right wheels' frame turned half a turn about y, so their turn the other way).
            // (the camera's car at any turn, as the game's smear (kind 16); the others past 5 degrees, where their turning picture shows)
            const bool spins = view && view->view_proj && view->hubs && view->focus ? turn != 0 : turning;
            render::DrawItem it{near, m, 0};
            if (spins && !to_body) to_body = render::inverse(body);
            const gt3r::race::Occluder& cover = has_rim_cover_ ? rim_cover_ : occluder_;
            if (spins && !rim_hidden(cover, rim_discs_[size_t(w)], *to_body * m, to_body->transform_point(eye)))
                it.spin_turn = std::clamp(turn * ((w & 1) ? -1.0f : 1.0f), -6.2831853f, 6.2831853f); // (the course's factor in it, and the camera's term on the followed car)
            // The off-screen particles' depth: the race wheel and its tyre at the level this view would draw, in place of
            // the showroom wheel (drawn as turned copies there, which that depth leaves out).
            it.offscreen_depth = 2;
            items.push_back(it);
            if (wheel) {
                render::DrawItem d{wheel, m, std::min(lod, kWheelLevels - 1)};
                d.offscreen_depth = 1;
                items.push_back(d);
            }
            // Its filter's mask, for the face towards the eye.
            const float eye_x = render::inverse(m).transform_point(eye).x;
            if (const auto& mask = spin_masks_[size_t(w)][eye_x < 0 ? 0 : 1]; it.spin_turn != 0 && mask) {
                render::DrawItem mi{mask.get(), m, 0};
                mi.spin_mask_shape = true;
                items.push_back(mi);
            }
            continue;
        }
        const int level = std::min(lod, kWheelLevels - 1);
        if (smear && turn != 0) {
            const auto& unfaced = wheels_unfaced_[size_t(w)];
            items.push_back({unfaced[turning && unfaced[1] ? 1 : 0].get(), m, level});
            render::DrawItem face{faces_[size_t(w)].get(), m, level};
            face.wheel_blur = 2;
            face.wheel_blur_lod = face_blur_lod_[size_t(w)][size_t(level)];
            face.wheel_steps = gt3r::race::rim_blur_angles(std::fabs(turn), false);
            items.push_back(face);
            continue;
        }
        if (wheel) items.push_back({wheel, m, level});
    }
    return {body_first, body_end, own_body_, csm_body_ && csm_body_->valid() ? csm_body_.get() : nullptr};
}

void CarVisual::BodyItems::mark_for_lighting(std::vector<render::DrawItem>& items, size_t car_first, const Mat4& body,
                                             const Mat4* prev_body, bool shadow_maps) const {
    gt3r::race::mark_car_items(items, car_first, items.size(), body, prev_body);
    // Disc bodies without a separate caster (Prologue) cast their own shadows. A glTF body's additive lamps
    // always use the material's emission and brake ramp, even when the body has no triangles to cast a shadow.
    if (first == end || (!caster && !glb)) return;
    for (size_t k = first; k < end; ++k) items[k].cinema_class = 1;
    if (shadow_maps && caster) {
        render::DrawItem shadow{caster, body, 0};
        shadow.cinema_class = 2;
        items.push_back(shadow);
    }
}

void CarVisual::build_rim_cover(const scene::Model& body, int occluder_lod) {
    // body_cover() holds the same triangles as occluder_ when occluder_ is LOD 0 and LOD 0 has no alpha-tested,
    // blended, alpha-only or depth-only primitives: rim_hidden then reads occluder_. (A large mod body's occluder_ is
    // LOD 1, so its rims get a cover of their own from LOD 0.)
    const auto own_cover = [&] { rim_cover_.add(body_cover(body)), rim_cover_.build(), has_rim_cover_ = true; };
    if (occluder_lod != 0) return own_cover();
    for (const scene::Mesh& mesh : body.meshes) {
        if (mesh.lod != 0) continue;
        for (const scene::Primitive& pr : mesh.primitives) {
            if (pr.flags & (scene::kAdditive | scene::kNoDepthWrite)) continue;
            if (pr.flags & (scene::kAlphaTest | scene::kAlphaBlend | scene::kAlphaOnly | scene::kDepthOnly)) return own_cover();
        }
    }
}

std::vector<scene::Mesh> body_cover(const scene::Model& body) {
    // A triangle's picture looked at a texel apart (at most 64 steps along a side): 1 solid, 0 see-through, -1 both.
    const auto look = [](const scene::Texture& t, const std::array<scene::Vertex, 3>& c) {
        const float w = float(t.width), h = float(t.height);
        float side = 1;
        for (size_t k = 0; k < 3; ++k) side = std::max({side, std::fabs(c[(k + 1) % 3].uv[0] - c[k].uv[0]) * w, std::fabs(c[(k + 1) % 3].uv[1] - c[k].uv[1]) * h});
        const int n = int(std::ceil(std::min(side, 64.0f)));
        const auto texel = [](float at, float size, bool clamp) {
            return u32(std::clamp((clamp ? std::clamp(at, 0.0f, 1.0f) : at - std::floor(at)) * size, 0.0f, size - 1));
        };
        const u32* px = t.rgba.data();
        bool solid = false, open = false;
        for (int a = 0; a <= n; ++a)
            for (int b = 0; a + b <= n; ++b) {
                const float p = float(a) / float(n), q = float(b) / float(n);
                const auto at = [&](int k) { return c[0].uv[k] + p * (c[1].uv[k] - c[0].uv[k]) + q * (c[2].uv[k] - c[0].uv[k]); };
                const bool seen = (px[size_t(texel(at(1), h, t.clamp_v)) * t.width + texel(at(0), w, t.clamp_u)] >> 24) < 128;
                (seen ? open : solid) = true;
                if (solid && open) return -1;
            }
        return solid ? 1 : 0;
    };
    std::vector<scene::Mesh> out;
    for (const scene::Mesh& mesh : body.meshes) {
        if (mesh.lod != 0) continue;
        scene::Mesh m;
        m.transform = mesh.transform;
        const auto keep = [&m](const std::array<scene::Vertex, 3>& c) {
            for (const scene::Vertex& v : c) m.indices.push_back(u32(m.vertices.size())), m.vertices.push_back(v);
        };
        // (one partly cut out: in four by its sides' middles, four times at most; what is still both then is left out)
        const auto add = [&](const auto& self, const scene::Texture& t, const std::array<scene::Vertex, 3>& c, int depth) -> void {
            const int kind = look(t, c);
            if (kind == 1) keep(c);
            if (kind >= 0 || depth == 4) return;
            const auto middle = [](const scene::Vertex& a, const scene::Vertex& b) {
                scene::Vertex v;
                for (int k = 0; k < 3; ++k) v.pos[k] = 0.5f * (a.pos[k] + b.pos[k]);
                for (int k = 0; k < 2; ++k) v.uv[k] = 0.5f * (a.uv[k] + b.uv[k]);
                return v;
            };
            const scene::Vertex ab = middle(c[0], c[1]), bc = middle(c[1], c[2]), ca = middle(c[2], c[0]);
            self(self, t, {c[0], ab, ca}, depth + 1), self(self, t, {ab, c[1], bc}, depth + 1);
            self(self, t, {ca, bc, c[2]}, depth + 1), self(self, t, {ab, bc, ca}, depth + 1);
        };
        for (const scene::Primitive& pr : mesh.primitives) {
            if (pr.flags & (scene::kAlphaBlend | scene::kAdditive | scene::kNoDepthWrite | scene::kAlphaOnly | scene::kDepthOnly)) continue;
            const scene::Texture* t = (pr.flags & scene::kAlphaTest) && pr.texture >= 0 && size_t(pr.texture) < body.textures.size() ? &body.textures[size_t(pr.texture)] : nullptr;
            if (t && (!t->width || !t->height || t->rgba.size() < size_t(t->width) * t->height)) t = nullptr;
            for (u32 i = pr.first_index; i + 2 < pr.first_index + pr.index_count && i + 2 < mesh.indices.size(); i += 3) {
                const u32 a = mesh.indices[i], b = mesh.indices[i + 1], c = mesh.indices[i + 2];
                if (std::max({a, b, c}) >= mesh.vertices.size()) continue;
                const std::array<scene::Vertex, 3> corners{mesh.vertices[a], mesh.vertices[b], mesh.vertices[c]};
                if (t) add(add, *t, corners, 0);
                else keep(corners);
            }
        }
        if (m.indices.empty()) continue;
        scene::Primitive all;
        all.index_count = u32(m.indices.size());
        m.primitives.push_back(all);
        out.push_back(std::move(m));
    }
    return out;
}

bool rim_hidden(const gt3r::race::Occluder& body, const gt3r::race::RimDisc& disc, const Mat4& rim_to_body, const render::Vec3& eye) {
    if (body.empty() || !(disc.radius > 0)) return false;
    const auto seen = [&](float x, float r, float a) {
        return !body.segment_blocked(eye, rim_to_body.transform_point({x, r * std::cos(a), r * std::sin(a)}));
    };
    for (const float x : {disc.min_x, disc.max_x}) {
        if (seen(x, 0, 0)) return false;
        for (int k = 0; k < 12; ++k) {
            const float a = float(k) * (6.2831853f / 12);
            if (seen(x, 0.95f * disc.radius, a) || ((k & 1) == 0 && seen(x, 0.5f * disc.radius, a))) return false;
        }
    }
    return true;
}

void CarVisual::add_loose_wheel(std::vector<render::DrawItem>& items, int wheel, const Mat4& hub) const {
    const size_t w = size_t(wheel) & 3;
    // (the showroom wheel where the car has it, as its own nearest level draws; both in the race wheel's frame)
    const render::GpuModel* model = showroom_wheels_[w] ? showroom_wheels_[w].get() : wheels_[w][0].get();
    if (!model) return;
    const float r = spec_.rim_radius[w / 2];
    items.push_back({model, hub * render::translate({-0.5f * spec_.tire_width[w / 2], 0, 0}) * render::scale({r, r, r}), 0});
}

void wheel_ground(const CarState& s, const float (&tire_radius)[2], const course::Runway* road, render::Vec3 (&out)[4]) {
    for (int w = 0; w < 4; ++w) {
        const render::Vec3 center = v3(s.wheels[w].center);
        out[w] = center - v3(s.up) * tire_radius[w / 2];
        // The game's shadow frame takes its tilts and height from the wheels' ground heights, not the tires: a wheel off
        // the ground leaves the shadow on the road (docs/formats/model.md, "A car in a race"). The simulation's own
        // heights where it gives them; else the road's under the tire.
        if (s.wheels[w].ground_given) out[w].y = s.wheels[w].ground;
        else if (float y; road && road->height_at(out[w].x, out[w].z, center.y, y)) out[w].y = y;
    }
}

bool CarVisual::road_mirror(const CarState& s, Mat4& out) const {
    render::Vec3 c[4], p{0, 0, 0};
    wheel_ground(s, spec_.tire_radius, road_, c);
    for (int w = 0; w < 4; ++w) p = p + c[w] * 0.25f;
    const render::Vec3 ahead = (c[0] + c[1]) - (c[2] + c[3]), side = (c[1] + c[3]) - (c[0] + c[2]);
    if (!(render::length(ahead) > 0.5f) || !(render::length(side) > 0.5f)) return false;
    const render::Vec3 n = render::normalize(render::cross(side, ahead));
    if (!(n.y > 0.3f)) return false;
    const float pn = render::dot(p, n), N[3] = {n.x, n.y, n.z};
    out = Mat4{};
    for (int r = 0; r < 3; ++r) {
        for (int k = 0; k < 3; ++k) out.at(r, k) = (r == k ? 1.0f : 0.0f) - 2.0f * N[r] * N[k];
        out.at(r, 3) = 2.0f * pn * N[r];
    }
    return true;
}

bool CarVisual::add_mirror_items(std::vector<render::DrawItem>& items, const CarState& s, const render::Vec3& eye, const Motion* motion, bool nearest) const {
    Mat4 m;
    if (!road_mirror(s, m)) return false;
    const size_t first = items.size();
    LodView view;
    view.forced = 2; // (0x341710; Prologue's 0x3801E8)
    view.nearest = nearest;
    add_items(items, s, eye, 1.0f / 60, &view, true, motion);
    for (size_t i = first; i < items.size(); ++i) items[i].transform = m * items[i].transform;
    return true;
}

bool CarVisual::ground_matrix(const CarState& s, Mat4& out, float lift) const {
    // On the road under the car: the plane through the ground under the four wheels, lifted `lift`.
    render::Vec3 contact{0, 0, 0};
    render::Vec3 c[4];
    wheel_ground(s, spec_.tire_radius, road_, c);
    for (int w = 0; w < 4; ++w) contact = contact + c[w] * 0.25f;
    const render::Vec3 ahead = render::normalize((c[0] + c[1]) - (c[2] + c[3]));
    render::Vec3 side = render::normalize((c[1] + c[3]) - (c[0] + c[2]));
    const render::Vec3 normal = render::normalize(render::cross(side, ahead));
    if (!(render::length(ahead) > 0.5f) || !(render::length(side) > 0.5f) || !(normal.y > 0.2f)) return false;
    side = render::cross(ahead, normal);
    const render::Vec3 back = ahead * -1.0f;
    out = basis(side, normal, back, contact + normal * lift);
    return true;
}

namespace {
// A flattened shadow's shear (where the light throws a point a metre up) thrown instead from the point (u, v) of the unit disc
// of the light's own disc, `radius` (radians) its half-width (ours: a video export's soft shadows).
render::Vec3 spread_shear(const render::Vec3& shear, float radius, float u, float v) {
    if (radius <= 0 || (u == 0 && v == 0)) return shear;
    const render::Vec3 d = render::normalize(render::Vec3{shear.x, -1, shear.z}); // the light's way down
    render::Vec3 e1 = render::cross(d, render::Vec3{0, 1, 0});
    e1 = render::length(e1) < 1e-4f ? render::Vec3{1, 0, 0} : render::normalize(e1);
    const render::Vec3 e2 = render::cross(e1, d);
    const float t = std::tan(radius);
    const render::Vec3 d2 = d + (e1 * u + e2 * v) * t;
    if (d2.y > -0.02f) return shear;
    return {d2.x / -d2.y, 0, d2.z / -d2.y};
}
} // namespace

void CarVisual::add_shadow_items(std::vector<render::DrawItem>& items, const CarState& s, const CarLight* light,
                                 const ShadowView* view, bool skip_headlamp_pool, bool skip_cast_shadow) const {
    if (!shadow_[0] && !shadow_[1] && !shadow_[2]) return;
    const size_t first = items.size();
    Mat4 ground;
    if (!ground_matrix(s, ground, shadow_look_.lift)) return;
    const render::Vec3 side{ground.at(0, 0), ground.at(1, 0), ground.at(2, 0)}, back{ground.at(0, 2), ground.at(1, 2), ground.at(2, 2)};
    if (shadow_[0] && !skip_cast_shadow) {
        // The body's shape flattened onto the road along the light: a point y above the road
        // lands `shear` x y away. (The model's y = 0 is the ride height above the road.)
        const float q = gt3_file_ ? 0.0f : (spec_.ride_height[0] + spec_.ride_height[1]) * 0.5f;
        auto cast = [&](const render::Vec3& light_shear, float alpha, const render::GpuModel* model, float radius) {
            if (alpha < 0.01f) return;
            const render::Vec3 shear = view ? spread_shear(light_shear, radius, view->spread_u, view->spread_v) : light_shear;
            const float sx = render::dot(shear, side), sz = render::dot(shear, back);
            Mat4 flat;
            const float drop = shadow_look_.height_drop;
            flat.m = {1, 0, 0, 0, sx, -drop, sz, 0, 0, 0, 1, 0, sx * q, -drop * q, sz * q, 1};
            render::DrawItem it{model, ground * flat, 0};
            it.alpha = std::min(alpha, 1.0f);
            items.push_back(it);
        };
        if (light && light->lamps) {
            // The lamps' shadows, one away from each.
            for (const CarLight::Cast& k : light->casts) {
                const int own = k.type >= 0 && k.type < 4 ? lamp_shadow_of_[size_t(k.type)] : -1;
                cast(k.shear, shadow_look_.alpha * shadow_look_.light_factor > 0 ? k.alpha / (shadow_look_.alpha * shadow_look_.light_factor) : k.alpha,
                     own >= 0 ? lamp_shadows_[size_t(own)].get() : shadow_[0].get(), k.radius);
            }
        } else cast(shadow_look_.shear, light ? light->shadow : 1.0f, shadow_[0].get(), kSunRadius);
    }
    if (shadow_[1]) {
        render::DrawItem it{shadow_[1].get(), ground, 0};
        // Where the shadow maps stand in for the thrown shape, the shadow under the car is drawn at 0.85: dark enough
        // that the car still sits on the road.
        if (skip_cast_shadow) it.alpha = 0.85f;
        items.push_back(it);
    }
    if (shadow_[2] && !skip_headlamp_pool) items.push_back({shadow_[2].get(), ground, 0});
    if (view && view->near > 0) {
        // The depth bias: scaled toward the eye, which leaves the picture as it is and brings the depth nearer. Drawn at
        // their place in the list, before the cars, which cover them where they stand in front of the shadow's depth.
        const float k = view->near / (view->near + kShadowDepthBias);
        const render::Vec3 o = view->eye * (1 - k);
        Mat4 pull;
        pull.m = {k, 0, 0, 0, 0, k, 0, 0, 0, 0, k, 0, o.x, o.y, o.z, 1};
        for (size_t i = first; i < items.size(); ++i) {
            items[i].transform = pull * items[i].transform;
            items[i].in_order = true;
        }
    }
}

// Judged: on the US disc's 807 race bodies every level has a quarter or more of level 0's triangles but the 1886
// Benz's farther two (level 1 draws nothing, level 2 its wheels alone: 256 of 4520).
bool draws_body(int triangles, int nearest) { return triangles > 0 && 10 * triangles >= nearest; }

int size_level(float size, float limit) { return size > limit ? 0 : size > limit * 0.33f ? 1 : 2; }

int shown_level(int level, int levels, const bool* drawn, int drawn_count) {
    level = std::max(0, std::min(level, levels - 1));
    const int n = std::min(levels, drawn_count);
    for (int l = level; l < n; ++l)
        if (drawn[l]) return l;
    for (int l = std::min(level, n) - 1; l >= 0; --l)
        if (drawn[l]) return l;
    return level;
}

int own_level(int level, const bool* drawn, int drawn_count) {
    level = std::clamp(level, 0, drawn_count - 1);
    while (level > 0 && !drawn[level]) --level;
    return level;
}

BodyLods body_lods(ByteSpan file) {
    BodyLods out;
    const car::CarFile c = car::CarFile::parse(file);
    const ByteSpan body = file.subspan(c.body);
    const ProgramWalk walk = walk_program(body);
    for (const ProgramWalk::Switch& w : walk.switches) out.switches.push_back(w);
    out.wheel_face = walk.wheel_face;
    const LodSwitch sw = lod_switch(body);
    out.has_switch = sw.at != 0;
    for (int i = 0; i < 3; ++i) out.centre[i] = sw.centre[i];
    out.size = sw.size, out.levels = sw.levels;
    const mdls::Scene sc = body_scene(false, 0);
    for (int k = 0; k < (sw.at ? std::min(sw.levels, 3) : 1); ++k) { // (the callback picks 0 .. 2)
        gt3r::gtm1::Options o = car_options();
        o.node = 0;
        o.run.lod = k;
        scene::Model m = mdls::build_model(body, o, sc, "lods");
        BodyLods::Level l;
        l.index = k;
        bool first = true;
        float lo[3] = {0, 0, 0}, hi[3] = {0, 0, 0};
        for (const scene::Mesh& mesh : m.meshes) {
            l.triangles += int(mesh.indices.size() / 3);
            for (u32 i : mesh.indices) {
                if (i >= mesh.vertices.size()) continue;
                for (int a = 0; a < 3; ++a) {
                    const float v = mesh.vertices[i].pos[a];
                    if (first || v < lo[a]) lo[a] = v;
                    if (first || v > hi[a]) hi[a] = v;
                }
                first = false;
            }
        }
        for (int a = 0; a < 3; ++a) l.extent[a] = hi[a] - lo[a];
        out.level.push_back(l);
    }
    for (BodyLods::Level& l : out.level) l.missing = !draws_body(l.triangles, out.level[0].triangles);
    return out;
}

} // namespace gt4r::race
