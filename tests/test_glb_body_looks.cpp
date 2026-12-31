// A mod car body made in a 3D program (a plain glTF: no "gt3r" draw state, materials known by their names) is lit and
// reflects like Gran Turismo 4's own cars: own_body's looks (race::own_body_looks) are the states the disc's race bodies
// most often have for each kind of surface, measured here over every car file and each of its first 12 paints that
// builds, as the engine's test of the same name measures Gran Turismo 3's.

#include "test_framework.h"

#include "formats/model/gltf.h"
#include "formats/model/gltf_export.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_visual.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace gt4r;

TEST(glb_speed_parts) {
    gt3r::scene::Model body;
    auto& mesh = body.meshes.emplace_back();
    mesh.name = "body";
    mesh.vertices.resize(3);
    mesh.vertices[1].pos[0] = 1;
    mesh.vertices[2].pos[1] = 1;
    for (auto& v : mesh.vertices) v.normal[2] = 1;
    mesh.indices = {0, 1, 2};
    mesh.primitives.emplace_back().index_count = 3;
    mesh.primitives[0].texture = 0; // (a picture, for the image rewrite below)
    gt3r::scene::Texture& picture = body.textures.emplace_back();
    picture.width = picture.height = 2;
    picture.rgba = std::vector<u32>{0xFF0000FFu, 0xFF00FF00u, 0xFFFF0000u, 0xFFFFFFFFu};
    auto left = body, right = body;
    left.meshes[0].vertices[0].pos[1] = 0.125f;
    right.meshes[0].vertices[1].pos[1] = 0.25f;
    const gt3r::GlbOptions opt;
    const auto single = gt3r::export_glb(body);
    CHECK(race::wing_body_layer(single).empty());
    {
        std::vector<gt3r::GlbLayer> variants(4);
        variants[0].model = &body, variants[0].name = "scenery";
        variants[1].model = &right, variants[1].name = "wing_body";
        variants[2].model = &left, variants[2].name = "speed_part_1";
        variants[3].model = &left, variants[3].name = "wing_speed_part_2";
        const auto file = gt3r::export_glb_layers(variants);
        auto fitted = opt;
        fitted.layer = race::wing_body_layer(file);
        const auto stock = gt3r::load_glb(file, opt), wing = gt3r::load_glb(file, fitted);
        CHECK(stock.meshes[0].vertices[1].pos[1] == 0);
        CHECK(wing.meshes[0].vertices[1].pos[1] == 0.25f);
        const auto moving = race::speed_poses(file, fitted, wing);
        CHECK(moving.size() == 1 && moving[0].slot == 2);
    }
    CHECK(race::speed_poses(single, opt, gt3r::load_glb(single, opt)).empty());
    // The slot comes from the name, not the order of the roots or the number of layers.
    const auto layers = [&] {
        std::vector<gt3r::GlbLayer> all(3);
        all[0].model = &body, all[0].name = "scenery";
        all[1].model = &right, all[1].name = "speed_part_3";
        all[2].model = &left, all[2].name = "speed_part_1";
        return gt3r::export_glb_layers(all);
    };
    const auto glb = layers();
    const auto rest = gt3r::load_glb(glb, opt);
    CHECK(rest.meshes[0].vertices.size() == 3);
    const auto poses = race::speed_poses(glb, opt, rest);
    CHECK(poses.size() == 2);
    if (poses.size() != 2) return;
    CHECK(poses[0].slot == 1 && poses[1].slot == 3);
    CHECK(poses[0].model.meshes[0].vertices[0].pos[1] == 0.125f);
    CHECK(poses[1].model.meshes[0].vertices[1].pos[1] == 0.25f);
    // A mod package's image rewrite must keep the layer roots and their geometry.
    const auto rewritten = gt3r::reencode_glb_images(glb, 2048);
    const auto rewritten_rest = gt3r::load_glb(rewritten, opt);
    CHECK(rest.textures.size() > 1 && rewritten_rest.textures.size() == rest.textures.size()); // (the plain white, then the pictures)
    for (size_t i = 0; i < rest.textures.size() && i < rewritten_rest.textures.size(); ++i) {
        const gt3r::scene::Texture &a = rest.textures[i], &b = rewritten_rest.textures[i];
        CHECK(a.width == b.width && a.height == b.height && a.rgba == b.rgba);
    }
    const auto kept = race::speed_poses(rewritten, opt, rewritten_rest);
    CHECK(kept.size() == 2);
    if (kept.size() == 2)
        CHECK(kept[0].slot == 1 && kept[1].slot == 3 && kept[0].model.meshes[0].vertices[0].pos[1] == 0.125f &&
              kept[1].model.meshes[0].vertices[1].pos[1] == 0.25f);
    right.meshes[0].indices = {0, 2, 1};
    bool rejected = false;
    try {
        race::speed_poses(layers(), opt, rest);
    } catch (const FormatError&) {
        rejected = true;
    }
    CHECK(rejected);
}

