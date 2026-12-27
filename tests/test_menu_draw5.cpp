// The menus' drawing, round five: skinned model sets and their motions (the skin blocks on made-up
// bytes, the motion clock, the GT Auto mechanic of the US disc in its stored pose and walking in),
// equalized text spread as the program does; on the discs of GT4R_DISC.

#include "test_framework.h"

#include "gt4r/formats/model/mdls.h"
#include "gt4r/formats/model/mdls_skin.h"
#include "gt4r/menu/font.h"
#include "gt4r/menu/image_pack.h"
#include "gt4r/menu/text_layout.h"
#include "vfs/vfs.h"
#include "gt4r/menu/model_motion.h"

#include <cmath>
#include <cstring>
#include <functional>

using namespace gt4r;
namespace render = gt3r::render;

namespace menu_draw5_test {

bool throws(const std::function<void()>& f) {
    try {
        f();
    } catch (const FormatError&) {
        return true;
    }
    return false;
}

void put16(Bytes& b, u32 v) { b.push_back(u8(v)), b.push_back(u8(v >> 8)); }
void putf(Bytes& b, float f) {
    u8 x[4];
    std::memcpy(x, &f, 4);
    b.insert(b.end(), x, x + 4);
}

// The packed block: a scale, the count and the normals' place, then groups of bones and 13-byte
// vertices (s16 position x scale, s8 normal / 127, s8 weights / 127).
TEST(mdls_skin_packed_block) {
    Bytes b;
    putf(b, 0.001f);
    b.push_back(3), b.push_back(0x80);
    b.push_back(0x80 | 2), b.push_back(4), b.push_back(5), b.push_back(7), b.push_back(0), b.push_back(0);
    for (int i = 0; i < 2; ++i) {
        put16(b, u32(1000 * (i + 1))), put16(b, u32(-500 & 0xFFFF)), put16(b, 0);
        b.push_back(0), b.push_back(127), b.push_back(0);
        b.push_back(100), b.push_back(27), b.push_back(0), b.push_back(0);
    }
    b.push_back(1), b.push_back(4), b.push_back(9), b.push_back(0), b.push_back(0), b.push_back(0);
    put16(b, 0), put16(b, 0), put16(b, 2000);
    b.push_back(127), b.push_back(0), b.push_back(0);
    b.push_back(127), b.push_back(0), b.push_back(0), b.push_back(0);
    const mdls::SkinBlock s = mdls::read_skin_block(b, 0, true);
    CHECK(s.dest == 0x80 && s.vertices.size() == 3 && s.end == b.size());
    CHECK(std::fabs(s.vertices[1].pos[0] - 2.0f) < 1e-5f && std::fabs(s.vertices[1].pos[1] + 0.5f) < 1e-5f);
    CHECK(s.vertices[0].bones[0] == 5 && s.vertices[0].bones[1] == 7 && std::fabs(s.vertices[0].weights[0] - 100.0f / 127) < 1e-6f);
    CHECK(s.vertices[2].bones[0] == 9 && s.vertices[2].weights[0] == 1.0f && s.vertices[2].normal[0] == 1.0f);
    b.resize(b.size() - 5);
    CHECK(throws([&] { mdls::read_skin_block(b, 0, true); }));
}

// The same block stored as VIF unpacks (the online public test's disc): 5-bit weights of 16, bones as the palette's rows (four
// each), batches of up to 32 vertices.
TEST(mdls_skin_unpacked_block) {
    Bytes b;
    putf(b, 0.001f);
    b.push_back(33), b.push_back(0x40), b.push_back(33), b.push_back(0xFD);
    b.resize(0x10, 0);
    put16(b, 0), put16(b, 0x7000), put16(b, 33), put16(b, 0x20); // (the quadwords are set below)
    const auto code = [&](u32 cmd, u32 num, u32 imm) { put16(b, imm), b.push_back(u8(num)), b.push_back(u8(cmd)); };
    const auto pad = [&] { while (b.size() & 3) b.push_back(0); };
    code(0x01, 0, 0x0104);
    int v = 0;
    for (u32 num : {32u, 1u}) {
        const int first = v;
        code(0x69, num, 0x80);
        for (u32 i = 0; i < num; ++i, ++v) put16(b, u32(100 * v)), put16(b, u32(-v & 0xFFFF)), put16(b, 0);
        pad();
        code(0x6A, num, 0x81);
        for (u32 i = 0; i < num; ++i) b.push_back(0), b.push_back(0x81), b.push_back(0);
        pad();
        code(0x6F, num, 0x82);
        for (u32 i = 0; i < num; ++i) put16(b, first + int(i) == 3 ? 14u | 2u << 5 : 16u);
        pad();
        code(0x6A, num, 0x4083);
        for (u32 i = 0; i < num; ++i) b.push_back(48), b.push_back(first + int(i) == 3 ? 64 : 0xFF), b.push_back(0xFF);
        pad();
    }
    while (b.size() & 15) b.push_back(0);
    b[0x10] = u8((b.size() - 0x20) / 16);
    const mdls::SkinBlock s = mdls::read_skin_block(b, 0, true);
    CHECK(s.dest == 0x40 && s.vertices.size() == 33 && s.end == b.size());
    if (s.vertices.size() != 33) return;
    CHECK(std::fabs(s.vertices[32].pos[0] - 3.2f) < 1e-5f && std::fabs(s.vertices[32].pos[1] + 0.032f) < 1e-6f && s.vertices[32].normal[1] == -1.0f);
    CHECK(s.vertices[0].bones[0] == 12 && s.vertices[0].bones[1] == 0 && s.vertices[0].weights[0] == 1.0f && s.vertices[0].weights[1] == 0.0f);
    CHECK(s.vertices[3].bones[1] == 16 && s.vertices[3].weights[0] == 0.875f && s.vertices[3].weights[1] == 0.125f);
    // With the identity for every bone a vertex stays in its place.
    float pos[3], normal[3];
    mdls::blend(s.vertices[3], mdls::Palette(20, gt3r::render::Mat4::identity()), pos, normal);
    CHECK(std::fabs(pos[0] - 0.3f) < 1e-6f && std::fabs(normal[1] + 1.0f) < 1e-6f);
    b[4] = 34;
    CHECK(throws([&] { mdls::read_skin_block(b, 0, true); }));
    b[4] = 33, b.resize(b.size() - 16);
    CHECK(throws([&] { mdls::read_skin_block(b, 0, true); }));
}

// Every figure on every disc (drivers, pit crews, the flagman): its vertex blocks hold as many vertices as the packets draw, each
// with bones of the set and weights that sum to one (but for a few the US disc stores otherwise, under 1 %).
TEST(disc_figures_skin_blocks) {
    size_t figures = 0;
    for (const auto& disc : test::discs())
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 10, "character/") != 0) continue;
            const Bytes file = disc->volume().read(e);
            for (size_t at : mdls::find_model_sets(file)) {
                const ByteSpan d = ByteSpan(file).subspan(at);
                const mdls::Header h = mdls::read_header(d);
                if (!h.bones) continue;
                size_t vertices = 0, off = 0;
                for (u32 s = 0; s < h.shapes; ++s) {
                    const u32 so = rd32(d, h.shape_table + 4 * size_t(s)), flags = rd16(d, so + 8);
                    if (!(flags & mdls::kShapeSkinned)) continue;
                    for (u32 k = 0; k < rd16(d, so + 10); ++k) {
                        const size_t en = so + 0x10 + 8 * size_t(k);
                        const size_t block = so + rd32(d, en) + size_t(rd16(d, en + 4)) * 16;
                        for (const mdls::SkinVertex& v : mdls::read_skin_block(d, block, (flags & mdls::kShapeSkinPacked) != 0).vertices) {
                            float sum = 0;
                            bool known = true;
                            for (size_t b = 0; b < 4; ++b) sum += v.weights[b], known &= v.bones[b] < h.bones;
                            ++vertices, off += !known || std::fabs(sum - 1.0f) > 0.02f;
                        }
                    }
                }
                if (!vertices) continue;
                ++figures;
                if (off * 100 >= vertices) std::printf("  %s %s: %zu of %zu vertices\n", disc->info().serial.c_str(), e.path.c_str(), off, vertices);
                CHECK(off * 100 < vertices);
                mdls::Options mo;
                const gt3r::scene::Model model = mdls::build_model(d, mo, "figure");
                const mdls::BoundSkin bound(model.meshes, mdls::SkinTable::of(d));
                CHECK(bound.skinned() > 0);
            }
        }
    if (!figures) SKIP("set GT4R_DISC to a disc with figures");
    std::printf("  %zu figures\n", figures);
}

