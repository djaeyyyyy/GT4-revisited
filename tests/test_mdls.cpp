// The model set converter on a made-up set, then on the discs of GT4R_DISC.

#include "test_framework.h"

#include "formats/model/gtm1.h"
#include "formats/model/gtm1_writer.h"
#include "render/view3d.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/formats/model/model_script.h"

#include <cmath>
#include <cstddef>
#include <cstring>
#include <cstdio>
#include <map>
#include <set>
#include <string>

using namespace gt4r;

namespace {

void put16(Bytes& b, size_t o, u32 v) { b[o] = u8(v), b[o + 1] = u8(v >> 8); }
void put32(Bytes& b, size_t o, u32 v) { std::memcpy(b.data() + o, &v, 4); }
void putf(Bytes& b, size_t o, float f) { std::memcpy(b.data() + o, &f, 4); }
void word(Bytes& b, u32 v) {
    b.resize(b.size() + 4);
    put32(b, b.size() - 4, v);
}
void unpack(Bytes& b, u32 vn, u32 vl, u32 addr, u32 count, std::initializer_list<int> values, bool masked = false) {
    word(b, (0x60u | vn << 2 | vl | (masked ? 0x10u : 0u)) << 24 | count << 16 | 0x8000u | addr);
    for (int v : values) {
        if (vl == 1) b.push_back(u8(v)), b.push_back(u8(v >> 8));
        else b.push_back(u8(v));
    }
    while (b.size() & 3) b.push_back(0);
}

// One model drawing one shape of one packed packet: a strip of four vertices.
Bytes make_set() {
    Bytes b(0x200, 0);
    std::memcpy(b.data(), "MDLS", 4);
    put16(b, 0x16, 1), put16(b, 0x18, 1), put16(b, 0x1A, 1);
    put32(b, 0x38, 0x80), put32(b, 0x3C, 0xB0), put32(b, 0x40, 0xC0), put32(b, 0x44, 0x1F0);
    // Model record: radius 2, centre (0, 1, 0), program at 0x110.
    putf(b, 0x80 + 0x08, 2.0f), putf(b, 0x80 + 0x10, 1.0f);
    put32(b, 0x80 + 0x18, 0x110);
    put32(b, 0xB0, 0x140); // the shape
    putf(b, 0xC0 + 0x10, 0.5f), putf(b, 0xC0 + 0x40, 16.0f); // a material: diffuse red 0.5, shininess
    // The program: the script, a register switch whose first branch draws shape 0 between a
    // callback and a cull-face command, the other branch nothing.
    const u8 program[] = {0x43, 0x4D, 0x05, 0x00, 0x02, 0x05, 0x00, 0x08, 0x00, 0x00, // 0x110: switch -> 0x11A, 0x11D
                          0x59, 0x27, 0x4F, 0x04, 0x00, 0x4E, 0x00};                   // 0x11A: callback, face, draw 0, face, end
    std::memcpy(b.data() + 0x110, program, sizeof program);
    b[0x110 + 5] = 0x05, b[0x110 + 6] = 0x00; // rel of branch 0, from 0x115: 0x11A
    b[0x110 + 7] = 0x09, b[0x110 + 8] = 0x00; // rel of branch 1, from 0x117: 0x120 (the end)
    // The shape: scale 0.01, kind 1 with packed data, one packet.
    putf(b, 0x140 + 4, 0.01f);
    put16(b, 0x140 + 8, 0x4081), put16(b, 0x140 + 10, 1), put16(b, 0x140 + 12, 4), put16(b, 0x140 + 14, 2);
    Bytes p;
    word(p, 0x6801C0C0); // GIF tag: 4 vertices, a strip
    word(p, 0x00008004), word(p, 0x301E4000), word(p, 0x00001412);
    unpack(p, 2, 1, 0x00, 4, {100, 0, 0, 100, 200, 0, -100, 0, 0, -100, 200, 0}); // positions x 0.01
    unpack(p, 2, 2, 0x80, 4, {0, 0, 127, 0, 0, 127, 0, 0, 127, 0, 0, 127});       // normals / 127
    unpack(p, 1, 1, 0x40, 2, {0, 0, 4096, 0});                                    // two coordinates, 16 bits
    word(p, 0x30000000), word(p, 2048), word(p, 2048), word(p, 0), word(p, 0);    // STROW 2048, 2048
    word(p, 0x05000001);                                                          // STMOD 1: offsets from the row
    unpack(p, 1, 2, 0x42, 2, {-128, 127, 0, -100});                               // two more as bytes: 1920, 2175; 2048, 1948
    word(p, 0x05000000);
    word(p, 0x20000000), word(p, 0x3F3F3F3F);
    word(p, 0x7202C040), p.push_back(1), p.push_back(6), p.push_back(0), p.push_back(0); // strips: one of 4 vertices
    while (p.size() & 15) p.push_back(0);
    put32(b, 0x140 + 0x10, 0x20), put16(b, 0x140 + 0x14, u32(p.size() / 16)), put16(b, 0x140 + 0x16, 1 << 9);
    b.resize(0x160);
    b.insert(b.end(), p.begin(), p.end());
    while (b.size() & 15) b.push_back(0);
    // (No texture lists: count 0.)
    put32(b, 0x44, 0);
    put32(b, 0x10, u32(b.size()));
    return b;
}

bool near(float a, float b) { return std::fabs(a - b) < 1e-5f; }

// Equal in every bit in what the options below decode: the vertices, the indices, the primitives in their order, the pictures.
bool same_model(const gt3r::scene::Model& a, const gt3r::scene::Model& b) {
    if (a.name != b.name || a.meshes.size() != b.meshes.size() || a.textures.size() != b.textures.size()) return false;
    for (size_t i = 0; i < a.textures.size(); ++i) {
        const gt3r::scene::Texture &s = a.textures[i], &t = b.textures[i];
        if (s.name != t.name || s.width != t.width || s.height != t.height || s.clamp_u != t.clamp_u || s.clamp_v != t.clamp_v || s.no_mips != t.no_mips ||
            s.nearest != t.nearest || !(s.rgba == t.rgba))
            return false;
    }
    const auto bits = [](const auto& x, const auto& y) { return std::memcmp(&x, &y, sizeof x) == 0; };
    for (size_t i = 0; i < a.meshes.size(); ++i) {
        const gt3r::scene::Mesh &x = a.meshes[i], &y = b.meshes[i];
        if (x.name != y.name || x.lod != y.lod || x.node != y.node || !bits(x.transform, y.transform) || x.vertices.size() != y.vertices.size() ||
            x.indices != y.indices || x.primitives.size() != y.primitives.size())
            return false;
        for (size_t k = 0; k < x.vertices.size(); ++k)
            if (!bits(x.vertices[k], y.vertices[k])) return false;
        for (size_t k = 0; k < x.primitives.size(); ++k) {
            const gt3r::scene::Primitive &p = x.primitives[k], &q = y.primitives[k];
            if (p.first_index != q.first_index || p.index_count != q.index_count || p.texture != q.texture || p.flags != q.flags || !bits(p.alpha_ref, q.alpha_ref) ||
                std::memcmp(&p.material, &q.material, offsetof(gt3r::scene::Material, valid)) != 0 || p.material.valid != q.material.valid ||
                p.material.specular_local != q.material.specular_local || p.env_rows != q.env_rows || !bits(p.env_c0, q.env_c0) || !bits(p.env_c1, q.env_c1) ||
                p.env_kind != q.env_kind || !bits(p.under_ref, q.under_ref) || !bits(p.under_alpha, q.under_alpha) || !bits(p.uv_region, q.uv_region) ||
                p.fog_own != q.fog_own || !bits(p.fog_rgb, q.fog_rgb))
                return false;
        }
    }
    return true;
}

} // namespace

TEST(mdls_becomes_gtm1) {
    const Bytes set = make_set();
    CHECK(mdls::is_mdls(set));
    const mdls::Header h = mdls::read_header(set);
    CHECK(h.models == 1 && h.shapes == 1 && h.materials == 1 && h.texture_lists == 0);
    CHECK(mdls::find_model_sets(set) == std::vector<size_t>{0});

    mdls::ConvertStats st;
    const Bytes block = mdls::to_gtm1(set, &st);
    CHECK(st.shapes == 1 && st.packets == 1 && st.packed_packets == 1 && st.unknown_unpacks == 0);
    CHECK(st.replaced_commands == 5); // the script, the switch, the callback, the two face commands

    const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
    CHECK(g.nodes.size() == 1 && g.chunks.size() == 1 && g.materials.size() == 1);
    CHECK(near(g.spheres[0][1], 1.0f) && near(g.spheres[0][3], 2.0f));
    CHECK(near(g.materials[0].rows[1][0], 0.5f) && near(g.materials[0].shininess, 16.0f));
    CHECK((g.chunks[0].flags & 0xFF) == 1 && g.chunks[0].packets.size() == 1);
    // The program draws the shape once (the switch's first branch).
    const std::vector<gt3r::gtm1::Draw> draws = g.run(0);
    CHECK(draws.size() == 1 && draws[0].chunk == 0);
    // The packet's vertices as floats.
    const gt3r::gtm1::DecodedPacket p = g.decode_packet(g.chunks[0].packets[0]);
    CHECK(p.vertices.size() == 4 && p.strips == std::vector<u32>{4} && p.has_normals && p.has_uv);
    if (p.vertices.size() == 4) {
        CHECK(near(p.vertices[0].pos[0], 1.0f) && near(p.vertices[1].pos[1], 2.0f) && near(p.vertices[2].pos[0], -1.0f));
        CHECK(near(p.vertices[0].normal[2], 1.0f));
        CHECK(near(p.vertices[1].uv[0], 1.0f) && near(p.vertices[1].uv[1], 0.0f));
        CHECK(near(p.vertices[2].uv[0], 1920.0f / 4096) && near(p.vertices[2].uv[1], 2175.0f / 4096));
        CHECK(near(p.vertices[3].uv[0], 2048.0f / 4096) && near(p.vertices[3].uv[1], 1948.0f / 4096));
    }
    // The whole set through the shared decoder.
    const gt3r::scene::Model m = mdls::build_model(set);
    CHECK(m.meshes.size() == 1 && m.meshes[0].indices.size() == 6);
    // The same from a conversion kept for several builds.
    mdls::Converted converted(set, mdls::Scene{});
    CHECK(same_model(converted.build({}, ""), m) && same_model(converted.build({}, ""), m));

    // A truncated block and a program with a command no table has.
    bool threw = false;
    try {
        mdls::read_header(ByteSpan(set).first(0x100));
    } catch (const FormatError&) {
        threw = true;
    }
    CHECK(threw);
    Bytes bad = set;
    bad[0x110] = 0x7F;
    threw = false;
    try {
        mdls::to_gtm1(bad);
    } catch (const FormatError&) {
        threw = true;
    }
    CHECK(threw);

    // The reflection factors: 0x57 (constant) and 0x56 (the draw's) become GTM1's 0x36 / 0x32 in a copy of the
    // program, C1 = -0 marking the constant ones; the jump between them is aimed again.
    Bytes factors = set;
    const u8 program[] = {0x57, 0x08, 0x02, 0x00, 0x04, 0x00, 0x56, 0x04, 0x00, 0x00}; // 0x111: jump over the end to 0x114
    std::memset(factors.data() + 0x110, 0, 0x20);
    std::memcpy(factors.data() + 0x110, program, sizeof program);
    const Bytes factors_block = mdls::to_gtm1(factors);
    const gt3r::gtm1::Gtm1 fg = gt3r::gtm1::Gtm1::parse(factors_block);
    const std::vector<gt3r::gtm1::Draw> fd = fg.run(0);
    CHECK(fd.size() == 2);
    if (fd.size() == 2) {
        CHECK(fd[0].env_c0[0] == 1 && fd[0].env_c1[0] == 0 && std::signbit(fd[0].env_c1[0]));
        CHECK(fd[1].env_c0[0] == 1 && fd[1].env_c1[0] == 0 && !std::signbit(fd[1].env_c1[0]));
    }
}