namespace {

// A plain glTF (as a 3D program writes it: no "gt3r" draw state) of one high-poly grid at rest and a root of layer
// `layer` with the same grid, its far edge raised.
Bytes plain_grid_glb(const std::string& layer) {
    constexpr u32 n = 140; // 141 x 141 vertices, 39,200 triangles: over the loader's threshold for generated levels
    std::vector<float> rest, up;
    for (u32 y = 0; y <= n; ++y)
        for (u32 x = 0; x <= n; ++x) {
            const float p[3] = {float(x) * 0.03f, 0.1f * std::sin(float(x) * 0.2f) * std::cos(float(y) * 0.15f), float(y) * 0.03f};
            rest.insert(rest.end(), p, p + 3);
            up.insert(up.end(), {p[0], p[1] + (p[0] > 3.5f ? 0.3f : 0.0f), p[2]});
        }
    std::vector<u32> idx;
    for (u32 y = 0; y < n; ++y)
        for (u32 x = 0; x < n; ++x) {
            const u32 a = y * (n + 1) + x;
            idx.insert(idx.end(), {a, a + n + 1, a + 1, a + 1, a + n + 1, a + n + 2});
        }
    Bytes bin;
    const auto put = [&bin](const void* p, size_t size) {
        const size_t at = bin.size();
        bin.resize(at + size);
        std::memcpy(bin.data() + at, p, size);
        return at;
    };
    const size_t vbytes = rest.size() * 4, ibytes = idx.size() * 4;
    const size_t o_rest = put(rest.data(), vbytes), o_up = put(up.data(), vbytes), o_idx = put(idx.data(), ibytes);
    const std::string count = std::to_string((n + 1) * (n + 1)), max = "[" + std::to_string(n * 0.03f) + ",1,4.2]";
    const auto view = [&](size_t o, size_t size) { return "{\"buffer\":0,\"byteOffset\":" + std::to_string(o) + ",\"byteLength\":" + std::to_string(size) + "}"; };
    const auto pos = [&](int v) {
        return "{\"bufferView\":" + std::to_string(v) + ",\"componentType\":5126,\"count\":" + count + ",\"type\":\"VEC3\",\"min\":[0,-1,0],\"max\":" + max + "}";
    };
    std::string json = "{\"asset\":{\"version\":\"2.0\"},\"scene\":0,\"scenes\":[{\"nodes\":[0,1]}],"
                       "\"nodes\":[{\"name\":\"body\",\"mesh\":0},{\"name\":\"deployed\",\"mesh\":1,\"extras\":{\"gt3r\":{\"layer\":\"" + layer + "\"}}}],"
                       "\"meshes\":[{\"primitives\":[{\"attributes\":{\"POSITION\":0},\"indices\":2,\"material\":0}]},"
                       "{\"primitives\":[{\"attributes\":{\"POSITION\":1},\"indices\":2,\"material\":0}]}],"
                       "\"materials\":[{\"name\":\"trim\",\"pbrMetallicRoughness\":{\"baseColorFactor\":[0.5,0.5,0.5,1]}}],"
                       "\"accessors\":[" + pos(0) + "," + pos(1) + ",{\"bufferView\":2,\"componentType\":5125,\"count\":" + std::to_string(idx.size()) +
                       ",\"type\":\"SCALAR\"}],\"bufferViews\":[" + view(o_rest, vbytes) + "," + view(o_up, vbytes) + "," + view(o_idx, ibytes) +
                       "],\"buffers\":[{\"byteLength\":" + std::to_string(bin.size()) + "}]}";
    while (json.size() % 4) json += ' ';
    Bytes out;
    const auto u32le = [&out](u32 v) {
        out.resize(out.size() + 4);
        gt3r::wr32(out, out.size() - 4, v);
    };
    out.insert(out.end(), {'g', 'l', 'T', 'F'});
    u32le(2), u32le(u32(12 + 8 + json.size() + 8 + bin.size()));
    u32le(u32(json.size())), out.insert(out.end(), {'J', 'S', 'O', 'N'}), out.insert(out.end(), json.begin(), json.end());
    u32le(u32(bin.size())), out.insert(out.end(), {'B', 'I', 'N', 0}), out.insert(out.end(), bin.begin(), bin.end());
    return out;
}

} // namespace