// A motion's clock: time 0 until played, 1/60 s a picture, held past the end without a loop,
// back by length - loop start with one.
TEST(menu_model_motion_clock) {
    menu::MotionClock c;
    bool playing = true;
    CHECK(c.time(500, 2, 0, &playing) == 0 && !playing);
    c.play(100);
    CHECK(std::fabs(c.time(160, 2, 0.5f, &playing) - 1.0f) < 1e-6f && playing);
    CHECK(std::fabs(c.time(100 + 150, 2, 0.5f, &playing) - 1.0f) < 1e-4f && playing); // 2.5 s: 0.5 + (2.5 - 0.5) mod 1.5
    c.loop = false;
    c.time(100 + 120, 2, 0.5f, &playing);
    CHECK(playing);
    CHECK(std::fabs(c.time(100 + 400, 2, 0.5f, &playing) - 121.0f / 60) < 1e-5f && !playing);
    c.stop(130);
    CHECK(c.steps(1000) == 30);
}

std::optional<Bytes> gtauto_entry(Disc& d, const char* name) {
    const gt3r::Volume::Entry* e = d.volume().find("projects/gtmode/US/GTAutoRoot.gpb");
    if (!e) return std::nullopt;
    static Bytes file;
    file = d.volume().read(*e);
    const menu::ImagePack pack = menu::ImagePack::parse(file);
    const menu::ImagePack::Entry* en = pack.find(name);
    if (!en) return std::nullopt;
    return pack.read(*en);
}