// A GTM1 block as a model set (mdls::from_gtm1): the same triangles, positions and colors decoded through both, the model
// records' spheres the block's; its texture sets carried as they are.
TEST(mdls_from_gtm1) {
    gt3r::gtm1::Source s;
    s.materials.push_back(Bytes(0x50, 0));
    for (int n = 0; n < 2; ++n) {
        gt3r::gtm1::SourceChunk c;
        gt3r::gtm1::SourcePacket p;
        p.gif = {0, 0x3005u << 15, 0x5}; // (a strip, Gouraud, no texture)
        p.strips = {4};
        p.pos = {{0, 0, float(n)}, {1, 0, float(n)}, {0, 1, float(n)}, {1, 1, float(n) + 0.5f}};
        p.colors = {{0x40, 0x80, 0xFF, 0x80}, {1, 2, 3, 0x80}, {0x10, 0x20, 0x30, 0x80}, {0xFF, 0, 0, 0x80}};
        c.packets.push_back(p);
        s.chunks.push_back(std::move(c));
        gt3r::gtm1::SourceNode node;
        node.sphere = {0.5f, 0.5f, float(n), 1.0f + float(n)};
        node.program = {{0x04, {u8(n)}, 0}, {0x00, {}, 0}};
        s.nodes.push_back(std::move(node));
    }
    const Bytes g = gt3r::gtm1::write_gtm1(s);
    const Bytes m = mdls::from_gtm1(g);
    const mdls::Header h = mdls::read_header(m);
    CHECK(h.models == 2 && h.shapes == 2 && h.materials == 1 && h.texture_lists == 0 && !h.script && h.size == m.size());
    float r;
    std::memcpy(&r, m.data() + h.model_table + 0x28 + 0x08, 4);
    CHECK(r == 2.0f && gt3r::rd32(m, h.model_table + 0x1C) == ~0u);
    const gt3r::scene::Model a = gt3r::gtm1::decode_gtm1(g, {}, "gtm1"), b = mdls::build_model(m);
    CHECK(a.meshes.size() == b.meshes.size() && a.meshes.size() == 2);
    for (size_t i = 0; i < a.meshes.size() && i < b.meshes.size(); ++i) {
        CHECK(a.meshes[i].indices.size() == b.meshes[i].indices.size() && a.meshes[i].vertices.size() == b.meshes[i].vertices.size());
        for (size_t v = 0; v < a.meshes[i].vertices.size() && v < b.meshes[i].vertices.size(); ++v) {
            CHECK(std::equal(a.meshes[i].vertices[v].pos, a.meshes[i].vertices[v].pos + 3, b.meshes[i].vertices[v].pos));
            CHECK(a.meshes[i].vertices[v].color == b.meshes[i].vertices[v].color);
        }
    }
    // With texture sets: each where the list says, whole, at 64-byte steps; data that is no set is refused.
    auto set_of = [](u8 fill) {
        Bytes t(0x40, fill);
        std::memcpy(t.data(), "Tex1", 4);
        gt3r::wr32(t, 0x0C, u32(t.size()));
        return t;
    };
    s.texsets = {set_of(1), set_of(2)}, s.texset_table = {1, 0, 1};
    const Bytes w = mdls::from_gtm1(gt3r::gtm1::write_gtm1(s));
    const mdls::Header wh = mdls::read_header(w);
    CHECK(wh.texture_lists == 1 && wh.texture_sets == 3 && wh.shapes == 2 && wh.size == w.size());
    const u32 list = gt3r::rd32(w, wh.texture_table);
    for (u32 i = 0; i < 3; ++i) {
        const u32 at = gt3r::rd32(w, list + 4 * i);
        const Bytes& want = s.texsets[s.texset_table[i]];
        CHECK((at & 63) == 0 && at + want.size() <= w.size() && std::equal(want.begin(), want.end(), w.begin() + at));
    }
    s.texsets = {Bytes(16, 0)}, s.texset_table = {0};
    bool refused = false;
    try {
        mdls::from_gtm1(gt3r::gtm1::write_gtm1(s));
    } catch (const FormatError&) {
        refused = true;
    }
    CHECK(refused);
}

TEST(disc_models_decode) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        // Every tire, wing and prize object, and a car body with its textures.
        size_t sets = 0, built = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            const bool wanted = e.path.compare(0, 5, "tire/") == 0 || e.path.compare(0, 5, "wing/") == 0 || e.path.compare(0, 12, "piece/prize/") == 0;
            if (!wanted) continue;
            const Bytes data = disc->volume().read(e);
            for (size_t off : mdls::find_model_sets(data)) {
                ++sets;
                mdls::Options o;
                o.textures = false;
                built += !mdls::build_model(ByteSpan(data).subspan(off), o).meshes.empty();
            }
        }
        CHECK(sets > 200 && built == sets);
        const gt3r::Volume::Entry* car = disc->volume().find("car/lod/ac__0014");
        CHECK(car != nullptr);
        if (!car) continue;
        const Bytes data = disc->volume().read(*car);
        const std::vector<size_t> found = mdls::find_model_sets(data);
        CHECK(found.size() >= 3);
        const gt3r::scene::Model body = mdls::build_model(ByteSpan(data).subspan(found[0]));
        size_t triangles = 0;
        for (const gt3r::scene::Mesh& m : body.meshes) triangles += m.indices.size() / 3;
        CHECK(triangles > 3000 && body.textures.size() > 20);
        gt3r::scene::Model b = body;
        b.compute_bounds();
        CHECK(b.bounds_max[2] - b.bounds_min[2] > 3.0f && b.bounds_max[2] - b.bounds_min[2] < 5.0f); // a car's length in metres
        // A body whose program draws reflection passes with its constant factors (0x57) and the draw's (0x56).
        if (const gt3r::Volume::Entry* civic = disc->volume().find("car/lod/hond0077")) {
            const Bytes cd = disc->volume().read(*civic);
            const Bytes block = mdls::to_gtm1(ByteSpan(cd).subspan(mdls::find_model_sets(cd).at(0)));
            const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
            size_t plain = 0, by_draw = 0;
            for (const gt3r::gtm1::Draw& d : g.run(0))
                if ((g.chunks[d.chunk].flags & 0x1F) == 2) (std::signbit(d.env_c1[0]) ? plain : by_draw)++;
            CHECK(plain >= 1 && by_draw > plain);
            // Every car's sets convert, the programs that switch the factors copied.
            size_t sets = 0, converted = 0;
            for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
                if (e.path.compare(0, 8, "car/lod/") != 0 || e.path.find('.') != std::string::npos) continue;
                const Bytes data = disc->volume().read(e);
                for (size_t off : mdls::find_model_sets(data)) try {
                        ++sets;
                        converted += !mdls::to_gtm1(ByteSpan(data).subspan(off)).empty();
                    } catch (const std::exception& x) {
                        std::printf("  %s +0x%zx: %s\n", e.path.c_str(), off, x.what());
                    }
            }
            CHECK(sets > 2000 && converted == sets);
            std::printf("  hond0077: %zu reflection passes by the draw's factors, %zu constant\n", by_draw, plain);
        }
    }
}

// Every 20th race car's sets, built from one conversion a scene with the pictures shared (as CarVisual does) and each build
// on its own: the same models.
TEST(disc_shared_conversions_build_the_same) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        size_t seen = 0, builds = 0, differ = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 8, "car/lod/") != 0 || e.path.find('.') != std::string::npos || seen++ % 20 != 0) continue;
            const Bytes f = disc->volume().read(e);
            gt3r::gtm1::SharedBuilds shared;
            for (size_t at : mdls::find_model_sets(f)) {
                const ByteSpan set = ByteSpan(f).subspan(at);
                const mdls::Header h = mdls::read_header(set);
                for (int brake = 0; brake < 2; ++brake) {
                    mdls::Scene sc;
                    sc.resolve_callbacks = true;
                    sc.callback_values[0] = brake;
                    sc.outside_sets[mdls::kWheelFaceSlot] = h.texture_sets > u32(mdls::kWheelFaceSet) ? mdls::kWheelFaceSet : -1;
                    mdls::Converted converted(set, sc, &shared);
                    for (u32 model = 0; model < h.models; ++model)
                        for (int lod = 0; lod < 3; ++lod) {
                            gt3r::gtm1::Options o;
                            o.node = int(model);
                            o.run.lod = lod;
                            o.run.texture_lod = h.texture_lists > 1 ? lod & 1 : 0;
                            o.program_alpha_test = o.weighted_reflection = o.gs_mip_levels = o.program_cull = true;
                            ++builds;
                            if (same_model(converted.build(o, "set"), mdls::build_model(set, o, sc, "set"))) continue;
                            ++differ;
                            std::printf("  %s +0x%zx model %u level %d differs\n", e.path.c_str(), at, model, lod);
                        }
                }
            }
        }
        std::printf("  %zu builds compared\n", builds);
        CHECK(differ == 0);
        ran |= builds > 0;
    }
    if (!ran) SKIP("no Gran Turismo 4 disc");
}