// With levels the loader generates for a single-level body, the pose pairs with the file's own level: the part moves up
// close, and the generated far levels show it at rest.
TEST(glb_speed_parts_generated_lods) {
    const Bytes glb = plain_grid_glb("speed_part_0");
    gt3r::GlbOptions opt;
    opt.generate_lods = true;
    const auto rest = gt3r::load_glb(glb, opt);
    int far = 0;
    for (const auto& m : rest.meshes) far += m.lod > 0 ? 1 : 0;
    CHECK(far > 0); // (the body did get generated levels)
    const auto poses = race::speed_poses(glb, opt, rest);
    CHECK(poses.size() == 1);
    if (poses.size() != 1) return;
    const auto& end = poses[0].model;
    CHECK(end.meshes.size() == rest.meshes.size());
    bool raised = false;
    for (size_t i = 0; i < rest.meshes.size() && i < end.meshes.size(); ++i) {
        if (rest.meshes[i].lod > 0) {
            CHECK(end.meshes[i].vertices.empty()); // (a generated level: nothing to pair, drawn at rest)
            continue;
        }
        CHECK(end.meshes[i].indices == rest.meshes[i].indices);
        for (size_t v = 0; v < rest.meshes[i].vertices.size(); ++v)
            raised = raised || end.meshes[i].vertices[v].pos[1] > rest.meshes[i].vertices[v].pos[1] + 0.2f;
    }
    CHECK(raised);
    // Without generated levels the pose pairs mesh for mesh, as before.
    opt.generate_lods = false;
    const auto plain = gt3r::load_glb(glb, opt);
    const auto plain_poses = race::speed_poses(glb, opt, plain);
    CHECK(plain_poses.size() == 1 && plain_poses[0].model.meshes.size() == plain.meshes.size());
}

namespace {

namespace scene = gt3r::scene;

// A material's lighting as the VU draws it: ambient, diffuse and specular (hundredths) and the highlight's exponent.
using Lit = std::tuple<int, int, int, int>;

int exponent(float shininess) { return shininess < 6 ? 4 : shininess < 12 ? 8 : 16; } // (view3d.cpp)

Lit lit_of(const scene::Material& m) {
    return {int(std::lround(m.ambient[0] * 100)), int(std::lround(m.diffuse[0] * 100)), int(std::lround(m.specular[0] * 100)),
            exponent(m.shininess)};
}

Lit lit_of(const gt3r::GlbRoleLook& l) {
    return {int(std::lround(l.ambient * 100)), int(std::lround(l.diffuse * 100)), int(std::lround(l.specular * 100)),
            exponent(l.shininess)};
}

std::string describe(const Lit& l) {
    char b[80];
    std::snprintf(b, sizeof b, "ambient %.2f diffuse %.2f specular %.2f exponent %d", std::get<0>(l) / 100.0,
                  std::get<1>(l) / 100.0, std::get<2>(l) / 100.0, std::get<3>(l));
    return b;
}

using Tri = std::array<long, 9>; // corners, millimetres

Tri tri_at(const scene::Mesh& mesh, u32 i) {
    Tri t{};
    const auto& T = mesh.transform;
    for (u32 j = 0; j < 3; ++j) {
        const float* v = mesh.vertices[mesh.indices[i + j]].pos;
        for (size_t a = 0; a < 3; ++a) t[3 * j + a] = std::lround((T[a] * v[0] + T[4 + a] * v[1] + T[8 + a] * v[2] + T[12 + a]) * 1000);
    }
    return t;
}

template <class K> K mode(const std::map<K, int>& votes) {
    K best{};
    int n = -1;
    for (const auto& [k, v] : votes)
        if (v > n) best = k, n = v;
    return best;
}

} // namespace