// The mechanic: 20 bones, every skinned vertex found again in the decoded model, a man 1.8 m tall
// standing on the floor; walked in by GTAutoEntranceMotion he stands beside the car, feet down.
void check_mechanic(Disc& gt4) {
    const std::optional<Bytes> man = gtauto_entry(gt4, "image/gtmode/gtauto/pitmanFix.mdl");
    const std::optional<Bytes> walk = gtauto_entry(gt4, "image/gtmode/gtauto/GTAutoEntranceMotion.mot");
    CHECK(man && walk);
    if (!man || !walk) return;
    const std::vector<mdls::Bone> bones = mdls::read_bones(*man);
    CHECK(bones.size() == 20);
    bool pelvis = false;
    for (const mdls::Bone& b : bones) pelvis |= b.name == "PELVIS" && b.index == 19;
    CHECK(pelvis);
    const std::vector<mdls::Symbol> symbols = mdls::read_symbols(*man);
    CHECK(symbols.size() == 1 && symbols[0].name == "SKINNING" && symbols[0].value == 0);
    const mdls::SkinTable table = mdls::SkinTable::of(*man);
    CHECK(table.size() > 500);
    mdls::Options mo;
    const gt3r::scene::Model model = mdls::build_model(*man, mo, "pitman");
    size_t vertices = 0, found = 0;
    float lo = 1e9f, hi = -1e9f;
    for (const gt3r::scene::Mesh& m : model.meshes)
        for (const gt3r::scene::Vertex& v : m.vertices) {
            ++vertices, found += table.find(v.pos, v.normal) != nullptr;
            lo = std::min(lo, v.pos[1]), hi = std::max(hi, v.pos[1]);
        }
    for (const gt3r::scene::Mesh& m : model.meshes)
        for (const gt3r::scene::Primitive& p : m.primitives) {
            float y = 0; int k = 0;
            for (u32 i = p.first_index; i < p.first_index + p.index_count; ++i) y += m.vertices[m.indices[i]].pos[1], ++k;
            const gt3r::scene::Vertex& v0 = m.vertices[m.indices[p.first_index]];
            std::printf("  prim tex %d flags %x tris %u mean y %.2f uv %.2f %.2f col %08x\n", p.texture, p.flags, p.index_count / 3, double(k ? y / float(k) : 0), double(v0.uv[0]), double(v0.uv[1]), v0.color);
        }
    for (const gt3r::scene::Texture& t : model.textures) { u64 r = 0, g = 0, b = 0; for (u32 c : t.rgba) r += c & 0xFF, g += (c >> 8) & 0xFF, b += (c >> 16) & 0xFF; const u64 n = t.rgba.size() ? t.rgba.size() : 1; std::printf("  tex %ux%u avg %llu %llu %llu\n", t.width, t.height, (unsigned long long)(r / n), (unsigned long long)(g / n), (unsigned long long)(b / n)); }
    std::printf("  mechanic: %zu vertices, %zu skinned, height %.3f..%.3f, %zu textures\n", vertices, found, double(lo), double(hi), model.textures.size());
    CHECK(vertices > 1000 && found == vertices);
    CHECK(std::fabs(lo) < 0.02f && std::fabs(hi - 1.82f) < 0.03f);

    const menu::SkeletonMotion sm = menu::SkeletonMotion::parse(*walk);
    CHECK(sm.clips.size() == 1 && std::fabs(sm.length() - 8.35f) < 0.01f && sm.clips[0].channels.size() == 120);
    for (float t : {0.0f, 4.0f}) {
        const auto nodes = sm.nodes(t, render::Mat4::identity());
        CHECK(nodes.size() == 20);
        std::vector<gt3r::scene::Mesh> posed;
        CHECK(mdls::pose(model.meshes, table, menu::palette(bones, nodes), posed) == vertices);
        // Bound once and posed with the host's floats: the same vertices to within a float's rounding.
        const mdls::BoundSkin bound(model.meshes, table);
        CHECK(bound.skinned() == vertices);
        std::vector<gt3r::scene::Mesh> fast;
        bound.pose(menu::palette(bones, nodes), fast);
        bound.pose(menu::palette(bones, nodes), fast); // (again into its own meshes)
        float worst_p = 0, worst_n = 0;
        CHECK(fast.size() == posed.size());
        for (size_t mi = 0; mi < std::min(fast.size(), posed.size()); ++mi)
            for (size_t vi = 0; vi < posed[mi].vertices.size(); ++vi)
                for (int r = 0; r < 3; ++r) {
                    worst_p = std::max(worst_p, std::fabs(fast[mi].vertices[vi].pos[r] - posed[mi].vertices[vi].pos[r]));
                    worst_n = std::max(worst_n, std::fabs(fast[mi].vertices[vi].normal[r] - posed[mi].vertices[vi].normal[r]));
                }
        std::printf("  t %.0f: bound pose off by %g m, normals %g\n", double(t), double(worst_p), double(worst_n));
        CHECK(worst_p < 1e-5f && worst_n < 1e-5f);
        float plo = 1e9f, phi = -1e9f;
        for (const gt3r::scene::Mesh& m : posed)
            for (const gt3r::scene::Vertex& v : m.vertices) plo = std::min(plo, v.pos[1]), phi = std::max(phi, v.pos[1]);
        const render::Vec3 hip = nodes.at("PELVIS").transform_point({0, 0, 0});
        std::printf("  t %.0f: pelvis %.2f %.2f %.2f, height %.3f..%.3f\n", double(t), double(hip.x), double(hip.y), double(hip.z), double(plo), double(phi));
        CHECK(plo > -0.05f && plo < 0.1f && phi > 1.6f && phi < 1.9f);
    }
}
TEST(disc_gtauto_mechanic_skinned_and_walking) {
    bool any = false;
    for (const auto& disc : test::discs())
        if (disc->info().game == Game::GT4 && disc->volume().find("projects/gtmode/US/GTAutoRoot.gpb")) any = true, check_mechanic(*disc);
    if (!any) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
}