TEST(course_container_reads) {
    // A made-up course: the table, a model set in slot 1, an environment block in slot 32.
    Bytes file(course::kSlotCount * 4, 0);
    const Bytes set = make_set();
    put32(file, 4 * course::kSlotWorld, u32(file.size()));
    file.insert(file.end(), set.begin(), set.end());
    while (file.size() & 0xFF) file.push_back(0);
    put32(file, 4 * course::kSlotEnv, u32(file.size()));
    Bytes env(0x80, 0);
    std::memcpy(env.data(), "Env0", 4);
    putf(env, 0x38, 2.0f);
    file.insert(file.end(), env.begin(), env.end());
    CHECK(course::CourseFile::looks_like_course(file));
    const course::CourseFile c = course::CourseFile::parse(file);
    CHECK(c.sections().size() == 2 && c.find(course::kSlotWorld) && c.find(course::kSlotWorld)->tag == "MDLS");
    CHECK(c.section(file, course::kSlotEnv).size() == 0x80 && c.section(file, course::kSlotSky).empty());
    CHECK(course::scenery_color_scale(c.section(file, course::kSlotEnv)) == 2.0f);
    CHECK(course::scenery_color_scale({}) == 1.0f);
    // The frame's second multiply as a blend's weight (0x4A2808): trunc(128 f), 0 .. 255; none (128) without the block.
    CHECK(course::scenery_multiply_fix({}) == 128 && course::scenery_multiply_fix(c.section(file, course::kSlotEnv)) == 0);
    putf(env, 0x3C, 0.9999977f);
    CHECK(course::scenery_multiply_fix(env) == 127);
    putf(env, 0x3C, 1.0f);
    CHECK(course::scenery_multiply_fix(env) == 128);
    putf(env, 0x3C, 3.0f);
    CHECK(course::scenery_multiply_fix(env) == 255);
    // The smoke picture's division (Env0 +0x914 / +0x91C): the larger divisor, each 1 under 1 or over 64; 1 without them.
    CHECK(course::smoke_picture_division({}) == 1 && course::smoke_picture_division(env) == 1);
    Bytes smoke_env(0x920, 0);
    std::memcpy(smoke_env.data(), "Env0", 4);
    CHECK(course::smoke_picture_division(smoke_env) == 1);
    put32(smoke_env, 0x914, 2), put32(smoke_env, 0x91C, 2);
    CHECK(course::smoke_picture_division(smoke_env) == 2);
    put32(smoke_env, 0x914, 0x3F800000), put32(smoke_env, 0x91C, 4); // (a stored 1.0f counts as 1)
    CHECK(course::smoke_picture_division(smoke_env) == 4);
    put32(smoke_env, 0x91C, u32(-3));
    CHECK(course::smoke_picture_division(smoke_env) == 1);
    // The smoke's blend (Env0 +0x918): as stored; 0x44 (the normal blend) without it.
    CHECK(course::smoke_blend({}) == 0x44);
    put32(smoke_env, 0x918, 0x48);
    CHECK(course::smoke_blend(smoke_env) == 0x48);
    const gt3r::scene::Model m = course::build_course_model(file);
    CHECK(m.meshes.size() == 1 && m.meshes[0].name.compare(0, 6, "world/") == 0);
    CHECK(!course::CourseFile::looks_like_course(set));
}

TEST(disc_courses_decode) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        size_t courses = 0, with_road = 0, fix127 = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            CHECK(course::CourseFile::looks_like_course(data));
            const course::CourseFile c = course::CourseFile::parse(data);
            ++courses;
            with_road += c.find(course::kSlotRunway) && c.find(course::kSlotRunway)->tag == "RNW4";
            CHECK(c.find(course::kSlotEnv) && c.find(course::kSlotEnv)->tag == "Env0");
            // Env0 +0x3C: 0.9999977 (0x3F7FFFDA) on 103 courses, the frame's second multiply at FIX 127 (as the original's GS dump of
            // Tsukuba shows it); 1.0 or a step over on Paris, Route 5 and its club layout (and their reverse layouts) and ss_snow: 128.
            const int fix = course::scenery_multiply_fix(c.section(data, course::kSlotEnv));
            CHECK(fix == 127 || fix == 128);
            fix127 += fix == 127;
            if (e.path == "crs/tsukuba") {
                course::ModelOptions o;
                o.textures = false;
                gt3r::scene::Model m = course::build_course_model(data, o);
                CHECK(m.meshes.size() > 500);
                // A two-kilometre circuit: its scenery spans several hundred metres either way.
                CHECK(m.bounds_max[0] - m.bounds_min[0] > 500 && m.bounds_max[0] - m.bounds_min[0] < 5000);
            }
        }
        const size_t own = test::spec_ii(*disc) ? 1 : 0; // (Spec II's Circuit Valencia, its Env0's 0.9999984)
        CHECK(courses == 110 + own && with_road == courses);
        CHECK(fix127 == 103 + own);
    }
}

// The courses with a smaller picture of the tire smoke (Env0 +0x914 / +0x91C over 1, CourseScene::smoke_division): `ss_gion` and
// `tsukuba_wet` on the Gran Turismo 4 discs, `route5` and `route5r` on Prologue's (its `midfield` holds 1.0f there, read as 1).
TEST(course_smoke_divisions_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        std::set<std::string> reduced;
        size_t courses = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const course::CourseFile c = course::CourseFile::parse(data);
            const int d = course::smoke_picture_division(c.section(data, course::kSlotEnv));
            ++courses;
            if (d != 1) {
                CHECK(d == 2);
                reduced.insert(e.path.substr(4));
            }
        }
        if (!courses) continue;
        const std::set<std::string> want = disc->info().game == Game::Prologue ? std::set<std::string>{"route5", "route5r"}
                                                                                : std::set<std::string>{"ss_gion", "tsukuba_wet"};
        CHECK(reduced == want);
    }
}

// The tire smoke's blend (Env0 +0x918, course::smoke_blend): 0x48 (added) on `tsukuba_wet` alone, 0x44 on the rest; Prologue
// none added, its `midfield` holding 68.0f.
TEST(course_smoke_blends_disc) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        std::map<std::string, s32> other;
        std::set<std::string> added;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            const s32 b = course::smoke_blend(course::CourseFile::parse(data).section(data, course::kSlotEnv));
            if (b == 0x48) added.insert(e.path.substr(4));
            else if (b != 0x44) other[e.path.substr(4)] = b;
        }
        for (const auto& [name, b] : other) std::printf("  %s: +0x918 = 0x%X\n", name.c_str(), unsigned(b));
        if (disc->info().game == Game::Prologue) { // (its `midfield` holds 68.0f: the normal blend all the same)
            CHECK(added.empty());
            CHECK((other == std::map<std::string, s32>{{"midfield", s32(0x42880000)}}));
        } else {
            CHECK(other.empty());
            CHECK(added == std::set<std::string>{"tsukuba_wet"});
        }
    }
}

TEST(runway_reads_and_finds_the_road) {
    // A made-up road: a 20 x 10 m slope of two cells, each two triangles, split at x = 10 by a
    // tree of depth 1.
    Bytes d(0xA0, 0);
    std::memcpy(d.data(), "RNW4", 4);
    put32(d, 0x10, 4);
    putf(d, 0x14, 123.0f);
    putf(d, 0x20, 0), putf(d, 0x24, 0), putf(d, 0x28, 0), putf(d, 0x2C, 20), putf(d, 0x30, 2), putf(d, 0x34, 10);
    put16(d, 0x3A, 1), put16(d, 0x46, 6), put16(d, 0x48, 4), put16(d, 0x4A, 2), put16(d, 0x4C, 1);
    auto at = [&](size_t header) {
        while (d.size() & 15) d.push_back(0);
        put32(d, header, u32(d.size()));
        return d.size();
    };
    size_t o = at(0x5C); // grid: one place at (5, 0.5, 5)
    d.resize(o + 0x10, 0);
    putf(d, o, 5), putf(d, o + 4, 0.5f), putf(d, o + 8, 5), putf(d, o + 12, 1.5f);
    o = at(0x74); // vertices: x 0, 10, 20 at z 0 and 10; the height rises with x (y = x / 10)
    d.resize(o + 6 * 0x10, 0);
    for (int i = 0; i < 6; ++i) putf(d, o + 0x10 * size_t(i), float(10 * (i % 3))), putf(d, o + 0x10 * size_t(i) + 4, float(i % 3)), putf(d, o + 0x10 * size_t(i) + 8, float(10 * (i / 3)));
    o = at(0x78);
    d.resize(o + 4 * 0x0C, 0);
    const u16 tris[4][3] = {{0, 1, 3}, {1, 4, 3}, {1, 2, 4}, {2, 5, 4}};
    for (int t = 0; t < 4; ++t) {
        for (int k = 0; k < 3; ++k) put16(d, o + 0x0C * size_t(t) + 2 * size_t(k), tris[t][k]);
        d[o + 0x0C * size_t(t) + 7] = u8(t >= 2 ? 8 : 0); // the far cell is another kind
    }
    const size_t lists = at(0x94); // (the clusters' triangle lists; the header slot is not read)
    d.resize(lists + 8, 0);
    put16(d, lists, 0), put16(d, lists + 2, 1), put16(d, lists + 4, 2), put16(d, lists + 6, 3);
    o = at(0x7C);
    d.resize(o + 2 * 0x10, 0);
    put16(d, o, 2), put32(d, o + 8, u32(lists));
    put16(d, o + 0x10, 2), put32(d, o + 0x18, u32(lists + 4));
    o = at(0x80);
    d.push_back(u8(0 << 6 | 31)); // split x at 0 + 20 x 31.5 / 64 = 9.84
    put32(d, 0x08, u32(d.size()));

    const course::Runway r = course::Runway::parse(d);
    CHECK(r.version == 4 && r.length == 123.0f && r.vertices.size() == 6 && r.triangles.size() == 4 && r.clusters.size() == 2);
    CHECK(r.grid.size() == 1 && r.grid[0].pos.x == 5 && r.grid[0].heading == 1.5f);
    CHECK(r.cluster_at(3, 5) == 0 && r.cluster_at(15, 5) == 1);
    float y = 0;
    int tri = -1;
    CHECK(r.height_at(5, 5, 10, y, &tri) && std::fabs(y - 0.5f) < 1e-4f && tri <= 1);
    CHECK(r.height_at(15, 2, 10, y, &tri) && std::fabs(y - 1.5f) < 1e-4f && tri >= 2 && r.triangles[size_t(tri)].kind == 8);
    CHECK(!r.height_at(25, 5, 10, y));     // off the road
    CHECK(!r.height_at(15, 2, 1.0f, y));   // the road there is above the limit
    CHECK(course::make_road_mesh(r).indices.size() == 12);
}

