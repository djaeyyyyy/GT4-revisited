// A mod car body made in a 3D program (a plain glTF: no "gt3r" draw state, materials known by their names) is lit and
// reflects like Gran Turismo 4's own cars: own_body's looks (race::own_body_looks) are the states the disc's race bodies
// most often have for each kind of surface, measured here over every car file and each of its paints, as the engine's
// test of the same name measures Gran Turismo 3's.

#include "test_framework.h"

#include "formats/model/gltf.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_visual.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <map>
#include <set>
#include <string>
#include <tuple>

using namespace gt4r;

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