// An equalized line broken to fit ends a space short of the width, each space at most 2.5 spaces
// wide (0x245C90, 0x24600C); the last line keeps plain spaces.
TEST(disc_menu_equalized_line_spread) {
    Disc* gt4 = nullptr;
    for (const auto& disc : test::reference_discs())
        if (disc->info().game == Game::GT4) gt4 = disc;
    if (!gt4) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    gt3r::Vfs vfs(&gt4->volume());
    const std::optional<Bytes> fnt = vfs.read("font/system.fnt");
    CHECK(fnt.has_value());
    if (!fnt) return;
    const gt3r::text::FontFile fonts = menu::read_fonts(*fnt);
    const std::map<std::string, menu::FontSpacing> spacing = menu::read_font_spacing(*fnt);
    const gt3r::text::LatinFont* hn = nullptr;
    for (const auto& f : fonts.fonts)
        if (f.name == "hn_14") hn = &f;
    CHECK(hn && spacing.count("hn_14"));
    if (!hn || !spacing.count("hn_14")) return;
    menu::TextStyle st;
    st.font = hn, st.spacing = spacing.at("hn_14");
    st.align = gt3r::text::HAlign::Left, st.valign = gt3r::text::VAlign::Top;
    const float space = float(hn->glyph(' ') ? hn->glyph(' ')->advance : 0);
    auto right = [](const menu::TextLayout& l, float below) {
        float r = 0;
        for (const menu::PlacedGlyph& g : l.glyphs)
            if (g.y < below) r = std::max(r, g.x + g.w);
        return r;
    };
    const menu::TextLayout plain = menu::layout_menu_text("a complete stop. Your elapsed", st, 0, 0);
    const float natural = right(plain, 1e9f);
    st.justify_width = natural + 30;
    const menu::TextLayout wide = menu::layout_menu_text("a complete stop. Your elapsed\vtime", st, 0, 0);
    // The line's pen (plain.width and the half space a line's width leaves out) made the width less a space: its 4
    // spaces share the rest, under the cap (9 each). A line split at a hyphen ends at the width.
    const float pen = plain.width + float(int(space) / 2);
    CHECK(std::fabs(right(wide, 10) - natural - (natural + 30 - space - pen)) < 1.0f);
    const menu::TextLayout split = menu::layout_menu_text("a complete stop. Your elapsed\x0etime", st, 0, 0);
    CHECK(std::fabs(right(split, 10) - natural - (natural + 30 - pen)) < 1.0f);
    st.justify_width = natural + 400;
    const menu::TextLayout capped = menu::layout_menu_text("a complete stop. Your elapsed\vtime", st, 0, 0);
    CHECK(std::fabs(right(capped, 10) - (natural + 4 * 1.5f * space)) < 1.0f);
    const menu::TextLayout last = menu::layout_menu_text("a complete stop. Your elapsed", st, 0, 0);
    CHECK(std::fabs(right(last, 1e9f) - natural) < 0.5f);
}