TEST(runway_light_at_crossing) {
    // A sunlit road above a tunnel. The tree splits just above the middle of the road's height range.
    course::Runway r;
    r.min = {0, 0, 0};
    r.max = {8, 20, 8};
    r.vertices = {
        {{0, 0, 0}, -1, 0, 0}, {{0, 0, 8}, -1, 0, 0}, {{8, 0, 0}, -1, 0, 0},
        {{0, 20, 0}, -1, 255, 127}, {{0, 20, 8}, -1, 255, 127}, {{8, 20, 0}, -1, 255, 127},
    };
    r.triangles = {{{0, 1, 2}}, {{3, 4, 5}}};
    r.tree_depth = 1;
    r.tree = {1 << 6 | 32};
    r.clusters = {{{0}}, {{1}}};
    r.index_triangles();

    CHECK(r.cluster_at(2, 2) == -1);
    CHECK(r.cluster_at(2, 2, 0) == 0 && r.cluster_at(2, 2, 20) == 1);
    float y, sun, sky;
    int tri = -1;
    CHECK(r.height_at(2, 2, 21, y, &tri) && y == 20 && tri == 1);
    CHECK(r.light_at(2, 2, 21, sun, sky) && sun == 1 && sky == 1);
    CHECK(r.height_at(2, 2, 1, y, &tri) && y == 0 && tri == 0);
    CHECK(r.light_at(2, 2, 1, sun, sky) && sun == 0 && sky == 0);
    CHECK(!r.height_at(2, 2, -1, y));
}

TEST(disc_roads_read) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        size_t roads = 0, grids_on_road = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            const course::CourseFile c = course::CourseFile::parse(data);
            const course::Runway r = course::Runway::parse(c.section(data, course::kSlotRunway));
            ++roads;
            CHECK(r.length > 100 && r.length < 30000 && !r.triangles.empty() && !r.checkpoints.empty());
            float y;
            if (!r.grid.empty() && r.height_at(r.grid[0].pos.x, r.grid[0].pos.z, r.grid[0].pos.y + 2, y)) ++grids_on_road;
            if (e.path == "crs/tsukuba") CHECK(r.length > 2000 && r.length < 2200); // a two-kilometre lap (the file: 2115.1 m)
        }
        CHECK(roads == (test::spec_ii(*disc) ? 111 : 110) && grids_on_road > 90);
    }
}

TEST(paint_patches_apply) {
    const Bytes set = make_set();
    // Two paints of two patches: the material's diffuse red and its shininess.
    Bytes pat(0x20 + 16, 0);
    std::memcpy(pat.data(), "Pat0", 4);
    put16(pat, 0x10, 2), put16(pat, 0x12, 2);
    auto patch = [&](size_t slot, u32 target, float value) {
        put32(pat, 0x20 + 4 * slot, u32(pat.size()));
        pat.resize(pat.size() + 12, 0);
        put32(pat, pat.size() - 12, target), put32(pat, pat.size() - 8, 4), putf(pat, pat.size() - 4, value);
    };
    patch(0, 0xC0 + 0x10, 0.25f), patch(1, 0xC0 + 0x40, 8.0f);
    patch(2, 0xC0 + 0x10, 0.75f), patch(3, 0xC0 + 0x40, 32.0f);
    CHECK(car::paint_count(pat) == 2 && car::paint_count(set) == 0);
    Bytes file(0x80, 0);
    std::memcpy(file.data(), "CAR4", 4), put32(file, 0x18, 0x80);
    file.insert(file.end(), set.begin(), set.end());
    for (u32 paint = 0; paint < 2; ++paint) {
        const Bytes painted = car::painted_file(file, pat, paint);
        const Bytes block = mdls::to_gtm1(ByteSpan(painted).subspan(0x80));
        const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
        CHECK(near(g.materials[0].rows[1][0], paint ? 0.75f : 0.25f) && near(g.materials[0].shininess, paint ? 32.0f : 8.0f));
    }
    CHECK(car::painted_file(file, pat, 5) == file); // no such paint: as stored
}

// A paint goes on the car file as the game puts it on the file it loaded: the body's patches from its table, the wheels' from
// theirs; a patch past the body's end lands in the part after it, an entry of 0 is no patch.
TEST(paint_goes_on_body_and_wheels) {
    const Bytes set = make_set();
    const auto table = [](const std::vector<std::vector<std::pair<u32, u32>>>& paints) { // {target (~0: none), value}
        Bytes pat(0x20 + 4 * paints.size() * paints[0].size(), 0);
        std::memcpy(pat.data(), "Pat0", 4);
        put16(pat, 0x10, u16(paints.size())), put16(pat, 0x12, u16(paints[0].size()));
        size_t slot = 0;
        for (const auto& paint : paints)
            for (const auto& [target, value] : paint) {
                const size_t at = pat.size(), entry = 0x20 + 4 * slot++;
                if (target == ~0u) continue;
                put32(pat, entry, u32(at));
                pat.resize(at + 12, 0);
                put32(pat, at, target), put32(pat, at + 4, 4), put32(pat, at + 8, value);
            }
        return pat;
    };
    Bytes file(0x80, 0);
    std::memcpy(file.data(), "CAR4", 4);
    const u32 body = u32(file.size());
    file.insert(file.end(), set.begin(), set.end());
    const u32 wheel = u32(file.size());
    file.insert(file.end(), set.begin(), set.end());
    const u32 wheel_paint = u32(file.size());
    const Bytes wheels = table({{{0xC0, 0x11111111}}, {{0xC0, 0x22222222}}});
    file.insert(file.end(), wheels.begin(), wheels.end());
    put32(file, 0x18, body), put32(file, 0x20, wheel), put32(file, 0x24, wheel_paint);
    const u32 past = wheel - body + 0xC4; // a target past the body: in the wheels
    const Bytes pat = table({{{0xC0, 0xAAAAAAAA}, {~0u, 0}}, {{0xC0, 0xBBBBBBBB}, {past, 0xCCCCCCCC}}});
    const Bytes first = car::painted_file(file, pat, 0), second = car::painted_file(file, pat, 1);
    CHECK(first.size() == file.size() && second.size() == file.size());
    CHECK(gt3r::rd32(first, body + 0xC0) == 0xAAAAAAAA && gt3r::rd32(first, wheel + 0xC0) == 0x11111111);
    CHECK(gt3r::rd32(first, wheel + 0xC4) == gt3r::rd32(set, 0xC4));
    CHECK(gt3r::rd32(second, body + 0xC0) == 0xBBBBBBBB && gt3r::rd32(second, wheel + 0xC0) == 0x22222222 && gt3r::rd32(second, wheel + 0xC4) == 0xCCCCCCCC);
    CHECK(car::painted_file(file, pat, 9) == file); // (no such paint: as stored)
    const Bytes three = table({{{0xC0, 1}}, {{0xC0, 2}}, {{0xC0, 3}}}), third = car::painted_file(file, three, 2);
    CHECK(gt3r::rd32(third, body + 0xC0) == 3 && gt3r::rd32(third, wheel + 0xC0) == gt3r::rd32(set, 0xC0)); // (the wheels have two)
    bool refused = false;
    try {
        car::painted_file(file, table({{{u32(file.size()), 1}}}), 0); // (past the file: refused)
    } catch (const gt3r::FormatError&) {
        refused = true;
    }
    CHECK(refused);

    // A computed body color replaces the embedded table for this build alone. The wheel still uses its own paint.
    put32(file, 0x1C, u32(file.size()));
    file.insert(file.end(), pat.begin(), pat.end());
    const car::CarFile car_file = car::CarFile::parse(file);
    const Bytes normal = car::painted_file(file, three, 1), custom = car_file.painted(file, three, 1);
    CHECK(gt3r::rd32(normal, body + 0xC0) == 0xBBBBBBBB && gt3r::rd32(custom, body + 0xC0) == 2);
    CHECK(gt3r::rd32(custom, wheel + 0xC0) == 0x22222222);
}

// Every car of the database has its model's files, and their name is the string the paint rows' first word numbers.
TEST(disc_every_car_has_its_model) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        gt3r::Volume* vol = &disc->volume();
        db::SpecDb sdb(
            [vol](const std::string& path) -> std::optional<Bytes> {
                const gt3r::Volume::Entry* e = vol->find(path);
                return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
            },
            [vol](const std::string& dir) { return vol->list_dir(dir); });
        const db::Table *link = sdb.table("CAR_VARIATION_american"), *rows = sdb.table("VARIATIONamerican");
        const db::Strings* pool = sdb.strings("american_StrDB");
        if (!link || !rows || !pool) {
            std::printf("  %s: not checked (no American names)\n", disc->info().product.c_str());
            continue;
        }
        size_t cars = 0, named = 0;
        std::vector<std::string> missing;
        for (const db::CarEntry& c : sdb.cars()) {
            const ByteSpan l = link->row(c.id);
            size_t first = 0;
            if (l.size() < 4 || !rows->rows(gt3r::rd32(l, 0), first)) continue;
            ++cars;
            named += pool->at(gt3r::rd32(rows->row_at(first), 0)) == c.model;
            if (!vol->find("car/lod/" + c.model) || !vol->find("car/menu/" + c.model)) missing.push_back(c.label + " (" + c.model + ")");
        }
        for (const std::string& m : missing) std::printf("  no model: %s\n", m.c_str());
        // (one car without files in the online public test: mx5_gms_05)
        std::printf("  %zu cars, %zu named by the string, %zu without files\n", cars, named, missing.size());
        CHECK(cars > 600 && named == cars && missing.size() == (test::online_test(*disc) && !test::spec_ii(*disc) ? 1 : 0));
    }
}

// Every paint of every car file goes on, and the wheels of many cars differ from paint to paint (a paint's palettes of the rims).
TEST(disc_every_paint_goes_on) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        size_t cars = 0, paints = 0, failed = 0, wheels_by_paint = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "car/") != 0 || e.path.find('.') != std::string::npos) continue;
            const Bytes f = disc->volume().read(e);
            if (!car::CarFile::is_car(f)) continue;
            const car::CarFile c = car::CarFile::parse(f);
            const gt3r::Volume::Entry* beside = disc->volume().find(e.path + ".pat");
            const Bytes pat_file = beside ? disc->volume().read(*beside) : Bytes{};
            const ByteSpan pat = c.body_paint && c.body_paint < f.size() ? ByteSpan(f).subspan(c.body_paint) : ByteSpan(pat_file);
            const u32 n = std::max(1u, car::paint_count(pat));
            ++cars;
            Bytes rims;
            bool differ = false;
            for (u32 p = 0; p < n; ++p) try {
                    const Bytes painted = car::painted_file(f, pat, p);
                    ++paints;
                    if (!c.wheel) continue;
                    const size_t size = mdls::read_header(ByteSpan(painted).subspan(c.wheel)).size;
                    Bytes now(painted.begin() + c.wheel, painted.begin() + ptrdiff_t(c.wheel + size));
                    differ |= p > 0 && now != rims;
                    rims = std::move(now);
                } catch (const std::exception& ex) {
                    ++failed;
                    std::printf("  %s paint %u: %s\n", e.path.c_str(), p, ex.what());
                }
            wheels_by_paint += differ;
        }
        std::printf("  %zu car files, %zu paints, %zu cars whose wheels differ by paint\n", cars, paints, wheels_by_paint);
        CHECK(cars > 1000 && failed == 0 && wheels_by_paint > 500);
    }
}

