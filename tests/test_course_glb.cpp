// The course .glb (formats/course/course_glb.h): the road layer's surface names, a made-up course through export and
// import, then every course of the discs of GT4R_DISC.

#include "test_framework.h"

#include "gt4r/disc/disc.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/course_glb.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/course/runway_gtrw.h"

#include "formats/model/gltf.h"
#include "formats/model/gltf_export.h"

#include <chrono>
#include <cstring>
#include <set>

using namespace gt4r;
using gt3r::course::RoadMesh;

namespace {

void put16(Bytes& d, size_t o, u16 v) { d[o] = u8(v), d[o + 1] = u8(v >> 8); }
void put32(Bytes& d, size_t o, u32 v) {
    for (size_t k = 0; k < 4; ++k) d[o + k] = u8(v >> (8 * k));
}
void putf(Bytes& d, size_t o, float f) {
    u32 v;
    std::memcpy(&v, &f, 4);
    put32(d, o, v);
}

// A made-up RNW4 road: a strip of `n` quads (2n triangles) along +z, nothing else.
Bytes make_rnw4(u32 n) {
    const u32 vertices = 2 * (n + 1), triangles = 2 * n;
    const u32 vertex_at = 0xA0, triangle_at = vertex_at + 0x10 * vertices;
    Bytes d(triangle_at + 0x0C * triangles + 8, 0);
    std::memcpy(d.data(), "RNW4", 4);
    put16(d, 0x46, u16(vertices)), put32(d, 0x74, vertex_at);
    put16(d, 0x48, u16(triangles)), put32(d, 0x78, triangle_at);
    for (u32 i = 0; i < vertices; ++i) {
        const size_t o = vertex_at + 0x10 * i;
        putf(d, o, (i & 1) ? 10.0f : 0.0f), putf(d, o + 4, 1.0f), putf(d, o + 8, 5.0f * float(i / 2));
        put16(d, o + 0x0C, 0xFFFF), d[o + 0x0E] = u8(200 + i % 50), d[o + 0x0F] = u8(0x80 | (100 + i % 20));
    }
    for (u32 q = 0; q < n; ++q)
        for (u32 h = 0; h < 2; ++h) {
            const size_t o = triangle_at + 0x0C * (2 * q + h);
            const u32 a = 2 * q;
            const u16 v[3] = {u16(a), u16(h ? a + 3 : a + 1), u16(h ? a + 2 : a + 3)};
            for (size_t k = 0; k < 3; ++k) put16(d, o + 2 * k, v[k]);
            d[o + 6] = u8(0xA0 | (q % 3)); // (bits 5-7 kept as they are)
            d[o + 7] = u8(q == 0 ? 0x01 : q == 1 ? 0x22 : 0x10);
            put32(d, o + 8, 0x12345678u + q);
        }
    for (size_t k = 0; k < 8; ++k) d[d.size() - 8 + k] = u8(0xC0 + k); // (bytes no table names)
    return d;
}

// A course file holding `road` in slot 55, with two small sections before it and one after (out of slot order).
Bytes make_course(const Bytes& road) {
    Bytes env(0x40, 0), map(0x30, 0x5A), sky(0x20, 0x33);
    std::memcpy(env.data(), "Env0", 4);
    std::memcpy(sky.data(), "XXXX", 4);
    return course::write_course_file({{course::kSlotEnv, env}, {course::kSlotRunway, road}, {course::kSlotMiniMap, map}, {2, sky}});
}

std::vector<size_t> differences(const Bytes& a, const Bytes& b) {
    std::vector<size_t> out;
    for (size_t i = 0; i < std::min(a.size(), b.size()); ++i)
        if (a[i] != b[i]) out.push_back(i);
    return out;
}

// A course .glb as an export writes it, with `road` as its road layer.
Bytes course_glb_with(ByteSpan course, const gt3r::GlbPlainLayer& road) {
    const course::CourseFile file = course::CourseFile::parse(course);
    std::vector<const course::Section*> order;
    for (const course::Section& s : file.sections()) order.push_back(&s);
    std::sort(order.begin(), order.end(), [](const course::Section* a, const course::Section* b) { return a->offset < b->offset; });
    std::vector<gt3r::GlbBlob> blobs{{"table", course.subspan(0, order[0]->offset)}};
    for (const course::Section* s : order) blobs.push_back({"slot " + std::to_string(s->slot), course.subspan(s->offset, s->size)});
    return gt3r::export_glb_layers({}, {}, blobs, {road});
}

} // namespace