// The widths of a text's beginnings from one walk are those of each beginning laid out by itself (a
// long text's line breaks are found from them: the Driving Missions' descriptions).
TEST(disc_menu_text_beginning_widths) {
    Disc* gt4 = nullptr;
    for (const auto& disc : test::reference_discs())
        if (disc->info().game == Game::GT4) gt4 = disc;
    if (!gt4) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    gt3r::Vfs vfs(&gt4->volume());
    const std::optional<Bytes> fnt = vfs.read("font/system.fnt");
    CHECK(fnt.has_value());
    if (!fnt) return;
    const gt3r::text::FontFile fonts = menu::read_fonts(*fnt);
    const std::map<std::string, menu::FontSpacing> spacing = menu::read_font_spacing(*fnt);
    const gt3r::text::LatinFont* hn = nullptr;
    for (const auto& f : fonts.fonts)
        if (f.name == "hn_14") hn = &f;
    CHECK(hn && spacing.count("hn_14"));
    if (!hn || !spacing.count("hn_14")) return;
    for (const bool one_line : {false, true}) {
        menu::TextStyle st;
        st.font = hn, st.spacing = spacing.at("hn_14"), st.scale_x = 0.85f, st.one_line = one_line;
        const std::string text = "AVATAR Wave, To ya. 100%% %C f00red%Cfff \xC3\xA9t\xC3\xA9 %Bc pad\nA longer second line\vand a third, Tokyo";
        const std::vector<std::pair<size_t, float>> widths = menu::menu_text_widths(text, st);
        CHECK(!widths.empty() && widths.back().first == text.size());
        size_t steps = 0;
        for (const auto& [end, width] : widths) {
            const float alone = menu::layout_menu_text(std::string_view(text).substr(0, end), st, 0, 0).width;
            if (width != alone) std::printf("  at %zu: %.3f, by itself %.3f\n", end, double(width), double(alone));
            CHECK(width == alone);
            ++steps;
        }
        CHECK(steps > 60);
        // In the menus a text's last letter takes its own width instead of its step.
        menu::TextStyle ahead = st;
        ahead.last_by_width = true;
        const gt3r::text::FontGlyph* g = hn->glyph('a');
        const float whole = menu::layout_menu_text("aa", st, 0, 0).width, shorter = menu::layout_menu_text("aa", ahead, 0, 0).width;
        CHECK(g && std::fabs(whole - shorter - float(int(g->advance) - int(g->width)) * st.scale_x) < 0.001f);
        CHECK(menu::layout_menu_text("aa\n", ahead, 0, 0).width == whole);
    }
}

} // namespace menu_draw5_test