TEST(disc_cars_assemble) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        gt3r::Volume* vol = &disc->volume();
        db::SpecDb sdb(
            [vol](const std::string& path) -> std::optional<Bytes> {
                const gt3r::Volume::Entry* e = vol->find(path);
                return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
            },
            [vol](const std::string& dir) { return vol->list_dir(dir); });
        db::SpecDb::WheelLayout l;
        CHECK(sdb.car_wheels("ac_427_sc_66", l));
        CHECK(near(l.wheelbase, 2.286f) && near(l.tire_diameter[0], 0.610f) && near(l.tire_diameter[1], 0.620f));
        CHECK(near(l.tire_width[0], 0.245f) && near(l.tire_width[1], 0.275f) && near(l.outer_width[0], 1.684f));
        car::Wheels w;
        w.wheelbase = l.wheelbase;
        for (int k = 0; k < 2; ++k) w.outer_width[k] = l.outer_width[k], w.tire_diameter[k] = l.tire_diameter[k], w.tire_width[k] = l.tire_width[k];
        const Bytes file = vol->read(*vol->find("car/lod/ac__0014"));
        const Bytes pat = vol->read(*vol->find("car/lod/ac__0014.pat"));
        CHECK(car::CarFile::is_car(file) && car::paint_count(pat) == 16);
        car::Options o;
        o.textures = false;
        const gt3r::scene::Model whole = car::build_car(file, pat, &w, o, "cobra");
        size_t tires = 0, wheels = 0;
        for (const gt3r::scene::Mesh& m : whole.meshes) tires += m.name == "tire", wheels += m.name == "wheel";
        CHECK(tires == 4 && wheels == 4);
        // The tires stand on the ground and stay within the car's width.
        CHECK(std::fabs(whole.bounds_min[1]) < 0.15f && whole.bounds_max[0] < 0.95f && whole.bounds_min[0] > -0.95f);
        // Every car has wheel data and a file that parses.
        // (The online public test's database has a row with no model and no specifications, mx5_gms_05; Spec II gives it both.)
        size_t ok = 0, modeled = 0;
        const std::vector<db::CarEntry> cars = sdb.cars();
        for (const db::CarEntry& c : cars) {
            db::SpecDb::WheelLayout each;
            const gt3r::Volume::Entry* e = vol->find("car/lod/" + c.model);
            modeled += e != nullptr;
            if (!e || !sdb.car_wheels(c.label, each)) continue;
            ok += each.wheelbase > 1.0f && each.wheelbase < 4.5f && each.tire_diameter[0] > 0.3f && each.tire_width[0] > 0.08f;
        }
        CHECK(ok + 3 >= modeled && modeled + (test::online_test(*disc) && !test::spec_ii(*disc) ? 1 : 0) == cars.size()); // (all but the three oldest cars, whose wheels are narrower than the check allows)
        std::printf("  %zu of %zu cars have a wheel layout\n", ok, cars.size());
    }
}