TEST(course_glb_surface_names) {
    const auto& names = course::gt4_road_surfaces();
    CHECK(gt3r::course::road_surface_name(0, 0, names) == "surface tarmac");
    CHECK(gt3r::course::road_surface_name(0, 0x23, names) == "surface tarmac pit wet leaves");
    CHECK(gt3r::course::road_surface_name(4, 0x0C, names) == "surface 4 0x4 0x8");
    for (u16 m = 0; m < 32; ++m)
        for (u16 f : {0, 1, 2, 4, 8, 0x10, 0x20, 0x40, 0x80, 0xFF}) {
            const auto back = gt3r::course::parse_road_surface_name(gt3r::course::road_surface_name(m, f, names), names);
            CHECK(back && back->first == m && back->second == f);
        }
    const auto wet = gt3r::course::parse_road_surface_name("Surface_Tarmac_Wet.003", names);
    CHECK(wet && wet->first == 0 && wet->second == 2);
}

TEST(course_glb_small_course) {
    // The table describes the supplied order, including gaps, with no padding between the sections.
    Bytes expected(48 * 4, 0);
    put32(expected, 9 * 4, 48 * 4);
    put32(expected, 2 * 4, 48 * 4 + 3);
    expected.insert(expected.end(), {1, 2, 3, 4});
    CHECK(course::write_course_file({{9, {1, 2, 3}}, {7, {}}, {2, {4}}}, 48) == expected);
    bool duplicate = false;
    try {
        course::write_course_file({{2, {1}}, {2, {2}}});
    } catch (const FormatError&) {
        duplicate = true;
    }
    CHECK(duplicate);

    const Bytes road = make_rnw4(6);
    const Bytes file = make_course(road);
    CHECK(course::CourseFile::parse(file).section(file, course::kSlotRunway).size() == road.size());

    // The road as a mesh: the light bytes as they are, +0x06 bits 0-4, +0x07.
    const RoadMesh mesh = course::rnw4_road_mesh(road);
    CHECK(mesh.vertices.size() == 14 && mesh.triangles.size() == 12);
    CHECK(mesh.vertices[3].light[0] == 203 && mesh.vertices[3].light[1] == (0x80 | 103));
    CHECK(mesh.triangles[2].material == 1 && mesh.triangles[2].flags == 0x22 && mesh.triangles[0].flags == 0x01);
    CHECK(course::rnw4_with_road_mesh(road, mesh) == road);

    // Export and import: the same file, byte for byte.
    const Bytes glb = course::export_course_glb(file, "test");
    const std::vector<std::string> layers = gt3r::glb_layers(glb);
    CHECK(std::find(layers.begin(), layers.end(), "road") != layers.end());
    CHECK(course::import_course_glb(glb) == file);

    // Retyped: the triangles of one surface to another; only those triangles' +0x06 low bits and +0x07 change.
    gt3r::GlbPlainLayer layer = gt3r::course::road_glb_layer(mesh, course::gt4_road_surfaces());
    int pit = -1;
    for (size_t i = 0; i < layer.materials.size(); ++i)
        if (layer.materials[i].name == "surface tarmac pit") pit = int(i);
    CHECK(pit >= 0);
    layer.materials[size_t(pit)].name = "surface 2 wet leaves.001";
    const Bytes edited = course::import_course_glb(course_glb_with(file, layer));
    const course::CourseFile ef = course::CourseFile::parse(edited);
    const ByteSpan er = ef.section(edited, course::kSlotRunway);
    CHECK(edited.size() == file.size() && er.size() == road.size());
    const std::vector<size_t> diff = differences(Bytes(er.begin(), er.end()), road);
    const u32 tri_at = rd32(road, 0x78);
    CHECK(diff.size() == 4); // (triangles 0 and 1: +0x06 and +0x07 each)
    for (size_t o : diff) CHECK(o == tri_at + 6 || o == tri_at + 7 || o == tri_at + 0x0C + 6 || o == tri_at + 0x0C + 7);
    CHECK(er[tri_at + 6] == (0xA0 | 2) && er[tri_at + 7] == 0x22);

    // A light value changed, and one too large for its byte.
    gt3r::GlbPlainLayer lit = gt3r::course::road_glb_layer(mesh, course::gt4_road_surfaces());
    for (gt3r::GlbPlainAttribute& a : lit.meshes[0].attributes)
        if (a.name == "_GT3R_LIGHT") a.values[2 * 5] = 17.0f;
    const Bytes relit = course::import_course_glb(course_glb_with(file, lit));
    const ByteSpan rr = course::CourseFile::parse(relit).section(relit, course::kSlotRunway);
    const std::vector<size_t> ldiff = differences(Bytes(rr.begin(), rr.end()), road);
    CHECK(ldiff.size() == 1 && ldiff[0] == rd32(road, 0x74) + 0x10 * 5 + 0x0E && rr[ldiff[0]] == 17);
    for (gt3r::GlbPlainAttribute& a : lit.meshes[0].attributes)
        if (a.name == "_GT3R_LIGHT") a.values[2 * 5] = 300.0f;
    // Whether the .glb `glb()` makes is refused: a FormatError (whose text holds `why`).
    const auto refused = [](const auto& glb, const char* why = "") {
        try {
            course::import_course_glb(glb());
        } catch (const FormatError& e) {
            return std::string(e.what()).find(why) != std::string::npos;
        }
        return false;
    };
    CHECK(refused([&] { return course_glb_with(file, lit); }));

    // A material over 31 is refused; so is a moved vertex here, the road having no lookup tree to make again (a road
    // of the disc's layout is made again around it: test_road_build.cpp).
    gt3r::GlbPlainLayer big = gt3r::course::road_glb_layer(mesh, course::gt4_road_surfaces());
    big.materials[0].name = "surface 40";
    CHECK(refused([&] { return course_glb_with(file, big); }));
    gt3r::GlbPlainLayer moved = gt3r::course::road_glb_layer(mesh, course::gt4_road_surfaces());
    moved.meshes[0].positions[1] += 0.5f;
    CHECK(refused([&] { return course_glb_with(file, moved); }, "layout"));

    // A file that is no course .glb.
    CHECK(refused([&] { return gt3r::export_glb_layers({}, {}, {}, {layer}); }));
}

