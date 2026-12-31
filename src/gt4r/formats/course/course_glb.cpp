#include "gt4r/formats/course/course_glb.h"

#include "gt4r/formats/course/runway.h"
#include "gt4r/formats/course/runway_build.h"
#include "gt4r/formats/course/runway_gtrw.h"
#include "gt4r/formats/course/runway_layout.h"
#include "gt4r/formats/course/ai_line_course.h"
#include "gt4r/formats/model/mdls.h"

#include "formats/course/course_native.h"
#include "formats/course/road_build.h"
#include "formats/course/road_layout.h"
#include "formats/model/gltf.h"
#include "formats/model/gltf_export.h"
#include "formats/model/gtm1_writer.h"

#include <algorithm>
#include <cmath>
#include <set>
#include <cstdlib>

namespace gt4r::course {

using gt3r::course::RoadMesh;

namespace {

float rdf(ByteSpan d, size_t o) { return gt3r::read_le<float>(d, o); }

struct Rnw4Tables {
    u32 vertices = 0, vertex_at = 0, triangles = 0, triangle_at = 0;
};
Rnw4Tables rnw4_tables(ByteSpan d) {
    if (!Runway::is_runway(d)) throw FormatError("not an RNW4 road");
    Rnw4Tables t{rd16(d, 0x46), rd32(d, 0x74), rd16(d, 0x48), rd32(d, 0x78)};
    if (u64(t.vertex_at) + u64(t.vertices) * 0x10 > d.size() || u64(t.triangle_at) + u64(t.triangles) * 0x0C > d.size())
        throw FormatError("RNW4: table out of range");
    return t;
}

// The model sets as layers: the slot, the layer's name.
struct ModelLayer {
    int slot;
    const char* name;
};
constexpr ModelLayer kModelLayers[] = {
    {kSlotWorld, "scenery"},
    {kSlotEnvironment, "scenery2"},
    {kSlotAfter, "after_cars"},
    {kSlotCourseLine, "course_line"},
    {kSlotFar, "backdrop"},
    {kSlotSky, "sky"},
    {kSlotEnvSky, "sky_object"},
    {kSlotMirrorSky, "sky_low"},
    {kSlotReflection, "road_reflection"},
    {kSlotReflectionMask, "road_reflection_mask"},
    {kSlotSkyReflection, "road_reflection_sky"},
};

int slot_of_blob(const std::string& name) {
    if (name.rfind("slot ", 0) != 0 || name.size() < 6) return -1;
    char* end = nullptr;
    const long v = std::strtol(name.c_str() + 5, &end, 10);
    return *end || v < 0 || v >= kSlotCount ? -1 : int(v);
}

} // namespace

const gt3r::course::RoadSurfaceNames& gt4_road_surfaces() {
    // docs/formats/course.md "Road": material 0 is the tarmac; the others' meanings are not established, so they go by
    // number. Flags: bit 0 the pit lane, bit 1 wet, bit 5 fallen leaves; bits 2-4 not yet understood.
    static const gt3r::course::RoadSurfaceNames kNames{
        {{0, "tarmac", {0.10f, 0.10f, 0.11f}}},
        {{0x01, "pit", {0.95f, 0.80f, 0.05f}}, {0x02, "wet", {0.05f, 0.25f, 0.90f}}, {0x20, "leaves", {0.80f, 0.35f, 0.05f}}},
        {},
    };
    return kNames;
}

RoadMesh rnw4_road_mesh(ByteSpan d) {
    const Rnw4Tables t = rnw4_tables(d);
    RoadMesh out;
    out.vertices.reserve(t.vertices);
    for (u32 i = 0; i < t.vertices; ++i) {
        const size_t o = t.vertex_at + 0x10 * size_t(i);
        out.vertices.push_back({{rdf(d, o), rdf(d, o + 4), rdf(d, o + 8)}, {d[o + 0x0E], d[o + 0x0F]}});
    }
    out.triangles.reserve(t.triangles);
    for (u32 i = 0; i < t.triangles; ++i) {
        const size_t o = t.triangle_at + 0x0C * size_t(i);
        RoadMesh::Triangle tri;
        for (size_t k = 0; k < 3; ++k) {
            tri.v[k] = rd16(d, o + 2 * k);
            if (tri.v[k] >= t.vertices) throw FormatError("RNW4: triangle vertex out of range");
        }
        tri.material = u16(d[o + 6] & 0x1F), tri.flags = d[o + 7], tri.segment = 0;
        out.triangles.push_back(tri);
    }
    return out;
}

Bytes rnw4_with_road_mesh(ByteSpan d, const RoadMesh& road) {
    const Rnw4Tables t = rnw4_tables(d);
    if (road.vertices.size() != t.vertices || road.triangles.size() != t.triangles)
        throw FormatError("RNW4: the road's vertex or triangle count differs");
    Bytes out(d.begin(), d.end());
    for (u32 i = 0; i < t.vertices; ++i) {
        const RoadMesh::Vertex& v = road.vertices[i];
        if (v.light[0] > 0xFF || v.light[1] > 0xFF)
            throw FormatError("road layer: vertex " + std::to_string(i) + "'s light values are over 255 (" + std::to_string(v.light[0]) +
                              ", " + std::to_string(v.light[1]) + ")");
        const size_t o = t.vertex_at + 0x10 * size_t(i);
        out[o + 0x0E] = u8(v.light[0]), out[o + 0x0F] = u8(v.light[1]);
    }
    for (u32 i = 0; i < t.triangles; ++i) {
        const RoadMesh::Triangle& tri = road.triangles[i];
        if (tri.material > 0x1F || tri.flags > 0xFF)
            throw FormatError("road layer: the surface \"" + gt3r::course::road_surface_name(tri.material, tri.flags, gt4_road_surfaces()) +
                              "\" does not fit the road (materials 0 to 31, flags 0x1 to 0x80)");
        const size_t o = t.triangle_at + 0x0C * size_t(i);
        out[o + 6] = u8((out[o + 6] & 0xE0) | tri.material), out[o + 7] = u8(tri.flags);
    }
    return out;
}

// A road of the file's own that keeps none of the original's triangles with three corners: the original's triangles with a
// corner twice (which the file cannot hold, so they stay) left out, and the vertices no triangle stands on.
static gt3r::course::RoadMesh without_the_old_road(const gt3r::course::RoadMesh& original, gt3r::course::RoadMesh road) {
    auto key = [](std::array<u32, 3> v) { return std::sort(v.begin(), v.end()), v; };
    // (a corner twice: by number or by place, to the millimetre)
    auto degenerate = [](const gt3r::course::RoadMesh& m, const std::array<u32, 3>& v) {
        auto at = [&](u32 k) {
            std::array<long long, 3> mm;
            for (int i = 0; i < 3; ++i) mm[size_t(i)] = std::llround(double(m.vertices[k].pos[size_t(i)]) * 1000.0);
            return mm;
        };
        return v[0] == v[1] || v[1] == v[2] || v[0] == v[2] || at(v[0]) == at(v[1]) || at(v[1]) == at(v[2]) || at(v[0]) == at(v[2]);
    };
    std::set<std::array<u32, 3>> kept;
    for (const auto& t : road.triangles) kept.insert(key(t.v));
    for (const auto& t : original.triangles)
        if (!degenerate(original, t.v) && kept.count(key(t.v))) return road;
    std::vector<gt3r::course::RoadMesh::Triangle> tris;
    for (const auto& t : road.triangles)
        if (!degenerate(road, t.v)) tris.push_back(t);
    std::vector<bool> used(road.vertices.size());
    for (const auto& t : tris)
        for (u32 v : t.v) used[v] = true;
    std::vector<u32> to(road.vertices.size());
    gt3r::course::RoadMesh out;
    for (u32 v = 0; v < road.vertices.size(); ++v)
        if (used[v]) to[v] = u32(out.vertices.size()), out.vertices.push_back(road.vertices[v]);
    for (auto& t : tris)
        for (u32& v : t.v) v = to[v];
    out.triangles = std::move(tris);
    return out;
}

static Bytes road_from_glb(const gt3r::GlbDocument& glb, ByteSpan road) {
    const gt3r::course::RoadSurfaceNames& names = gt4_road_surfaces();
    if (Runway::is_runway(road)) {
        const gt3r::course::RoadMesh original = rnw4_road_mesh(road);
        const gt3r::course::RoadFromGlb r = gt3r::course::road_from_glb(glb, original, names);
        return r.reshaped ? rnw4_build(road, without_the_old_road(original, r.road)) : rnw4_with_road_mesh(road, r.road);
    }
    if (is_gtrw(road)) {
        const gt3r::course::RoadFromGlb r = gt3r::course::road_from_glb(glb, gt3r::course::gtrw_road_mesh(road), names);
        return r.reshaped ? gt3r::course::gtrw_build(road, r.road) : gt3r::course::gtrw_with_road_mesh(road, r.road);
    }
    return Bytes(road.begin(), road.end());
}

Bytes road_from_glb(ByteSpan glb, ByteSpan road) {
    if (!Runway::is_runway(road) && !is_gtrw(road)) return Bytes(road.begin(), road.end());
    return road_from_glb(gt3r::GlbDocument(glb), road);
}

Bytes write_course_file(const std::vector<std::pair<int, Bytes>>& sections, int slots) {
    if (slots != kSlotCount && slots != 48) throw FormatError("course: a table has 64 or 48 slots");
    Bytes out(size_t(slots) * 4, 0);
    // Lay out the table first so appending a large section never copies the earlier ones.
    size_t size = out.size();
    for (const auto& [slot, bytes] : sections) {
        if (slot <= 0 || slot >= slots) throw FormatError("course: no slot " + std::to_string(slot) + " in the table");
        if (rd32(out, size_t(slot) * 4)) throw FormatError("course: slot " + std::to_string(slot) + " twice");
        if (bytes.empty()) continue;
        if (bytes.size() > 0xFFFFFFFFu - size) throw FormatError("course: too large");
        gt3r::wr32(out, size_t(slot) * 4, u32(size));
        size += bytes.size();
    }
    out.reserve(size);
    for (const auto& section : sections) out.insert(out.end(), section.second.begin(), section.second.end());
    return out;
}

Bytes export_course_glb(ByteSpan course, const std::string& name, const CourseGlbOptions& opt) {
    const CourseFile file = CourseFile::parse(course);

    // Every section as it is, in the file's order, behind the table ("table": the bytes before the first section).
    std::vector<const Section*> order;
    for (const Section& s : file.sections()) order.push_back(&s);
    std::stable_sort(order.begin(), order.end(), [](const Section* a, const Section* b) { return a->offset < b->offset; });
    const u32 table = order.empty() ? 0 : order.front()->offset;
    std::vector<gt3r::GlbBlob> blobs;
    blobs.push_back({"table", course.subspan(0, table)});
    for (const Section* s : order) blobs.push_back({"slot " + std::to_string(s->slot), course.subspan(s->offset, s->size)});
    if (!opt.drivers.empty()) blobs.push_back({"drivers", opt.drivers});

    // The model sets to look at.
    std::vector<gt3r::scene::Model> models;
    std::vector<const ModelLayer*> kinds;
    if (opt.models) {
        const float color_scale = scenery_color_scale(file.section(course, kSlotEnv));
        for (const ModelLayer& l : kModelLayers) {
            const ByteSpan s = file.section(course, l.slot);
            if (mdls::is_mdls(s)) {
                gt3r::gtm1::Options o;
                o.run.lod = -1;
                o.textures = opt.textures;
                o.reflection = true;
                o.course_env_maps = true;
                o.gs_state = true;
                mdls::Scene scene;
                scene.color_scale = color_scale;
                models.push_back(mdls::build_model(s, o, scene, name + "/" + l.name));
                kinds.push_back(&l);
            }
        }
    }
    std::vector<gt3r::GlbLayer> layers;
    for (size_t i = 0; i < models.size(); ++i) {
        gt3r::GlbLayer l;
        l.model = &models[i], l.name = kinds[i]->name;
        // (The layer's root names the section its model set is carried in: the import takes the set from there.)
        l.native_layer = "{\"mdls\":\"slot " + std::to_string(kinds[i]->slot) + "\"}";
        layers.push_back(std::move(l));
    }
    gt3r::GlbExportOptions eo;
    eo.lod = -1;
    eo.passes = true;

    // The road's triangles, their surfaces and light values to edit.
    std::vector<gt3r::GlbPlainLayer> plain;
    const gt3r::course::RoadSurfaceNames& road_names = gt4_road_surfaces();
    if (const ByteSpan rnw4 = file.section(course, kSlotRunway); Runway::is_runway(rnw4)) {
        plain.push_back(gt3r::course::road_glb_layer(rnw4_road_mesh(rnw4), road_names));
        plain.push_back(rnw4_layout_layer(rnw4, opt.drivers));
    } else if (const ByteSpan gtrw = file.section(course, kSlotRoadGtrw); is_gtrw(gtrw)) {
        plain.push_back(gt3r::course::road_glb_layer(gt3r::course::gtrw_road_mesh(gtrw), road_names));
        plain.push_back(gt3r::course::layout_glb_layer(gtrw, file.section(course, kSlotAiLines)));
    }
    return gt3r::export_glb_layers(layers, eo, blobs, plain);
}

std::vector<int> scenery_list_slots() { return {kSlotWorldVis, kSlotWorldVis + 1, kSlotWorldVis + 2, kSlotWorldVis + 5, kSlotPhotoVis, kSlotEffects}; }

Bytes plain_scenery(const gt3r::scene::Model& model, ByteSpan like, ByteSpan env) {
    if (!mdls::is_mdls(like)) throw FormatError("a scenery of one's own is drawn with a course's scenery's settings: the course has no MDLS scenery (slot 1)");
    // Stored as the course's own colors are: the picture's scale (Env0 +0x38) brings them to the model's.
    const float scale = scenery_color_scale(env);
    gt3r::scene::Model m = model;
    for (gt3r::scene::Mesh& mesh : m.meshes)
        for (gt3r::scene::Vertex& v : mesh.vertices) {
            u32 c = v.color & 0xFF000000u;
            for (int k = 0; k < 3; ++k)
                c |= u32(std::clamp(std::lround(float(v.color >> (8 * k) & 0xFF) / scale), 0L, 255L)) << (8 * k);
            v.color = c;
        }
    // (Only its shapes' packets and its materials are read: its programs and its other material sets are left out.)
    Bytes settings = mdls::to_gtm1(like);
    gt3r::wr16(settings, 0x10, 0), gt3r::wr16(settings, 0x1A, 0), gt3r::wr32(settings, 0x38, 0);
    return mdls::from_gtm1(gt3r::gtm1::write_gtm1(gt3r::course::plain_source(m, settings)));
}

static std::optional<Bytes> plain_scenery_from_glb(const gt3r::GlbDocument& glb,
                                                   const std::vector<std::pair<int, Bytes>>& sections, int slots) {
    const std::vector<std::string> layers = glb.layers();
    if (std::find(layers.begin(), layers.end(), "scenery") == layers.end()) return std::nullopt;
    gt3r::GlbNative native;
    const gt3r::scene::Model m = glb.model("scenery", 8192, nullptr, nullptr, nullptr, &native);
    if (native.layer.is_object()) return std::nullopt; // (the set its section carries)
    if (slots != kSlotCount) throw FormatError("layer \"scenery\": a Prologue course takes no scenery of its own");
    ByteSpan like, env;
    for (const auto& [slot, bytes] : sections) {
        if (slot == kSlotWorld) like = bytes;
        if (slot == kSlotEnv) env = bytes;
    }
    try {
        return plain_scenery(m, like, env);
    } catch (const std::exception& e) {
        throw FormatError(std::string("layer \"scenery\": ") + e.what());
    }
}

Bytes import_course_glb(ByteSpan glb) { return import_course_glb_files(glb).course; }

CourseGlbFiles import_course_glb_files(ByteSpan file, std::optional<ByteSpan> drivers) {
    const gt3r::GlbDocument glb(file);
    auto blobs = glb.blobs();
    if (blobs.empty() || blobs[0].first != "table") throw FormatError("course .glb: it holds no course's sections");
    const Bytes& table = blobs[0].second;
    const int slots = int(table.size() / 4);
    if (table.size() % 4 || (slots != kSlotCount && slots != 48)) throw FormatError("course .glb: its table is not a course's");
    std::vector<std::pair<int, Bytes>> sections;
    std::optional<Bytes> ad;
    if (drivers) ad = Bytes(drivers->begin(), drivers->end());
    for (size_t i = 1; i < blobs.size(); ++i) {
        if (blobs[i].first == "drivers") {
            ad = std::move(blobs[i].second);
            continue;
        }
        const int slot = slot_of_blob(blobs[i].first);
        if (slot < 0) throw FormatError("course .glb: an unknown section \"" + blobs[i].first + "\"");
        sections.emplace_back(slot, std::move(blobs[i].second));
    }
    // The road (RNW4 in slot 55, or GTRW in slot 28 on Prologue's courses): its layer, then its layout.
    bool rnw4 = false;
    for (const auto& [slot, bytes] : sections) rnw4 |= slot == kSlotRunway && Runway::is_runway(bytes);
    for (auto& [slot, bytes] : sections) {
        if (rnw4 && slot == kSlotRunway) {
            bytes = road_from_glb(glb, bytes);
            Rnw4LayoutFromGlb l = rnw4_layout_from_glb(glb, bytes, ad ? ByteSpan(*ad) : ByteSpan());
            bytes = std::move(l.rnw4);
            if (ad) ad = std::move(l.ad);
        } else if (!rnw4 && slot == kSlotRoadGtrw && is_gtrw(bytes)) {
            bytes = road_from_glb(glb, bytes);
            Bytes* lines = nullptr;
            for (auto& [s2, b2] : sections)
                if (s2 == kSlotAiLines) lines = &b2;
            gt3r::course::LayoutFromGlb l = gt3r::course::layout_from_glb(glb, bytes, lines ? ByteSpan(*lines) : ByteSpan());
            bytes = std::move(l.gtrw);
            if (lines) *lines = std::move(l.ai);
        }
    }
    if (const std::optional<Bytes> made = plain_scenery_from_glb(glb, sections, slots)) {
        // A scenery of the file's own: the lists that name the replaced set's models go.
        for (auto& [slot, bytes] : sections)
            if (slot == kSlotWorld) bytes = *made;
        const std::vector<int> lists = scenery_list_slots();
        std::erase_if(sections, [&](const auto& s) { return std::find(lists.begin(), lists.end(), s.first) != lists.end(); });
    }
    return {write_course_file(sections, slots), std::move(ad)};
}

} // namespace gt4r::course