// Home's shadow over the garage: ten veils, each behind the last drawn, none hiding the next from the depth buffer.
TEST(disc_home_garage_shadow_shows_all_its_veils) {
    size_t checked = 0;
    for (const auto& disc : test::discs()) {
        const gt3r::Volume::Entry* e = disc->volume().find("projects/gtmode/US/HomeRoot.gpb");
        if (!e) continue;
        const Bytes file = disc->volume().read(*e);
        const menu::ImagePack pack = menu::ImagePack::parse(file);
        const menu::ImagePack::Entry* en = pack.find("image/gtmode/home/garageShadow.mdl");
        CHECK(en);
        if (!en) continue;
        const Bytes set = pack.read(*en);
        gt3r::gtm1::Options mo;
        mo.node = 0;
        gt3r::scene::Model m = mdls::build_model(set, mo, mdls::Scene{}, "garageShadow");
        mdls::soft_draws_write_no_depth(m);
        size_t veils = 0;
        for (const gt3r::scene::Mesh& mesh : m.meshes)
            for (const gt3r::scene::Primitive& p : mesh.primitives)
                veils += (p.flags & gt3r::scene::kAlphaBlend) && (p.flags & gt3r::scene::kNoDepthWrite) && p.index_count == 6;
        CHECK(veils == 10);
        ++checked;
    }
    if (!checked) SKIP("needs a Gran Turismo 4 disc with the American pages (GT4R_DISC)");
}

// An opaque vertex keeps a draw's depth, as does a picture (its texels' alpha counts too).
TEST(model_soft_draws_write_no_depth) {
    gt3r::scene::Model m;
    m.meshes.resize(1);
    gt3r::scene::Mesh& mesh = m.meshes[0];
    const u32 colors[] = {0x2E000000u, 0x2E000000u, 0x00000000u, 0xFF000000u};
    for (u32 c : colors) {
        gt3r::scene::Vertex v{};
        v.color = c;
        mesh.vertices.push_back(v);
    }
    mesh.indices = {0, 1, 2, 1, 2, 3, 0, 1, 2};
    for (u32 k = 0; k < 3; ++k) {
        gt3r::scene::Primitive p{};
        p.first_index = 3 * k, p.index_count = 3, p.flags = gt3r::scene::kAlphaBlend, p.texture = k == 2 ? 0 : -1;
        mesh.primitives.push_back(p);
    }
    mdls::soft_draws_write_no_depth(m);
    CHECK(mesh.primitives[0].flags & gt3r::scene::kNoDepthWrite);
    CHECK(!(mesh.primitives[1].flags & gt3r::scene::kNoDepthWrite));
    CHECK(!(mesh.primitives[2].flags & gt3r::scene::kNoDepthWrite));
}

// The pad's buttons in a line are drawn at the text's scale; one the button font lacks leaves half the font's size blank
// (the online public test's Diary help line: its font has no arrows, L1 or R1).
TEST(disc_menu_text_buttons_at_the_text_scale) {
    bool any = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().game != Game::GT4) continue;
        any = true;
        gt3r::Vfs vfs(&disc->volume());
        const std::optional<Bytes> fnt = vfs.read("font/system.fnt");
        CHECK(fnt.has_value());
        if (!fnt) continue;
        const gt3r::text::FontFile fonts = menu::read_fonts(*fnt);
        const std::map<std::string, menu::FontSpacing> spacing = menu::read_font_spacing(*fnt);
        const gt3r::text::LatinFont *hn = nullptr, *pad = nullptr;
        for (const auto& f : fonts.fonts) {
            if (f.name == "hn_14") hn = &f;
            if (f.name == "Gaiji") pad = &f;
        }
        CHECK(hn && pad && spacing.count("hn_14"));
        if (!hn || !pad || !spacing.count("hn_14") || spacing.at("hn_14").gt3) continue;
        menu::TextStyle st;
        st.font = hn, st.gaiji = pad, st.spacing = spacing.at("hn_14"), st.one_line = true;
        st.scale_x = 1.15f, st.scale_y = 1.15f;
        const float plain = menu::layout_menu_text("Page  Year", st, 0, 0).width;
        for (const char code : {'e', '7'}) {
            const menu::TextLayout lay = menu::layout_menu_text(std::string("Page %B") + code + " Year", st, 0, 0);
            const gt3r::text::FontGlyph* g = pad->glyph(u32(code));
            const float step = g ? float(g->advance) : float(pad->size / 2);
            CHECK(std::fabs(lay.width - plain - step * 1.15f) < 0.01f);
            size_t drawn = 0;
            for (const menu::PlacedGlyph& p : lay.glyphs)
                if (p.font == pad) {
                    ++drawn;
                    CHECK(g && std::fabs(p.w - float(g->width) * 1.15f) < 0.01f);
                }
            CHECK(drawn == (g ? 1u : 0u));
        }
        CHECK(pad->glyph('e'));
    }
    if (!any) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
}