// Every course of each disc: exported (without the models) and imported, the same file byte for byte, the road
// section included; one retype on each disc changes only the retyped triangles' bytes.
TEST(disc_course_glb_round_trip) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    for (const auto& disc : test::discs()) {
        const auto start = std::chrono::steady_clock::now();
        size_t courses = 0, failed = 0, triangles = 0;
        bool edited = false;
        for (const gt3r::Volume::Entry& e : disc->volume().entries()) {
            if (e.path.compare(0, 4, "crs/") != 0 || e.path.find('/', 4) != std::string::npos || e.path.find('.') != std::string::npos) continue;
            const Bytes data = disc->volume().read(e);
            if (!course::CourseFile::looks_like_course(data)) continue;
            course::CourseGlbOptions o;
            o.models = false;
            const Bytes glb = course::export_course_glb(data, e.path.substr(4), o);
            const Bytes back = course::import_course_glb(glb);
            ++courses;
            // Every custom property one a 3D program keeps (Blender: docs/formats/course.md "Course .glb files").
            for (const std::string& p : gt3r::glb_extras_problems(glb)) std::printf("  %s: %s\n", e.path.c_str(), p.c_str()), ++failed;
            if (back != data) std::printf("  %s differs\n", e.path.c_str()), ++failed;
            const course::CourseFile file = course::CourseFile::parse(data);
            const ByteSpan road = file.section(data, course::kSlotRunway);
            if (!course::Runway::is_runway(road)) continue;
            const RoadMesh mesh = course::rnw4_road_mesh(road);
            triangles += mesh.triangles.size();
            if (edited) continue;
            // With its models too: their custom properties as well.
            course::CourseGlbOptions with_models;
            for (const std::string& p : gt3r::glb_extras_problems(course::export_course_glb(data, e.path.substr(4), with_models)))
                std::printf("  %s (models): %s\n", e.path.c_str(), p.c_str()), ++failed;
            // Retyped: the first primitive's triangles to a surface none of them has.
            edited = true;
            gt3r::GlbPlainLayer layer = gt3r::course::road_glb_layer(mesh, course::gt4_road_surfaces());
            gt3r::GlbPlainPrimitive& p = layer.meshes[0].primitives[0];
            const auto was = gt3r::course::parse_road_surface_name(layer.materials[size_t(p.material)].name, course::gt4_road_surfaces());
            CHECK(was.has_value());
            const u16 to = was->first == 4 ? 3 : 4;
            layer.materials.push_back({gt3r::course::road_surface_name(to, u16(was->second | 0x02), course::gt4_road_surfaces()), {1, 1, 1}, ""});
            p.material = int(layer.materials.size() - 1);
            const Bytes out = course::import_course_glb(course_glb_with(data, layer));
            const ByteSpan nr = course::CourseFile::parse(out).section(out, course::kSlotRunway);
            std::set<size_t> allowed;
            const u32 tri_at = rd32(road, 0x78);
            for (u32 t = 0; t < mesh.triangles.size(); ++t)
                if (mesh.triangles[t].material == was->first && mesh.triangles[t].flags == was->second)
                    allowed.insert(tri_at + 0x0C * t + 6), allowed.insert(tri_at + 0x0C * t + 7);
            const std::vector<size_t> diff = differences(Bytes(nr.begin(), nr.end()), Bytes(road.begin(), road.end()));
            CHECK(out.size() == data.size() && nr.size() == road.size() && !diff.empty());
            for (size_t o : diff) CHECK(allowed.count(o));
            for (size_t o : allowed)
                CHECK((o - tri_at) % 0x0C == 6 ? (nr[o] & 0x1F) == to && (nr[o] & 0xE0) == (road[o] & 0xE0) : nr[o] == u8(was->second | 0x02));
        }
        const double seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
        std::printf("  %s: %zu courses, %zu RNW4 road triangles, %.1f s\n", disc->info().key.c_str(), courses, triangles, seconds);
        CHECK(courses >= 60);
        CHECK(failed == 0);
        CHECK(edited || disc->info().game != Game::GT4);
    }
}