// A car body's brake lamps by script (bmw_0002): the lit lenses drawn under 0x54 with the alpha `gtala`, which the script sets
// 1 while `brake` is above 0: hidden with the brake off, drawn with it on (more triangles), every register 0 as before (still).
TEST(disc_brake_lamps_by_script) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("car/lod/bmw_0002");
        if (!e) continue;
        const Bytes f = disc->volume().read(*e);
        const std::vector<size_t> sets = mdls::find_model_sets(f);
        if (sets.empty()) continue;
        const ByteSpan body = ByteSpan(f).subspan(sets[0]);
        const mdls::Script script = mdls::Script::parse(body);
        CHECK(!script.empty() && script.host_cell("brake") >= 0);
        auto triangles = [&](float brake) {
            mdls::Options o;
            o.model = 0, o.textures = false;
            const std::pair<std::string, float> hosts[] = {{"brake", brake}};
            o.scene.registers = mdls::still_registers(script, hosts);
            size_t n = 0;
            for (const auto& m : mdls::build_model(body, o).meshes) n += m.indices.size() / 3;
            return n;
        };
        const size_t off = triangles(0), on = triangles(1);
        std::printf("  bmw_0002: %zu triangles with the brake off, %zu on\n", off, on);
        CHECK(off > 0 && on > off);
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// The bodies whose lenses the script lights (`brake` read, 27 race bodies): with the brake off only blended shapes are left
// out; every shape drawn without blending shows as it does with the brake on (the AC 427's plate, drawn after its lens under
// the same zero-alpha colour scale: issue #46).
TEST(disc_brake_lamps_by_script_keep_opaque) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        size_t bodies = 0;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 8, "car/lod/") != 0 || e.path.find('.') != std::string::npos) continue;
            const Bytes f = disc->volume().read(e);
            const std::vector<size_t> sets = mdls::find_model_sets(f);
            if (sets.empty()) continue;
            const ByteSpan body = ByteSpan(f).subspan(sets[0]);
            if (!mdls::read_header(body).script) continue;
            mdls::Script script;
            try {
                script = mdls::Script::parse(body);
            } catch (const std::exception&) {
                continue;
            }
            if (script.host_cell("brake") < 0) continue;
            struct Count {
                size_t opaque = 0, blended = 0;
            };
            auto count = [&](float brake) {
                mdls::Options o;
                o.model = 0, o.textures = false;
                const std::pair<std::string, float> hosts[] = {{"brake", brake}};
                o.scene.registers = mdls::still_registers(script, hosts);
                Count c;
                for (const auto& m : mdls::build_model(body, o).meshes)
                    for (const auto& p : m.primitives) ((p.flags & gt3r::scene::kAlphaBlend) ? c.blended : c.opaque) += p.index_count / 3;
                return c;
            };
            const Count off = count(0), on = count(1);
            if (off.opaque != on.opaque || off.blended > on.blended)
                std::printf("  %s: brake off %zu opaque, %zu blended; on %zu, %zu\n", e.path.c_str(), off.opaque, off.blended, on.opaque, on.blended);
            CHECK(off.opaque == on.opaque && off.blended <= on.blended);
            if (e.path == "car/lod/ac__0014") CHECK(off.blended < on.blended); // (its lenses: lit only with the brake on)
            ++bodies;
        }
        std::printf("  %zu bodies light their lenses by script\n", bodies);
        CHECK(bodies >= 27);
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// Tail lamps lit by the brake ramp (docs/formats/model.md "Brake lamps", issue #285). Every body a race draws (car/lod,
// car/open, car/menu), built as a race builds it (its first paint, model 0, the wheels' and parts' switches left out) with
// the brake off and on, by day and at night: which light their lit lenses by lamp materials (flag bit 0, lit only by the
// car's brake ramp: DrawItem::lamp x their lamp emission), which by lenses of their own emission, and where else lamp
// materials are drawn. The Impreza Rally Car '99 (subr0006): its lit case adds lamp materials alone.
TEST(disc_tail_lamps_by_lamp_materials) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume* vol = &disc->volume();
        struct Count {
            size_t triangles = 0, lamp = 0, lamp_self_lit = 0;
        };
        auto count = [&](ByteSpan body, int brake, int lamp_level) {
            gt3r::gtm1::Options o;
            o.node = 0;
            mdls::Scene sc;
            sc.resolve_callbacks = true, sc.callback_default = 0;
            sc.callback_values[0] = brake, sc.callback_values[7] = lamp_level;
            for (u16 id = 11; id <= 18; ++id) sc.callback_values[id] = 99;
            for (u16 id = 20; id <= 39; ++id) sc.callback_values[id] = 99;
            Count n;
            for (const auto& m : mdls::build_model(body, o, sc, "body").meshes)
                for (const auto& p : m.primitives) {
                    n.triangles += p.index_count / 3;
                    const float* le = p.material.lamp_emission;
                    if (le[0] + le[1] + le[2] <= 0) continue;
                    n.lamp += p.index_count / 3;
                    const float* em = p.material.emission;
                    if (em[0] + em[1] + em[2] > 0) n.lamp_self_lit += p.index_count / 3;
                }
            return n;
        };
        for (const char* folder : {"car/lod/", "car/open/", "car/menu/"}) {
            size_t bodies = 0, by_lamp = 0, by_own = 0, both = 0, none = 0, by_script = 0, lamp_off = 0, lamp_night = 0, failed = 0;
            std::string off_list, night_list, none_list;
            for (const gt3r::Volume::Entry& e : vol->entries()) {
                if (e.path.rfind(folder, 0) != 0 || e.path.find('.') != std::string::npos) continue;
                const Bytes f = vol->read(e);
                if (!car::CarFile::is_car(f)) continue;
                try {
                    const car::CarFile c = car::CarFile::parse(f);
                    const gt3r::Volume::Entry* pe = vol->find(e.path + ".pat");
                    const Bytes pat_file = pe ? vol->read(*pe) : Bytes{};
                    const ByteSpan pat = c.body_paint && c.body_paint < f.size() ? ByteSpan(f).subspan(c.body_paint) : ByteSpan(pat_file);
                    Bytes painted;
                    ByteSpan body = ByteSpan(f).subspan(c.body);
                    if (car::paint_count(pat)) painted = car::painted_file(f, pat, 0), body = ByteSpan(painted).subspan(c.body);
                    const Count off = count(body, 0, 0), on = count(body, 1, 0), night = count(body, 0, 1);
                    const std::string name = e.path.substr(std::strlen(folder));
                    ++bodies;
                    const size_t added = on.triangles > off.triangles ? on.triangles - off.triangles : 0;
                    const bool lamp = on.lamp > off.lamp, own = added > on.lamp - off.lamp;
                    by_lamp += lamp && !own, by_own += own && !lamp, both += lamp && own;
                    // (a body whose script lights its lenses: disc_brake_lamps_by_script; one with lamp materials drawn
                    // whatever the brake: those, lit by the ramp alone)
                    bool script_lit = false;
                    if (mdls::read_header(body).script) try {
                            script_lit = mdls::Script::parse(body).host_cell("brake") >= 0;
                        } catch (const std::exception&) {
                        }
                    if (!lamp && !own && script_lit) ++by_script;
                    else if (!lamp && !own && !off.lamp) ++none, none_list += " " + name;
                    if (off.lamp) ++lamp_off, off_list += " " + name;
                    if (night.lamp > off.lamp) ++lamp_night, night_list += " " + name;
                    CHECK(on.lamp_self_lit == 0);
                    if (e.path == "car/lod/subr0006") CHECK(off.lamp == 0 && on.lamp > 0 && added == on.lamp);
                } catch (const std::exception&) {
                    ++failed;
                }
            }
            std::printf("  %s %zu bodies: lit lenses of lamp materials %zu, of their own emission %zu, both %zu, by script %zu; lamp"
                        " materials with the brake off %zu, more at night %zu; no brake lamps at all %zu; %zu not built\n",
                        folder, bodies, by_lamp, by_own, both, by_script, lamp_off, lamp_night, none, failed);
            if (!off_list.empty()) std::printf("    with the brake off:%s\n", off_list.c_str());
            if (!night_list.empty()) std::printf("    more at night:%s\n", night_list.c_str());
            if (!none_list.empty()) std::printf("    no brake lamps at all:%s\n", none_list.c_str());
        }
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// Lamp materials are the car bodies' alone (docs/formats/model.md "Lamp materials"): no wheel (wheel/lod, wheel/menu, the car
// files' own sets), wing (wing/lod, wing/menu) or character model draws one, so the brake ramp on a car's other items changes
// nothing.
TEST(disc_lamp_materials_only_on_bodies) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume* vol = &disc->volume();
        // Every model of a model set, every switch at its first case: its lamp materials' triangles.
        auto lamps = [](ByteSpan set) {
            size_t n = 0;
            const mdls::Header h = mdls::read_header(set);
            for (u32 model = 0; model < h.models; ++model) {
                gt3r::gtm1::Options o;
                o.node = int(model);
                mdls::Scene sc;
                sc.resolve_callbacks = true, sc.callback_default = 0;
                for (const auto& m : mdls::build_model(set, o, sc, "part").meshes)
                    for (const auto& p : m.primitives) {
                        const float* le = p.material.lamp_emission;
                        if (le[0] + le[1] + le[2] > 0) n += p.index_count / 3;
                    }
            }
            return n;
        };
        for (const char* folder : {"wheel/lod/", "wheel/menu/", "wing/lod/", "wing/menu/", "character/", "car/lod/"}) {
            size_t files = 0, sets = 0, with = 0, failed = 0;
            std::string list;
            const bool cars = std::strcmp(folder, "car/lod/") == 0;
            for (const gt3r::Volume::Entry& e : vol->entries()) {
                const bool mdl = e.path.size() > 4 && e.path.compare(e.path.size() - 4, 4, ".mdl") == 0; // (the characters)
                if (e.path.rfind(folder, 0) != 0 || (e.path.find('.') != std::string::npos && !mdl)) continue;
                const Bytes f = vol->read(e);
                std::vector<ByteSpan> parts;
                if (cars) { // (the car files' own wheel sets)
                    if (!car::CarFile::is_car(f)) continue;
                    const car::CarFile c = car::CarFile::parse(f);
                    if (c.wheel && c.wheel < f.size()) parts.push_back(ByteSpan(f).subspan(c.wheel));
                } else {
                    for (size_t at : mdls::find_model_sets(f)) parts.push_back(ByteSpan(f).subspan(at));
                }
                ++files;
                size_t n = 0;
                for (ByteSpan set : parts) try {
                        n += lamps(set), ++sets;
                    } catch (const std::exception&) {
                        ++failed;
                    }
                if (n) ++with, list += " " + e.path.substr(std::strlen(folder));
            }
            std::printf("  %s%s: %zu files, %zu model sets, %zu with lamp materials, %zu sets not built%s%s\n", folder,
                        cars ? " (their wheel sets)" : "", files, sets, with, failed, list.empty() ? "" : ":", list.c_str());
            CHECK(with == 0);
        }
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// The cars' moving parts (docs/formats/model.md "What a car's script reads"): the 1886 Benz's three turns by register (0x48)
// with the program's matrix there, their shapes split off by Scene::turned; the pace car's blend weight (0x4C) by register.
TEST(disc_car_moving_parts) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        auto body_of = [&](const char* path) {
            const gt3r::Volume::Entry* e = disc->volume().find(path);
            return e ? disc->volume().read(*e) : Bytes{};
        };
        const Bytes benz = body_of("car/lod/benz0001"), pace = body_of("car/lod/niss0088");
        if (benz.empty() || pace.empty()) continue;
        {
            const ByteSpan body = ByteSpan(benz).subspan(mdls::find_model_sets(benz)[0]);
            const mdls::RegisterReads reads = mdls::register_reads(body, 0);
            CHECK((reads.turns.size()) == (size_t(3)));
            CHECK(reads.weights.empty());
            // The flywheel's pivot: the translation before its turn (0, 0.459, 1.076).
            if (!reads.turns.empty()) {
                CHECK((int(reads.turns[0].op)) == (0x48));
                CHECK(std::fabs(reads.turns[0].pivot[13] - 0.459f) < 1e-3f && std::fabs(reads.turns[0].pivot[14] - 1.076f) < 1e-3f);
            }
            auto triangles = [&](int turned) {
                mdls::Options o;
                o.model = 0, o.textures = false;
                o.scene.turned = turned;
                size_t n = 0;
                for (const auto& m : mdls::build_model(body, o).meshes) n += m.indices.size() / 3;
                return n;
            };
            const size_t all = triangles(-2), rest = triangles(-1);
            size_t parts = 0;
            for (const mdls::RegisterTurn& t : reads.turns) {
                const size_t n = triangles(t.cell);
                CHECK(n > 0);
                parts += n;
            }
            std::printf("  benz0001: %zu triangles, %zu outside the turns, %zu under them\n", all, rest, parts);
            CHECK((rest + parts) == (all));
        }
        {
            const ByteSpan body = ByteSpan(pace).subspan(mdls::find_model_sets(pace)[0]);
            const mdls::RegisterReads reads = mdls::register_reads(body, 0);
            CHECK(reads.turns.empty());
            CHECK((reads.weights.size()) == (size_t(1)));
            auto moved = [&](bool by_register) {
                mdls::Options o;
                o.model = 0, o.textures = false;
                const auto a = mdls::build_model(body, o);
                if (by_register && !reads.weights.empty()) o.scene.morph_weights[reads.weights[0]] = 1.0f;
                else o.scene.morph_weight = 1.0f;
                const auto b = mdls::build_model(body, o);
                size_t n = 0;
                for (size_t i = 0; i < a.meshes.size() && i < b.meshes.size(); ++i)
                    for (size_t v = 0; v < a.meshes[i].vertices.size() && v < b.meshes[i].vertices.size(); ++v)
                        n += std::memcmp(&a.meshes[i].vertices[v], &b.meshes[i].vertices[v], sizeof(gt3r::scene::Vertex)) != 0;
                return n;
            };
            const size_t by_weight = moved(false), by_register = moved(true);
            std::printf("  niss0088: %zu vertices moved by the weight, %zu by its register's\n", by_weight, by_register);
            CHECK(by_weight > 0);
            CHECK((by_register) == (by_weight));
        }
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// The wheel flap callbacks (docs/formats/model.md "The car's callback", 1-4): the Mazda 787B's body sets its morph weight
// from wheel 1's flap (0x59 2) before its wiper, which that weight moves; every race body that calls them listed.
TEST(disc_car_wheel_flaps) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* e787 = disc->volume().find("car/lod/mazd0013");
        if (!e787) continue;
        const Bytes file = disc->volume().read(*e787);
        const ByteSpan body = ByteSpan(file).subspan(mdls::find_model_sets(file)[0]);
        const mdls::RegisterReads reads = mdls::register_reads(body, 0);
        CHECK((reads.weights.size()) == (size_t(1)));
        if (reads.weights.size() == 1) {
            CHECK((reads.weights[0]) == (u16(mdls::kWheelFlapCell + 1)));
            mdls::Options o;
            o.model = 0, o.textures = false;
            const auto a = mdls::build_model(body, o);
            o.scene.morph_weights[reads.weights[0]] = 1.0f;
            const auto b = mdls::build_model(body, o);
            size_t moved = 0;
            for (size_t i = 0; i < a.meshes.size() && i < b.meshes.size(); ++i)
                for (size_t v = 0; v < a.meshes[i].vertices.size() && v < b.meshes[i].vertices.size(); ++v)
                    moved += std::memcmp(&a.meshes[i].vertices[v], &b.meshes[i].vertices[v], sizeof(gt3r::scene::Vertex)) != 0;
            std::printf("  mazd0013: %zu vertices moved by wheel 1's flap\n", moved);
            CHECK(moved > 0);
        }
        // The survey: the race bodies whose programs call the flap callbacks, and the wheels.
        std::string list;
        size_t bodies = 0;
        for (const std::string& name : disc->volume().list_dir("car/lod/")) {
            if (name.find('.') != std::string::npos) continue;
            const gt3r::Volume::Entry* entry = disc->volume().find("car/lod/" + name);
            if (!entry) continue;
            const Bytes f = disc->volume().read(*entry);
            const std::vector<size_t> sets = mdls::find_model_sets(f);
            if (sets.empty()) continue;
            mdls::RegisterReads r;
            try {
                r = mdls::register_reads(ByteSpan(f).subspan(sets[0]), 0);
            } catch (const std::exception&) {
                continue;
            }
            std::string wheels;
            for (u16 c : r.weights)
                if (mdls::is_wheel_flap_cell(c)) wheels += char('0' + (c - mdls::kWheelFlapCell));
            if (wheels.empty()) continue;
            ++bodies, list += " " + name + "(" + wheels + ")";
        }
        std::printf("  %zu race bodies weigh shapes by a wheel's flap:%s\n", bodies, list.c_str());
        CHECK(bodies > 0);
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// The parts that rise with speed (docs/formats/model.md "The car's callback", 6 and 42-45): the eight race bodies whose
// programs call them are the eight cars with a speed part (sim_near_speed_part_params_and_damping_rows), and each slot's
// weight moves the part's shapes.
TEST(disc_car_speed_parts) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        std::string list;
        for (const std::string& name : disc->volume().list_dir("car/lod/")) {
            if (name.find('.') != std::string::npos) continue;
            const gt3r::Volume::Entry* entry = disc->volume().find("car/lod/" + name);
            if (!entry) continue;
            const Bytes f = disc->volume().read(*entry);
            const std::vector<size_t> sets = mdls::find_model_sets(f);
            if (sets.empty()) continue;
            const ByteSpan body = ByteSpan(f).subspan(sets[0]);
            mdls::RegisterReads r;
            try {
                r = mdls::register_reads(body, 0);
            } catch (const std::exception&) {
                continue;
            }
            std::string slots;
            for (u16 c : r.weights) {
                if (!mdls::is_speed_part_cell(c)) continue;
                mdls::Options o;
                o.model = 0, o.textures = false;
                const auto a = mdls::build_model(body, o);
                o.scene.morph_weights[c] = 1.0f;
                const auto b = mdls::build_model(body, o);
                size_t moved = 0;
                for (size_t i = 0; i < a.meshes.size() && i < b.meshes.size(); ++i)
                    for (size_t v = 0; v < a.meshes[i].vertices.size() && v < b.meshes[i].vertices.size(); ++v)
                        moved += std::memcmp(&a.meshes[i].vertices[v], &b.meshes[i].vertices[v], sizeof(gt3r::scene::Vertex)) != 0;
                CHECK(moved > 0);
                slots += " " + std::to_string(c - mdls::kSpeedPartCell) + ":" + std::to_string(moved);
            }
            if (!slots.empty()) list += " " + name + "(" + slots.substr(1) + ")";
        }
        std::printf("  race bodies with parts that rise (slot:vertices moved):%s\n", list.c_str());
        CHECK(list == " audi0013(0:160) cadi0001(0:90) chry0002(0:156) mbnz0018(0:132) mits0012(0:38 1:38 2:88 3:90) nike0001(0:294) "
                      "niss0089(0:104) vw__0008(0:72)");
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// The steering wheels and levers (docs/formats/model.md "The car's callback", 8 and 9): the race bodies whose programs turn
// shapes by them, and the triangles of each part (Scene::turned with car_turns), level 0.
TEST(disc_car_steering_wheels_and_levers) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        std::string wheels, levers;
        for (const std::string& name : disc->volume().list_dir("car/lod/")) {
            if (name.find('.') != std::string::npos) continue;
            const gt3r::Volume::Entry* entry = disc->volume().find("car/lod/" + name);
            if (!entry) continue;
            const Bytes f = disc->volume().read(*entry);
            const std::vector<size_t> sets = mdls::find_model_sets(f);
            if (sets.empty()) continue;
            const ByteSpan body = ByteSpan(f).subspan(sets[0]);
            mdls::RegisterReads r;
            try {
                r = mdls::register_reads(body, 0, true);
            } catch (const std::exception&) {
                continue;
            }
            for (const mdls::RegisterTurn& t : r.turns) {
                if (t.op != 0x06) continue;
                mdls::Options o;
                o.model = 0, o.textures = false;
                o.scene.resolve_callbacks = true;
                o.scene.car_turns = true;
                o.scene.turned = int(t.cell);
                size_t triangles = 0;
                for (const auto& mesh : mdls::build_model(body, o).meshes) triangles += mesh.indices.size() / 3;
                (t.cell == mdls::kSteeringWheelTurn ? wheels : levers) += " " + name + "(" + std::to_string(triangles) + ")";
            }
        }
        std::printf("  steering wheels (triangles):%s\n  levers:%s\n", wheels.c_str(), levers.c_str());
        // (The Fairlady 2000's program pops the matrix right after its callback 8, before any draw: nothing turns.)
        CHECK(wheels == " audi0015(2) auni0001(16) benz0001(58) bmw_0004(10) chap0002(40) chry0001(6) cthm0001(324) dmlr0001(60) jay_0001(28) "
                        "niss0055(0) pscl0001(4) pscl0002(4) suzk0008(64) toyt0047(48)");
        CHECK(levers == " benz0001(34) bmw_0004(9) chry0001(32) cthm0001(42) dmlr0001(12) jay_0001(8) pscl0001(2) pscl0002(2) toyt0047(26)");
        ran = true;
    }
    if (!ran) SKIP("no Gran Turismo 4 US disc");
}