TEST(glb_body_role_looks_disc) {
    Disc* disc = nullptr;
    for (const auto& d : test::discs())
        if (d->info().game == Game::GT4 && !disc) disc = d.get();
    if (!disc) SKIP("needs the Gran Turismo 4 disc (GT4R_DISC)");
    // Per kind: each (car, distinct material set)'s most common state votes once.
    std::map<std::pair<Lit, int>, int> painted, glass, rim;
    std::map<Lit, int> other;
    std::map<float, int> lamp;
    std::map<std::pair<float, float>, int> rows;
    size_t cars = 0;
    for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
        if (e.path.compare(0, 8, "car/lod/") != 0 || e.path.find('.') != std::string::npos) continue;
        const Bytes f = disc->volume().read(e);
        if (!car::CarFile::is_car(f)) continue;
        const car::CarFile c = car::CarFile::parse(f);
        const u32 paints = std::max(1u, c.body_paint && c.body_paint < f.size() ? car::paint_count(ByteSpan(f).subspan(c.body_paint)) : 1u);
        ++cars;
        std::set<std::map<Tri, Lit>> sets;
        for (u32 paint = 0; paint < paints && paint < 12; ++paint) {
            scene::Model m;
            try {
                m = race::race_body_and_rim(f, paint, 0);
            } catch (const std::exception&) {
                continue;
            }
            std::map<Tri, int> env; // the reflection passes' vertex weight by the triangle they cover
            for (const scene::Mesh& mesh : m.meshes)
                for (const scene::Primitive& p : mesh.primitives)
                    if ((p.flags & scene::kEnvironmentMap) && p.index_count) {
                        ++rows[{p.env_c0[0], p.env_c1[0]}];
                        for (u32 i = p.first_index; i + 2 < p.first_index + p.index_count; i += 3)
                            env[tri_at(mesh, i)] = int(mesh.vertices[mesh.indices[i]].color & 0xFF);
                    }
            std::array<std::map<std::pair<Lit, int>, int>, 3> kinds;
            std::map<Lit, int> here_other;
            std::map<float, int> here_lamp;
            std::map<Tri, Lit> sig;
            for (const scene::Mesh& mesh : m.meshes) {
                const bool wheel = mesh.name == "wheel";
                for (const scene::Primitive& p : mesh.primitives) {
                    if (!p.index_count || !p.material.valid ||
                        (p.flags & (scene::kEnvironmentMap | scene::kDepthOnly | scene::kAlphaOnly | scene::kUnlit | scene::kAdditive)))
                        continue;
                    const Lit lit = lit_of(p.material);
                    const float glow = std::max({p.material.emission[0], p.material.emission[1], p.material.emission[2],
                                                 p.material.lamp_emission[0], p.material.lamp_emission[1], p.material.lamp_emission[2]});
                    for (u32 i = p.first_index; i + 2 < p.first_index + p.index_count; i += 3) {
                        const Tri t = tri_at(mesh, i);
                        sig[t] = lit;
                        const auto it = env.find(t);
                        const int w = it == env.end() ? -1 : it->second;
                        if (glow > 0) ++here_lamp[glow];
                        else if (wheel) {
                            if (w >= 0) ++kinds[2][{lit, w}];
                        } else if (p.flags & scene::kAlphaBlend) ++kinds[1][{lit, w}];
                        else if (w >= 0) ++kinds[0][{lit, w}];
                        else ++here_other[lit];
                    }
                }
            }
            if (!sets.insert(sig).second) continue;
            if (!kinds[0].empty()) ++painted[mode(kinds[0])];
            if (!kinds[1].empty()) ++glass[mode(kinds[1])];
            if (!kinds[2].empty()) ++rim[mode(kinds[2])];
            if (!here_other.empty()) ++other[mode(here_other)];
            if (!here_lamp.empty()) ++lamp[mode(here_lamp)];
        }
    }
    const auto p = mode(painted), g = mode(glass), r = mode(rim);
    const Lit o = mode(other);
    const float l = mode(lamp);
    const auto rw = mode(rows);
    std::printf("  %zu cars\n  paint: %s, reflection %d / 255\n  glass: %s, reflection %d / 255\n"
                "  reflective rims: %s, reflection %d / 255\n  the rest: %s\n  lamps: emission %.2f\n  pass rows %.2f, %.2f\n",
                cars, describe(p.first).c_str(), p.second, describe(g.first).c_str(), g.second, describe(r.first).c_str(), r.second,
                describe(o).c_str(), l, rw.first, rw.second);
    for (auto* votes : {&painted, &glass, &rim}) {
        std::vector<std::pair<int, std::pair<Lit, int>>> v;
        for (const auto& [k, n] : *votes) v.push_back({n, k});
        std::sort(v.rbegin(), v.rend());
        for (size_t i = 0; i < v.size() && i < 6; ++i)
            std::printf("    %4d  %s, %d\n", v[i].first, describe(v[i].second.first).c_str(), v[i].second.second);
        std::printf("    --\n");
    }
    CHECK(cars > 500);
    const gt3r::GlbRoleLooks looks = race::own_body_looks();
    const auto weight = [](float w) { return int(std::lround(w * 255)); };
    CHECK(p.first == lit_of(looks.paint) && p.second == weight(looks.paint.reflection));
    CHECK(g.first == lit_of(looks.glass) && g.second == weight(looks.glass.reflection));
    CHECK(r.first == lit_of(looks.metal) && r.second == weight(looks.metal.reflection));
    CHECK(o == lit_of(looks.plain));
    CHECK(l == looks.lamp.emission && l == looks.brake_lamp.emission);
    CHECK(rw.first == 1 && rw.second == 0); // the rows own_body passes, which the course's factors take the place of
}