// Seattle Reverse's lit arrows over the barrier where the overpass ends (set 2's texture 36): their colors are animated
// (docs/formats/course.md "Color animations"): they blink, shown and gone every half second, as in the original's race view
// under the overpass.
TEST(disc_course_color_animations) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        const gt3r::Volume::Entry* e = disc->volume().find("crs/r_seattle");
        if (!e) continue;
        const Bytes data = disc->volume().read(*e);
        const course::CourseFile c = course::CourseFile::parse(data);
        const Bytes block = mdls::to_gtm1(c.section(data, course::kSlotWorld));
        const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
        std::vector<gt3r::gtm1::ClutSet> sets;
        gt3r::gtm1::Options o;
        o.clut_sets = &sets;
        const gt3r::scene::Model m = gt3r::gtm1::build_model(g, o, "r_seattle");
        CHECK(sets.size() == 3);
        size_t arrows = 0, groups[2] = {};
        for (gt3r::gtm1::ClutSet& s : sets) {
            for (const gt3r::Tex1::ClutAnimation& a : s.textures.player().animations()) ++groups[a.group ? 1 : 0];
            for (u32 r : s.textures.records()) {
                const size_t t = size_t(s.first) + r;
                if (t >= m.textures.size() || m.textures[t].name != "set2_36") continue;
                ++arrows;
                // Lit texels (opaque and red: the arrows' orange) on each tenth of a second's frame over 4 s.
                size_t least = SIZE_MAX, most = 0;
                for (int k = 0; k < 40; ++k) {
                    if (k) s.textures.player().update(0.1f);
                    s.textures.refresh();
                    const std::vector<u32>* now = s.textures.rgba(r);
                    CHECK(now != nullptr);
                    if (!now) break;
                    size_t lit = 0;
                    for (u32 px : *now) lit += (px >> 24) > 0x40 && (px & 0xFF) > 0x40;
                    least = std::min(least, lit), most = std::max(most, lit);
                }
                CHECK(least == 0 && most > 100);
            }
        }
        CHECK(arrows == 1);
        CHECK(groups[0] == 12 && groups[1] == 6); // (group 1: the start signal)
        // Route 5's road reflection (slot 9) has one animated set too.
        if (const gt3r::Volume::Entry* r5 = disc->volume().find("crs/route5")) {
            const Bytes d5 = disc->volume().read(*r5);
            const course::CourseFile c5 = course::CourseFile::parse(d5);
            const Bytes reflection = mdls::to_gtm1(c5.section(d5, course::kSlotReflection));
            const gt3r::gtm1::Gtm1 g5 = gt3r::gtm1::Gtm1::parse(reflection);
            std::vector<gt3r::gtm1::ClutSet> wet;
            gt3r::gtm1::Options o5;
            o5.clut_sets = &wet;
            gt3r::gtm1::build_model(g5, o5, "route5/reflection");
            CHECK(wet.size() == 1);
        }
    }
}

// Public issue 362. The Impreza Coupe WRX type R STi Version VI's showroom grille is drawn alpha-tested with its hex
// holes cut out, and the reflection pass over it tests the destination alpha: it adds where the frame alpha is below
// 0x80 and nothing where it is 0x80. The holes keep what lies behind them per pixel: the radiator (0x80) or nothing
// (0), so the reflection adds nothing there either way. A blend over the triangle (its corners on the body around
// the grille; the radiator behind its middle and the bumper's lip behind its lower edge) let part of the reflection
// over whole triangles: large light and dark triangles across the grille.
TEST(disc_car_grille_holes_keep_all_or_nothing) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        gt3r::Volume* vol = &disc->volume();
        db::SpecDb sdb(
            [vol](const std::string& path) -> std::optional<Bytes> {
                const gt3r::Volume::Entry* e = vol->find(path);
                return e ? std::optional<Bytes>(vol->read(*e)) : std::nullopt;
            },
            [vol](const std::string& dir) { return vol->list_dir(dir); });
        std::string model;
        for (const db::CarEntry& e : sdb.cars())
            if (e.label == "impreza_coupe_wrx_sti6_99") model = e.model;
        CHECK(!model.empty());
        const gt3r::Volume::Entry* fe = model.empty() ? nullptr : vol->find("car/menu/" + model);
        CHECK(fe != nullptr);
        if (!fe) continue;
        const Bytes f = vol->read(*fe);
        const car::CarFile c = car::CarFile::parse(f);
        const gt3r::Volume::Entry* pe = vol->find("car/menu/" + model + ".pat");
        const Bytes pat_file = pe ? vol->read(*pe) : Bytes{};
        const ByteSpan pat = c.body_paint && c.body_paint < f.size() ? ByteSpan(f).subspan(c.body_paint) : ByteSpan(pat_file);
        Bytes painted;
        ByteSpan body = ByteSpan(f).subspan(c.body);
        if (car::paint_count(pat)) painted = car::painted_file(f, pat, 0), body = ByteSpan(painted).subspan(c.body);
        size_t holes = 0;
        for (int lod = 0; lod < 3; ++lod) {
            gt3r::gtm1::Options o; // (as the showroom builds its cars)
            o.program_alpha_test = true;
            o.weighted_reflection = true;
            o.gs_mip_levels = true;
            o.program_cull = true;
            o.run.lod = lod;
            const gt3r::scene::Model m = mdls::build_model(body, o, mdls::Scene{}, "impreza");
            for (const gt3r::scene::Mesh& mesh : m.meshes)
                for (const gt3r::scene::Primitive& p : mesh.primitives) {
                    constexpr u32 kReflection = gt3r::scene::kAdditive | gt3r::scene::kEnvironmentMap | gt3r::scene::kUnlit;
                    if ((p.flags & kReflection) != kReflection || !(p.flags & gt3r::scene::kDestAlphaTest) || p.under_ref < 0) continue;
                    for (u32 i = p.first_index; i + 2 < p.first_index + p.index_count; i += 3) {
                        float mid[3] = {0, 0, 0};
                        for (u32 j = 0; j < 3; ++j)
                            for (int k = 0; k < 3; ++k) mid[k] += mesh.vertices[mesh.indices[i + j]].pos[k] / 3;
                        if (std::fabs(mid[0]) > 0.47f || mid[1] < 0.4f || mid[1] > 0.66f || mid[2] > -1.8f) continue; // the grille
                        ++holes;
                        CHECK(p.under_alpha == 0.0f || p.under_alpha == 1.0f);
                    }
                }
        }
        CHECK(holes > 0);
        ran = true;
    }
    if (!ran) SKIP("needs the US disc");
}

// Public issue 413. The Mazda 787B's headlamp covers are drawn blended with the frame alpha write-masked, their picture
// clear (alpha 0) over the lamps 5 to 40 cm behind them; the reflection pass after them adds by the frame alpha. Through
// the clear texels that alpha is what the lamps and their housing left (the original shows the covers' shine over the
// lamps), not the cover's own 0, which left the lamps bare. Most reflection triangles over the covers (in front of the
// lamps) weigh their clear texels by what lies behind (none did).
TEST(disc_car_lamp_covers_reflect_what_lies_behind) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* fe = disc->volume().find("car/lod/mazd0013");
        CHECK(fe != nullptr);
        if (!fe) continue;
        const Bytes f = disc->volume().read(*fe);
        const car::CarFile c = car::CarFile::parse(f);
        const ByteSpan body = ByteSpan(f).subspan(c.body);
        {
            size_t over = 0, through = 0;
            for (int lod = 0; lod < 3; ++lod) {
                gt3r::gtm1::Options o; // (as a race builds its cars)
                o.program_alpha_test = true;
                o.weighted_reflection = true;
                o.gs_mip_levels = true;
                o.program_cull = true;
                o.run.lod = lod;
                const gt3r::scene::Model m = mdls::build_model(body, o, mdls::Scene{}, "787b");
                for (const gt3r::scene::Mesh& mesh : m.meshes)
                    for (const gt3r::scene::Primitive& p : mesh.primitives) {
                        constexpr u32 kReflection = gt3r::scene::kAdditive | gt3r::scene::kEnvironmentMap | gt3r::scene::kUnlit;
                        if ((p.flags & kReflection) != kReflection || p.texture < 0) continue;
                        for (u32 i = p.first_index; i + 2 < p.first_index + p.index_count; i += 3) {
                            float mid[3] = {0, 0, 0};
                            for (u32 j = 0; j < 3; ++j)
                                for (int k = 0; k < 3; ++k) mid[k] += mesh.vertices[mesh.indices[i + j]].pos[k] / 3;
                            // the covers: in front of the lamps (z -1.88 .. -1.83), over them
                            if (std::fabs(mid[0]) < 0.46f || std::fabs(mid[0]) > 0.9f || mid[1] < 0.12f || mid[1] > 0.43f || mid[2] > -1.9f) continue;
                            ++over;
                            if (p.under_ref == 0.0f && p.under_alpha > 0.0f) ++through;
                        }
                    }
            }
            std::printf("  %zu of %zu reflection triangles over the covers weigh their clear texels by what lies behind\n", through, over);
            CHECK(over > 0);
            CHECK(through * 2 > over);
        }
        ran = true;
    }
    if (!ran) SKIP("needs the US disc");
}

// The Celica ST185 rally car's frame over its rear window: blended pictures, drawn before the window's glass on the nearest
// level, whose clear texels must write no depth (docs/formats/model.md "Body"), in the race's file and the showroom's.
TEST(disc_car_soft_cutouts_write_no_depth_where_clear) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        for (const char* path : {"car/lod/toyt0042", "car/menu/toyt0042"}) {
            const gt3r::Volume::Entry* fe = disc->volume().find(path);
            CHECK(fe != nullptr);
            if (!fe) continue;
            const Bytes f = disc->volume().read(*fe);
            const car::CarFile c = car::CarFile::parse(f);
            gt3r::gtm1::Options o; // (as a race builds its cars)
            o.program_alpha_test = true;
            o.weighted_reflection = true;
            o.gs_mip_levels = true;
            o.program_cull = true;
            const gt3r::scene::Model m = mdls::build_model(ByteSpan(f).subspan(c.body), o, mdls::Scene{}, "st185");
            size_t frame = 0, soft = 0;
            for (const gt3r::scene::Mesh& mesh : m.meshes)
                for (const gt3r::scene::Primitive& p : mesh.primitives) {
                    constexpr u32 kBlended = gt3r::scene::kAlphaBlend | gt3r::scene::kDoubleSided;
                    if ((p.flags & kBlended) != kBlended || (p.flags & gt3r::scene::kNoDepthWrite)) continue;
                    float top = -1e9f, front = 1e9f;
                    for (u32 i = p.first_index; i < p.first_index + p.index_count; ++i) {
                        const gt3r::scene::Vertex& v = mesh.vertices[mesh.indices[i]];
                        top = std::max(top, v.pos[1]), front = std::min(front, v.pos[2]);
                    }
                    if (top < 1.2f || front < 0.75f) continue; // the frame: above the roof's height, behind it
                    ++frame;
                    constexpr u32 kSoft = gt3r::scene::kAlphaTest | gt3r::scene::kAlphaFailBlend;
                    if ((p.flags & kSoft) == kSoft && p.alpha_ref > 0.99f) ++soft;
                }
            std::printf("  %s: %zu of the frame's %zu pictures are soft cut-outs\n", path, soft, frame);
            CHECK(frame >= 3);
            CHECK(soft == frame);
        }
        ran = true;
    }
    if (!ran) SKIP("needs the US disc");
}

// Nordschleife's 512 x 512 guardrail texture packs four horizontal rail bands along V;
// primitives using the top band [0, 128/512] sit beside primitives spanning [0, 1] on the same
// barrier. Its top edge (v = 0) lies on the clamped texture border and must stay unclamped at
// grazing views so adjacent barrier segments do not jump from bright top lip to dark groove.
TEST(disc_nurburgring_barriers_region_uv) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const gt3r::Volume::Entry* fe = disc->volume().find("crs/nurburgring");
        CHECK(fe != nullptr);
        if (!fe) continue;
        const Bytes data = disc->volume().read(*fe);
        const course::CourseFile cf = course::CourseFile::parse(data);
        mdls::Scene sc;
        sc.color_scale = course::scenery_color_scale(cf.section(data, course::kSlotEnv));
        gt3r::gtm1::Options o;
        o.reflection = o.road_sheen = o.frame_alpha = o.course_env_maps = o.alpha_test = o.gs_state = true;
        const gt3r::scene::Model m = mdls::build_model(cf.section(data, course::kSlotWorld), o, sc, "nurburgring");
        size_t top_band_regions = 0;
        const float dx[2] = {16.0f / 512.0f, 1.5f / 512.0f}, dy[2] = {0.0f, 10.0f / 512.0f};
        for (const gt3r::scene::Mesh& mesh : m.meshes)
            for (const gt3r::scene::Primitive& p : mesh.primitives) {
                if (p.texture < 0 || size_t(p.texture) >= m.textures.size()) continue;
                const gt3r::scene::Texture& t = m.textures[size_t(p.texture)];
                if (t.width != 512 || t.height != 512 || !t.clamp_v) continue;
                if (p.uv_region[1] == 0.0f && std::fabs(p.uv_region[3] - 0.25f) < 1e-4f) {
                    ++top_band_regions;
                    const float size[2] = {float(t.width), float(t.height)};
                    const float top[2] = {0.5f, 0.0f}, bot[2] = {0.5f, 0.25f};
                    for (float aniso : {1.0f, 4.0f, 16.0f}) {
                        const auto ct = gt3r::render::region_uv(top, p.uv_region, size, dx, dy, aniso);
                        const auto cb = gt3r::render::region_uv(bot, p.uv_region, size, dx, dy, aniso);
                        CHECK(std::fabs(ct[1]) < 1e-6f);
                        CHECK(cb[1] < 0.25f && cb[1] >= 0.0f);
                    }
                }
            }
        CHECK(top_band_regions >= 50);
        ran = true;
    }
    if (!ran) SKIP("needs the US disc");
}

// Mazda RX-8 Concept LM Race Car '01 (mazd0003), weighted reflection (no frame-alpha path): the
// windshield's lower strip triangles meet the dashboard's reflection at 27 degrees within 1 cm and
// take none of its alpha, so every windshield reflection triangle keeps the glass texture. Parallel
// double-shell glass (alfa0007) keeps full alpha.
TEST(disc_rx8_lm_windshield_reflection_uniform) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        for (const char* path : {"car/lod/mazd0003", "car/menu/mazd0003"}) {
            const gt3r::Volume::Entry* fe = disc->volume().find(path);
            CHECK(fe != nullptr);
            if (!fe) continue;
            const Bytes f = disc->volume().read(*fe);
            const car::CarFile c = car::CarFile::parse(f);
            const int max_lod = std::string(path).find("/menu/") != std::string::npos ? 0 : 1;
            for (int lod = 0; lod <= max_lod; ++lod) {
                gt3r::gtm1::Options o;
                o.node = 0;
                o.run.lod = lod;
                o.program_alpha_test = true;
                o.weighted_reflection = true;
                o.frame_alpha_reflection = false;
                o.gs_mip_levels = true;
                o.program_cull = true;
                const gt3r::scene::Model m = mdls::build_model(ByteSpan(f).subspan(c.body), o, mdls::Scene{}, "mazd0003");
                CHECK(!m.meshes.empty());
                const gt3r::scene::Mesh& mesh = m.meshes[0];
                size_t ws_textured = 0, ws_untextured = 0;
                for (const gt3r::scene::Primitive& p : mesh.primitives) {
                    if (!(p.flags & gt3r::scene::kEnvironmentMap)) continue;
                    for (u32 i = p.first_index; i + 2 < p.first_index + p.index_count; i += 3) {
                        float mid[3] = {0, 0, 0};
                        for (u32 j = 0; j < 3; ++j)
                            for (int k = 0; k < 3; ++k) mid[k] += mesh.vertices[mesh.indices[i + j]].pos[k] / 3;
                        if (std::fabs(mid[0]) > 0.45f || mid[1] < 0.76f || mid[1] > 0.96f || mid[2] < -0.92f || mid[2] > -0.45f) continue;
                        if (p.texture >= 0) ++ws_textured;
                        else ++ws_untextured;
                    }
                }
                std::printf("  %s lod %d: windshield reflection tris: %zu textured, %zu untextured\n", path, lod, ws_textured, ws_untextured);
                CHECK(ws_textured > 0);
                CHECK(ws_untextured == 0);
            }
        }
        // Genuine parallel double-shell glass still gets full alpha (no regression).
        const gt3r::Volume::Entry* ae = disc->volume().find("car/lod/alfa0007");
        CHECK(ae != nullptr);
        if (ae) {
            const Bytes f = disc->volume().read(*ae);
            const car::CarFile c = car::CarFile::parse(f);
            gt3r::gtm1::Options o;
            o.node = 0;
            o.run.lod = 0;
            o.program_alpha_test = true;
            o.weighted_reflection = true;
            o.frame_alpha_reflection = false;
            o.gs_mip_levels = true;
            o.program_cull = true;
            const gt3r::scene::Model m = mdls::build_model(ByteSpan(f).subspan(c.body), o, mdls::Scene{}, "alfa0007");
            size_t shell_full = 0;
            for (const gt3r::scene::Mesh& mesh : m.meshes)
                for (const gt3r::scene::Primitive& p : mesh.primitives) {
                    if (!(p.flags & gt3r::scene::kEnvironmentMap) || p.texture >= 0) continue;
                    for (u32 i = p.first_index; i + 2 < p.first_index + p.index_count; i += 3) {
                        const u32 a0 = mesh.vertices[mesh.indices[i]].color >> 24;
                        const u32 a1 = mesh.vertices[mesh.indices[i + 1]].color >> 24;
                        const u32 a2 = mesh.vertices[mesh.indices[i + 2]].color >> 24;
                        if (a0 == 255 && a1 == 255 && a2 == 255) ++shell_full;
                    }
                }
            std::printf("  car/lod/alfa0007 lod 0: parallel double-shell reflection tris at full alpha: %zu\n", shell_full);
            CHECK(shell_full >= 40);
        }
        ran = true;
    }
    if (!ran) SKIP("needs the US disc");
}
