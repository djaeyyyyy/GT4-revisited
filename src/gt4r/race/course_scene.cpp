#include "gt4r/race/course_scene.h"
#include "gt4r/race/car_light.h"
#include "gt4r/race/gadget_bodies.h"
#include "gt4r/race/picture_scale.h"
#include "gt4r/race/road_reflection.h"

#include "gt4r/formats/course/runway_gtrw.h"

#include "base/log.h"
#include "formats/model/coplanar_overlays.h"
#include "gt4r/formats/model/mdls.h"
#include "render/deferred_uploads.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <system_error>

namespace gt4r::race {

namespace scene = gt3r::scene;

namespace {

// The backdrop's depth (docs/formats/course.md "The race view's frame" step 3): only the projection's depth term is
// multiplied by 100 (the engine's item depth scale, DrawItem::depth_scale), so its sheen's viewer and its reflections' camera
// stay at the camera.
void backdrop_depth(render::DrawItem& it) { it.depth_scale = 0.01f; }
// The cut-outs of the scenery drawn by alpha-to-coverage (DrawItem::alpha_coverage: the sky, the backdrop and the scenery):
// the textures of its opaque alpha-tested primitives get coverage-preserving mip levels at their test's threshold
// (scene::Texture::coverage_ref; the primitive's own, else View3D's 0.5), so a distant fence keeps its wires.
void coverage_cut_outs(scene::Model& m, const std::string&) {
    for (const scene::Mesh& mesh : m.meshes)
        for (const scene::Primitive& p : mesh.primitives) {
            if (!(p.flags & scene::kAlphaTest) || (p.flags & (scene::kAlphaBlend | scene::kAdditive | scene::kMultiplyDest)) ||
                p.texture < 0 || size_t(p.texture) >= m.textures.size())
                continue;
            const float ref = p.alpha_ref >= 0 ? p.alpha_ref : 0.5f;
            u8& mark = m.textures[size_t(p.texture)].coverage_ref;
            mark = std::max(mark, u8(std::clamp(std::lround(ref * 255.0f), 1L, 255L)));
        }
}
float rd_float(ByteSpan d, size_t o) {
    const u32 v = gt3r::rd32(d, o);
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

std::unique_ptr<render::GpuModel> make_env_highlight_model(render::GpuContext& ctx, const std::array<float, 4>& rgba, float color_scale) {
    if (rgba[3] <= 0 || (rgba[0] <= 0 && rgba[1] <= 0 && rgba[2] <= 0)) return nullptr;
    const float gain = engine_multiplies_picture() ? 1.0f : color_scale;
    auto byte = [&](float v) { return u32(std::clamp(int(std::lround(std::clamp(v, 0.0f, 1.0f) * gain * 255.0f)), 0, 255)); };
    const u32 rgb = byte(rgba[0]) | (byte(rgba[1]) << 8) | (byte(rgba[2]) << 16);
    scene::Model m;
    m.name = "env_car_light";
    scene::Mesh mesh;
    constexpr int kSegments = 10; // matches 0x38F408's 10-sided radial fan
    constexpr float kTwoPi = 6.283185307f;
    mesh.vertices.reserve(kSegments + 1);
    mesh.indices.reserve(kSegments * 3);
    scene::Vertex center{};
    center.normal[2] = 1.0f;
    center.color = rgb | (255u << 24);
    mesh.vertices.push_back(center);
    for (int i = 0; i < kSegments; ++i) {
        const float a = kTwoPi * float(i) / float(kSegments);
        scene::Vertex v{};
        v.pos[0] = std::cos(a), v.pos[1] = std::sin(a);
        v.normal[2] = 1.0f;
        v.color = rgb; // alpha = 0 at rim
        mesh.vertices.push_back(v);
        mesh.indices.push_back(0);
        mesh.indices.push_back(u32(i + 1));
        mesh.indices.push_back(u32((i + 1) % kSegments + 1));
    }
    scene::Primitive p;
    p.first_index = 0;
    p.index_count = u32(mesh.indices.size());
    p.flags = scene::kUnlit | scene::kAdditive | scene::kNoDepthWrite | scene::kDoubleSided;
    mesh.primitives.push_back(p);
    m.meshes.push_back(std::move(mesh));
    return std::make_unique<render::GpuModel>(ctx, m);
}
} // namespace

// Ours: the lids of the cars' reflection sky (slot 23) drawn before the rest of it. Several courses' skies there (Laguna Seca's,
// Yosemite's, Route 5's...) are a band of strips up to some 67-74 degrees with a flat quad laid across under its top, farther out
// than the band (Laguna Seca's corners 1.05 m from the centre, the band 0.84-0.93 m), last in the packet. The original draws the sky
// with depth writes and the depth test, so the nearer band covers the quad wherever both are seen and the quad shows only through
// the band's open top. Here the sky has no depth writes (DrawItem::background) and draws in packet order: drawn last, the quad
// covered the band from about 47 degrees up with the one dark texel spot it samples, a dark square on a roof seen from above.
// Drawn first, it fills only the band's open top, as in the original.
// A lid: an opaque triangle above the eye within 14 degrees of level, no corner of it higher than the top of the rest of the
// opaque sky (the band), the band open at the top (its top below 85 degrees). Domes closed at the pole and box-shaped skies
// with a ceiling (Times Square's) are left as they are; so are skies whose lid already comes first (Suzuka's, Capri's...).
static void reflection_sky_lids_first(scene::Model& m, const std::string& label) {
    constexpr u32 kBlended = scene::kAlphaBlend | scene::kAdditive;
    auto elevation = [](const float* q) { // (sine)
        const float r = std::sqrt(q[0] * q[0] + q[1] * q[1] + q[2] * q[2]);
        return r > 0 ? q[1] / r : 0.0f;
    };
    auto level = [](const scene::Mesh& mesh, const u32* t) {
        const float* a = mesh.vertices[t[0]].pos;
        const float* b = mesh.vertices[t[1]].pos;
        const float* c = mesh.vertices[t[2]].pos;
        const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        const float n[3] = {u[1] * v[2] - u[2] * v[1], u[2] * v[0] - u[0] * v[2], u[0] * v[1] - u[1] * v[0]};
        const float len = std::sqrt(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        return len > 0 && std::fabs(n[1]) > 0.97f * len && a[1] + b[1] + c[1] > 0;
    };
    float band_top = -1;
    for (const scene::Mesh& mesh : m.meshes)
        for (const scene::Primitive& p : mesh.primitives)
            if (!(p.flags & kBlended))
                for (u32 i = 0; i + 2 < p.index_count; i += 3)
                    if (const u32* t = &mesh.indices[p.first_index + i]; !level(mesh, t))
                        for (int k = 0; k < 3; ++k) band_top = std::max(band_top, elevation(mesh.vertices[t[k]].pos));
    if (band_top < 0 || band_top >= std::sin(85.0f * 3.14159265f / 180)) return;
    int moved = 0;
    for (scene::Mesh& mesh : m.meshes) {
        auto lid = [&](const u32* t) {
            if (!level(mesh, t)) return false;
            for (int k = 0; k < 3; ++k)
                if (elevation(mesh.vertices[t[k]].pos) > band_top + 1e-3f) return false;
            return true;
        };
        // Within each primitive its lid triangles first, then the primitives made only of lids before the others.
        std::vector<bool> all_lid(mesh.primitives.size(), false);
        for (size_t pi = 0; pi < mesh.primitives.size(); ++pi) {
            scene::Primitive& p = mesh.primitives[pi];
            if (p.flags & kBlended) continue;
            std::vector<u32> lids, rest;
            for (u32 i = 0; i + 2 < p.index_count; i += 3) {
                const u32* t = &mesh.indices[p.first_index + i];
                std::vector<u32>& to = lid(t) ? lids : rest;
                to.insert(to.end(), t, t + 3);
            }
            if (lids.empty()) continue;
            all_lid[pi] = rest.empty();
            // (only where a lid follows something else of the primitive: order changed)
            if (!rest.empty() && !std::equal(lids.begin(), lids.end(), mesh.indices.begin() + p.first_index)) {
                std::copy(lids.begin(), lids.end(), mesh.indices.begin() + p.first_index);
                std::copy(rest.begin(), rest.end(), mesh.indices.begin() + p.first_index + lids.size());
                moved += int(lids.size() / 3);
            }
        }
        std::vector<size_t> order(mesh.primitives.size());
        for (size_t i = 0; i < order.size(); ++i) order[i] = i;
        std::stable_partition(order.begin(), order.end(), [&](size_t i) { return all_lid[i]; });
        std::vector<scene::Primitive> prims;
        for (size_t i = 0; i < order.size(); ++i) {
            prims.push_back(mesh.primitives[order[i]]);
            if (order[i] != i && all_lid[order[i]]) moved += int(mesh.primitives[order[i]].index_count / 3);
        }
        mesh.primitives = std::move(prims);
    }
    if (moved) LOG_INFO("Course %s: %d lid triangles of the reflection sky drawn first", label.c_str(), moved);
}

std::unique_ptr<render::GpuModel> CourseScene::build(render::GpuContext& ctx, int slot, const std::string& label, bool keep,
                                                     bool sheen, scene::Model* out, AnimatedSet* animated, bool cluts,
                                                     void (*adjust)(scene::Model&, const std::string&)) {
    return build_set(ctx, file_.section(data_, slot), label, keep, sheen, out, animated, cluts, adjust);
}

std::unique_ptr<render::GpuModel> CourseScene::build_set(render::GpuContext& ctx, ByteSpan s, const std::string& label, bool keep,
                                                         bool sheen, scene::Model* out, AnimatedSet* animated, bool cluts,
                                                         void (*adjust)(scene::Model&, const std::string&)) {
    const bool gtm1 = gt3r::has_magic(s, "GTM1"); // (Prologue's courses in Gran Turismo 3's table)
    if (!mdls::is_mdls(s) && !gtm1) return nullptr;
    // Scenery as the shared engine decodes its own: the programs' render state kept, cut-out
    // textures alpha tested, each packet's own texture for its environment pass, and the second
    // pass over the road and the fences (the sheen) weighted by the frame's alpha.
    gt3r::gtm1::Options o;
    o.reflection = sheen;
    o.road_sheen = sheen;
    o.frame_alpha = sheen;
    o.course_env_maps = true;
    o.alpha_test = true;
    o.gs_state = true;
    use_node_fog(o);
    mdls::Scene sc;
    sc.color_scale = stored_color_scale(color_scale_);
    if (gtm1) animated = nullptr;
    AnimatedModels::Making moving_models;
    if (animated) moving_models = AnimatedModels::begin(s, sc.color_scale, o);
    const Bytes block = gtm1 ? Bytes(s.begin(), s.end()) : mdls::to_gtm1(s, nullptr, sc);
    const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
    std::vector<gt3r::gtm1::ClutSet> clut_sets;
    if (cluts) o.clut_sets = &clut_sets;
    scene::Model m = gt3r::gtm1::build_model(g, o, label);
    o.clut_sets = nullptr;
    if (!gtm1) {
        // The reflecting shapes' strength: the course's (Env0 +0x34, and by the angle +0x34 x +0x30); no course's
        // program sets its own.
        const ByteSpan env = file_.section(data_, course::kSlotEnv);
        if (env.size() >= 0x38) {
            const float k[2] = {rd_float(env, 0x30), rd_float(env, 0x34)};
            for (scene::Mesh& mesh : m.meshes)
                for (scene::Primitive& p : mesh.primitives)
                    if (p.env_kind)
                        for (int i = 0; i < 3; ++i) p.env_c0[i] = k[1], p.env_c1[i] = k[1] * k[0];
        }
    }
    for (scene::Mesh& mesh : m.meshes) gt3r::gtm1::mark_coplanar_overlays(mesh);
    if (animated) {
        // The set's animated models are drawn apart, posed each frame; a set whose scripts do not
        // read stays whole and still.
        try {
            animated->models = moving_models.get();
        } catch (const std::exception& e) {
            LOG_WARN("Course %s: its animated models stay still (%s)", label.c_str(), e.what());
            animated->models = {};
        }
        if (render::DeferredUploads* d = render::DeferredUploads::current()) d->add([animated] { animated->models.restart(); });
        else if (!animated->models.empty()) animated->models.restart();
        const std::vector<u32> moving = animated->models.models();
        std::erase_if(m.meshes, [&](const scene::Mesh& mesh) { return mesh.node >= 0 && std::binary_search(moving.begin(), moving.end(), u32(mesh.node)); });
        if (!animated->models.empty()) {
            scene::Model holder = animated->models.textures();
            holder.name = label + "/animated";
            animated->textures = std::make_unique<render::GpuModel>(ctx, holder);
            animated->gpu = std::make_unique<render::GpuModel>(ctx, *animated->textures);
            animated->gpu->keep_geometry();
            animated->is_animated.assign(size_t(moving.back()) + 1, 0);
            for (u32 n : moving) animated->is_animated[n] = 1;
            animated->made.assign(animated->is_animated.size(), 0);
            animated->frame_used.assign(animated->is_animated.size(), 0);
        }
    }
    if (adjust) adjust(m, label);
    std::unique_ptr<render::GpuModel> gpu;
    if (!m.meshes.empty()) gpu = std::make_unique<render::GpuModel>(ctx, m, keep);
    clut_animations_.add(gpu.get(), std::move(clut_sets));
    if (out) *out = std::move(m);
    return gpu;
}

CourseScene::CourseScene(render::GpuContext& ctx, ByteSpan course_file, const std::string& name, int section)
    : data_(course_file.begin(), course_file.end()), file_(course::CourseFile::parse(data_)), gpu_(ctx) {
    const ByteSpan env = file_.section(data_, course::kSlotEnv);
    env_ = gt3r::race::SunParams::from_env0(env);
    color_scale_ = course::scenery_color_scale(env);
    scenery_fix_ = course::scenery_multiply_fix(env);
    smoke_division_ = course::smoke_picture_division(env);
    if (std::optional<course::Runway> road = course::course_road(file_, data_)) road_ = std::move(*road); // (RNW4, or Prologue's GTRW)

    scene::Model scenery;
    scenery_ = build(ctx, course::kSlotWorld, name + "/scenery", true, true, &scenery, &animated_, true, coverage_cut_outs);
    if (!scenery_) throw FormatError("The course has no scenery.");
    {
        std::vector<u8> have;
        auto add_node = [&](int node) {
            if (node < 0 || node > 0xFFFF) return;
            const u16 n = u16(node);
            if (n >= have.size()) have.resize(size_t(n) + 1, 0);
            if (!have[n]) {
                have[n] = 1;
                all_scenery_nodes_.push_back(n);
            }
        };
        for (const scene::Mesh& m : scenery.meshes) add_node(m.node);
        proxy_info_.resize(std::max<size_t>(have.size(), 1));
        for (const scene::Mesh& m : scenery.meshes) {
            if (m.node < 0 || size_t(m.node) >= proxy_info_.size()) continue;
            ProxyNodeInfo& info = proxy_info_[size_t(m.node)];
            info.valid = true;
            for (const scene::Primitive& p : m.primitives) info.tris += p.index_count / 3;
            for (const scene::Vertex& v : m.vertices)
                for (int k = 0; k < 3; ++k) {
                    if (v.pos[k] < info.mn[k]) info.mn[k] = v.pos[k];
                    if (v.pos[k] > info.mx[k]) info.mx[k] = v.pos[k];
                }
        }
    }
    stats_.models = scenery.meshes.size();
    stats_.textures = scenery.textures.size();
    {
        // What a car's sides reflect without a reflection picture: the scenery's mean color.
        double acc[3] = {}, n = 0;
        for (const scene::Mesh& m : scenery.meshes)
            for (const scene::Primitive& p : m.primitives) {
                stats_.triangles += p.index_count / 3;
                if (p.texture < 0 || p.index_count == 0) continue;
                const scene::Texture& t = scenery.textures[size_t(p.texture)];
                if (t.rgba.empty()) continue;
                const scene::Vertex& v = m.vertices[m.indices[p.first_index]];
                const u32 tc = t.rgba[t.rgba.size() / 2];
                const double vs = (p.flags & scene::kVertexColor2x) ? 1.0 / 128.0 : 1.0 / 255.0;
                for (int k = 0; k < 3; ++k)
                    acc[k] += double(p.index_count) * (double((tc >> (8 * k)) & 0xFF) / 255.0) * std::min(1.0, double((v.color >> (8 * k)) & 0xFF) * vs);
                n += double(p.index_count);
            }
        if (n > 0)
            for (int k = 0; k < 3; ++k) ground_[k] = float(acc[k] / n);
    }
    occluder_.add(scenery);
    scenery = {};

    scene::Model backdrop;
    backdrop_ = build(ctx, course::kSlotFar, name + "/backdrop", true, true, &backdrop, nullptr, true, coverage_cut_outs);
    occluder_.add(backdrop);
    try {
        occluder_job_ = std::async(std::launch::async, [this] { occluder_.build(); });
    } catch (const std::system_error&) {
        occluder_.build(); // (no thread to be had)
    }

    scene::Model sky;
    sky_ = build(ctx, course::kSlotSky, name + "/sky", false, false, &sky, &animated_sky_, true, coverage_cut_outs);
    if (sky_ || animated_sky_.gpu) {
        auto mean_rows = [&](float out[3], bool lower) {
            double acc[3] = {}, n = 0;
            for (const scene::Texture& t : sky.textures)
                for (u32 y = lower ? t.height / 2 : 0; y < (lower ? t.height : t.height / 2); ++y)
                    for (u32 x = 0; x < t.width; ++x) {
                        const u32 c = t.rgba[size_t(y) * t.width + x];
                        for (int k = 0; k < 3; ++k) acc[k] += double((c >> (8 * k)) & 0xFF) / 255.0;
                        n += 1;
                    }
            if (n > 0)
                for (int k = 0; k < 3; ++k) out[k] = float(acc[k] / n);
        };
        mean_rows(horizon_, true);
        mean_rows(sky_rgb_, false);
    }
    mirror_sky_ = build(ctx, course::kSlotMirrorSky, name + "/mirror_sky", false, false);
    if (road_.gtrw) line_ = build(ctx, course::kSlotCourseLine, name + "/line", false, false), line_in_mirror_ = true; // (Gran Turismo 4 does not draw the slot)
    after_ = build(ctx, course::kSlotAfter, name + "/after", false, false);
    // The cones and boards: their kinds' shapes, drawn where the road file puts them.
    try {
        ByteSpan road = file_.section(data_, course::kSlotRunway);
        if (road.empty()) road = file_.section(data_, course::kSlotRoadGtrw); // (Prologue's)
        gadgets_ = Gadgets::parse(file_.section(data_, course::kSlotGadgets), road, section);
        if (!gadgets_.models.empty() && !gadgets_.placements.empty() && mdls::is_mdls(gadgets_.models)) {
            mdls::Scene sc;
            sc.color_scale = stored_color_scale(color_scale_);
            const Bytes block = mdls::to_gtm1(gadgets_.models, nullptr, sc); // (the parsed set points into it)
            const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
            gt3r::gtm1::Options o;
            o.alpha_test = true;
            o.gs_state = true;
            use_node_fog(o);
            scene::Model m = gt3r::gtm1::build_model(g, o, name + "/gadgets");
            std::string nodes;
            for (const scene::Mesh& mesh : m.meshes) nodes += " " + std::to_string(mesh.node);
            LOG_INFO("Course %s: %zu cones and boards of %zu kinds (%zu the section's); shapes of models%s", name.c_str(), gadgets_.placements.size(), gadgets_.kinds.size(),
                     gadgets_.placements.size() - gadgets_.section_from, nodes.c_str());
            if (!m.meshes.empty()) gadget_model_ = std::make_unique<render::GpuModel>(ctx, m);
            for (const Gadgets::Kind& k : gadgets_.kinds) gadget_nodes_.push_back({u16(2 * k.index)}), gadget_shadow_nodes_.push_back({u16(2 * k.index + 1)});
        }
    } catch (const std::exception& e) {
        LOG_WARN("Course %s: no cones and boards (%s)", name.c_str(), e.what());
        gadgets_ = {};
    }
    env_scenery_ = build(ctx, course::kSlotEnvironment, name + "/env", false, false, nullptr, nullptr, true);
    env_sky_ = build(ctx, course::kSlotEnvSky, name + "/env_sky", false, false, nullptr, nullptr, false, reflection_sky_lids_first);
    if (!road_.lamps.empty())
        for (size_t i = 0; i < 4; ++i)
            if (env_.lamps[i].disc_size > 0) env_highlight_models_[i] = make_env_highlight_model(ctx, env_.lamps[i].disc_rgba, color_scale_);

    vis_[size_t(View::Race)] = gt3r::course::Visibility::parse(file_.section(data_, course::kSlotWorldVis));
    vis_[size_t(View::Mirror)] = gt3r::course::Visibility::parse(file_.section(data_, course::kSlotWorldVis + 1));
    // (The race view's and its mirror's lists where a course has none for the halves.)
    const auto lists = [&](int slot, View otherwise) {
        const ByteSpan s = file_.section(data_, slot);
        return gt3r::course::Visibility::parse(s.empty() ? file_.section(data_, otherwise == View::Race ? course::kSlotWorldVis : course::kSlotWorldVis + 1) : s);
    };
    vis_[size_t(View::Half)] = lists(course::kSlotWorldVis + 2, View::Race);
    vis_[size_t(View::HalfMirror)] = lists(course::kSlotWorldVis + 5, View::Mirror);
    vis_[size_t(View::Photo)] = gt3r::course::Visibility::parse(file_.section(data_, course::kSlotPhotoVis));
    env_vis_ = gt3r::course::Visibility::parse(file_.section(data_, course::kSlotEnvironment + 1));

    // The road reflection: the sets of the shared engine's pass, and the sky of its buffer.
    if (has_road_reflection(file_, data_)) {
        try {
            mdls::Scene sc;
            sc.color_scale = stored_color_scale(color_scale_);
            reflection_course_ = road_reflection_course(file_, data_, sc);
            reflection_scenery_ = mdls::is_mdls(file_.section(data_, course::kSlotReflection));
            reflection_sky_ = build(ctx, course::kSlotSkyReflection, name + "/reflection_sky", false, false);
            if (env.size() >= 0xC20) {
                float v[4];
                std::memcpy(v, env.data() + 0xC10, 16);
                // (One strength for the three channels: the colors are near white.)
                const float gain = (v[0] + v[1] + v[2]) / 3 * v[3];
                reflection_gain_ = gain > 0 && gain <= 4 ? gain : 1.0f;
            }
        } catch (const std::exception& e) {
            LOG_WARN("Course %s: no road reflection (%s)", name.c_str(), e.what());
            reflection_course_.clear();
        }
    }

    // The lights of the course's own lit shapes: the environment's scene lights.
    if (env_.has_env) {
        env_.course_lights(lights_);
        // (A light color a hair below 0 (Togakushi Kogen's blue, -9e-7) is 0 in the program's whole numbers, rounded
        // toward 0; the shared renderer's, rounded down, would be 255.)
        for (auto& color : lights_.specular)
            for (float& c : color)
                if (c < 0 && c > -1e-3f) c = 0;
    }
    LOG_INFO("Course %s: %zu scenery models, %zu triangles, %zu textures; far %.0f m, fog %.0f / %.2f, color scale %.2f", name.c_str(),
             stats_.models, stats_.triangles, stats_.textures, env_.far_clip, env_.fog_a, env_.fog_b, color_scale_);
    if (env_.has_env && env_.grade)
        LOG_INFO("Course %s: its own grade, gammas %.3f %.3f %.3f, black %.3f, white %.3f, saturation %.3f", name.c_str(), env_.grade_g[0],
                 env_.grade_g[1], env_.grade_g[2], env_.grade_black, env_.grade_white, env_.saturation);
}

CourseScene::~CourseScene() = default;

gt3r::race::RoadSunMap road_sun_map(const course::Runway& road) {
    if (road.gtrw) return gt3r::race::road_sun_map(*road.gtrw); // Prologue
    if (!road.lamps.empty() || road.triangles.empty()) return {};

    // RNW4 uses one vertex table and 16-bit triangle indices. As in Runway::light_at,
    // b is direct sunlight. Expand it to GTRW's 16-bit A, leaving sky and lamp data out.
    gt3r::course::Road source;
    auto& segment = source.segments.emplace_back();
    segment.vertices.reserve(road.vertices.size());
    segment.vertex_attrs.reserve(road.vertices.size());
    for (const auto& v : road.vertices) {
        segment.vertices.push_back({v.pos.x, v.pos.y, v.pos.z});
        segment.vertex_attrs.push_back(u32(v.b) * 257);
    }
    segment.triangles.reserve(road.triangles.size());
    for (const auto& t : road.triangles) segment.triangles.push_back({t.v[0], t.v[1], t.v[2]});
    // The longest tracks (Nürburgring, La Sarthe) need coarser samples.
    return gt3r::race::road_sun_map(source, 4);
}

void CourseScene::apply_road_sun(render::CinemaOptions& c) {
    if (!c.tier3 || c.night_course || c.wet_road) return;
    // Scenes can be built on a worker before the view's lighting mode is known.
    // Upload on the first eligible view and reuse across cameras and retries.
    if (!road_sun_tried_) {
        road_sun_tried_ = true;
        const Uint64 start = SDL_GetTicksNS();
        const auto map = road_sun_map(road_);
        if (!map.rgba.empty() && road_sun_.create(nullptr, &gpu_, map.width, map.height, map.rgba.data())) {
            road_sun_x_ = map.x;
            road_sun_z_ = map.z;
            road_sun_scale_ = 1.0f / float(map.metres_per_texel);
            LOG_INFO("Road shade: %dx%d at %d m per texel in %.2f ms", map.width, map.height,
                     map.metres_per_texel, double(SDL_GetTicksNS() - start) / 1e6);
        }
    }
    c.road_sun = road_sun_.gpu();
    c.road_sun_x = road_sun_x_;
    c.road_sun_z = road_sun_z_;
    c.road_sun_scale = road_sun_scale_;
}

void CourseScene::load_driving_line(render::GpuContext& ctx, ByteSpan set, const std::string& name) {
    line_ = build_set(ctx, set, name, false, false), line_in_mirror_ = false;
}

ByteSpan CourseScene::section(int slot) const { return file_.section(data_, slot); }

void CourseScene::restart_animations() {
    animated_.models.restart(), animated_sky_.models.restart();
    animated_.pose_dirty = true, animated_.fast_cache.valid = false;
    animated_sky_.pose_dirty = true, animated_sky_.fast_cache.valid = false;
}
void CourseScene::begin_again() {
    restart_animations();
    std::vector<gt3r::ClutPlayer> colors = clut_animations_.state();
    for (gt3r::ClutPlayer& c : colors) c.reset();
    clut_animations_.set_state(colors);
    for (AnimatedSet* a : {&animated_, &animated_sky_}) {
        a->made.assign(a->made.size(), 0), a->frame_used.assign(a->frame_used.size(), 0);
        a->all = false, a->prune_counter = 0;
    }
    gadget_bodies_ = nullptr, line_shown_ = false;
    if (!line_in_mirror_) line_.reset(); // (Prologue's is the course's own)
}
void CourseScene::animate(float seconds, std::span<const CarState> cars) { animated_.models.tick(seconds, cars), animated_sky_.models.tick(seconds, cars); }
void CourseScene::restart_colors(float countdown) { clut_animations_.restart(countdown); }
void CourseScene::animate_colors(float seconds) { clut_animations_.animate(seconds); }
CourseScene::AnimationState CourseScene::animation_state() const {
    return {animated_.models.saved(), animated_sky_.models.saved(), clut_animations_.state()};
}
void CourseScene::set_animation_state(const AnimationState& s) {
    animated_.models.restore(s.scenery), animated_sky_.models.restore(s.sky), clut_animations_.set_state(s.colors);
    animated_.pose_dirty = true, animated_.fast_cache.valid = false;
    animated_sky_.pose_dirty = true, animated_sky_.fast_cache.valid = false;
}
void CourseScene::upload_animations(std::span<const CarState> cars) {
    clut_animations_.upload();
    if (animated_.gpu) {
        // Posed now; shaped and uploaded as the frame's views ask for them (add_items).
        animated_.models.pose(cars);
        animated_.pose_dirty = true;
        if (++animated_.prune_counter >= 60) {
            animated_.prune_counter = 0;
            if (!animated_.all) animated_.made = animated_.frame_used;
        }
        std::fill(animated_.frame_used.begin(), animated_.frame_used.end(), 0);
    }
    if (animated_sky_.gpu) {
        animated_sky_.models.pose(cars);
        bool unchanged = false, verts_only = false;
        animated_sky_.models.build_gpu_fast({}, animated_sky_.verts, animated_sky_.indices, animated_sky_.mesh_infos,
                                            animated_sky_.gpu.get(), animated_sky_.fast_cache, unchanged, verts_only);
        if (!unchanged) {
            if (verts_only) {
                if (!animated_sky_.gpu->update_vertices(animated_sky_.verts)) animated_sky_.fast_cache.valid = false;
            } else {
                animated_sky_.gpu->update_geometry_raw(animated_sky_.verts, animated_sky_.indices,
                                                       std::move(animated_sky_.mesh_infos));
            }
        }
    }
}

void CourseScene::make_animated(const std::vector<u16>* nodes) const {
    AnimatedSet& a = animated_;
    if (!a.gpu || a.is_animated.empty()) return;
    bool more = false;
    if (!nodes) {
        if (!a.all) a.all = true, more = true;
    } else {
        for (u16 n : *nodes) {
            if (n >= a.is_animated.size() || !a.is_animated[n]) continue;
            a.frame_used[n] = 1;
            if (!a.all && !a.made[n]) a.made[n] = 1, more = true;
        }
    }
    if (!more && !a.pose_dirty) return;
    const std::span<const u8> wanted = a.all ? std::span<const u8>{} : std::span<const u8>(a.made);
    bool unchanged = false, verts_only = false;
    a.models.build_gpu_fast(wanted, a.verts, a.indices, a.mesh_infos, a.gpu.get(), a.fast_cache, unchanged, verts_only);
    if (!unchanged) {
        if (verts_only) {
            if (!a.gpu->update_vertices(a.verts)) {
                a.fast_cache.valid = false;
                a.models.build_gpu_fast(wanted, a.verts, a.indices, a.mesh_infos, a.gpu.get(), a.fast_cache, unchanged,
                                        verts_only);
                a.gpu->update_geometry_raw(a.verts, a.indices, std::move(a.mesh_infos));
            }
        } else {
            a.gpu->update_geometry_raw(a.verts, a.indices, std::move(a.mesh_infos));
        }
    }
    a.pose_dirty = false;
}

CourseProxyFilter CourseProxyFilter::build(std::vector<ProxyNodeInfo>& info, const std::vector<u16>& all_nodes,
                                           const std::vector<std::vector<u16>>& l2,
                                           const std::vector<std::vector<u16>>& l8) {
    CourseProxyFilter f;
    const size_t N = info.size();
    f.suppressed_mask.assign(N, 0);
    if (N == 0) return f;
    if (l2.empty()) {
        f.kept_nodes = all_nodes;
        return f;
    }

    // Co-occurrence matrix across all slot 2 visibility lists.
    std::vector<u8> co(N * N, 0);
    for (const auto& lst : l2) {
        for (u16 a : lst)
            if (a < N) ++info[a].lists2;
        for (size_t i = 0; i < lst.size(); ++i) {
            const u16 a = lst[i];
            if (a >= N) continue;
            for (size_t j = i + 1; j < lst.size(); ++j) {
                const u16 b = lst[j];
                if (b >= N) continue;
                co[a * N + b] = co[b * N + a] = 1;
            }
        }
    }
    for (const auto& lst : l8)
        for (u16 a : lst)
            if (a < N) ++info[a].lists8;

    auto box_vol = [](const float mn[3], const float mx[3]) {
        return std::max(0.0f, mx[0] - mn[0]) * std::max(0.0f, mx[1] - mn[1]) * std::max(0.0f, mx[2] - mn[2]);
    };
    auto inter_vol = [&](const ProxyNodeInfo& a, const ProxyNodeInfo& b) {
        float imn[3], imx[3];
        for (int k = 0; k < 3; ++k) {
            imn[k] = std::max(a.mn[k], b.mn[k]);
            imx[k] = std::min(a.mx[k], b.mx[k]);
            if (imx[k] <= imn[k]) return 0.0f;
        }
        return box_vol(imn, imx);
    };

    // Start with all static nodes referenced by slot 2 (drop unused alternate-layout / dead nodes).
    std::vector<u8> alive(N, 0);
    for (u16 n : all_nodes) {
        if (n < N && info[n].valid && info[n].lists2 > 0) alive[n] = 1;
        else ++f.dropped_unused;
    }

    // Phase 1 (when Photo Mode slot 8 is present): drop any race-only node (lists8 == 0) that
    // overlaps >= 50% with an alive Photo Mode node (lists8 > 0), even if a transition Vls0 list
    // briefly draws both together (e.g. Infineon NASCAR road proxies n480/n479 and Sarthe proxies).
    const bool has_s8 = !l8.empty();
    if (has_s8) {
        for (size_t i = 0; i < N; ++i) {
            if (!alive[i] || info[i].lists8 > 0) continue;
            const float vi = box_vol(info[i].mn, info[i].mx);
            for (size_t j = 0; j < N; ++j) {
                if (i == j || !alive[j] || info[j].lists8 == 0) continue;
                const float iv = inter_vol(info[i], info[j]);
                const float mv = std::min(vi, box_vol(info[j].mn, info[j].mx));
                if (mv > 1e-3f && iv / mv >= 0.50f) {
                    alive[i] = 0;
                    ++f.dropped_proxies;
                    break;
                }
            }
        }
    }

    // Collect remaining candidate mutually-exclusive overlapping pairs (ov_min >= 50%).
    std::vector<std::vector<u16>> raw(N);
    for (size_t i = 0; i < N; ++i) {
        if (!alive[i]) continue;
        const float vi = box_vol(info[i].mn, info[i].mx);
        for (size_t j = i + 1; j < N; ++j) {
            if (!alive[j] || co[i * N + j]) continue;
            const float iv = inter_vol(info[i], info[j]);
            const float mv = std::min(vi, box_vol(info[j].mn, info[j].mx));
            if (mv > 1e-3f && iv / mv >= 0.50f) {
                raw[i].push_back(u16(j));
                raw[j].push_back(u16(i));
            }
        }
    }

    // Filter out accidental containment of tiny props inside unrelated huge curved terrain AABBs
    // (e.g. a 1m prop inside a 300m hillside box): keep a conflict edge when either (a) the two
    // boxes have comparable volume (>= 10%), or (b) the larger box is covered >= 25% in total by
    // its mutually-exclusive overlapping neighbors (true 1-to-many LOD mega-proxy).
    std::vector<float> self_cov(N, 0.0f);
    for (size_t i = 0; i < N; ++i) {
        if (!alive[i] || raw[i].empty()) continue;
        const float vi = box_vol(info[i].mn, info[i].mx);
        float sum_iv = 0.0f;
        for (u16 c : raw[i]) sum_iv += inter_vol(info[i], info[c]);
        self_cov[i] = vi > 1e-3f ? sum_iv / vi : 1.0f;
    }
    std::vector<std::vector<u16>> conflicts(N);
    for (size_t i = 0; i < N; ++i) {
        if (!alive[i]) continue;
        const float vi = box_vol(info[i].mn, info[i].mx);
        for (u16 j : raw[i]) {
            if (j <= i) continue;
            const float vj = box_vol(info[j].mn, info[j].mx);
            const float vratio = std::max(vi, vj) > 1e-3f ? std::min(vi, vj) / std::max(vi, vj) : 1.0f;
            const size_t bigger = vi >= vj ? i : size_t(j);
            if (vratio >= 0.10f || self_cov[bigger] >= 0.25f) {
                conflicts[i].push_back(j);
                conflicts[j].push_back(u16(i));
                ++f.conflict_pairs;
            }
        }
    }

    // Statically resolve remaining same-tier conflicts into one invariant max-detail independent
    // set so distant proxies never swap/pop when the camera moves:
    //  Phase 2: while any conflict edge remains among alive nodes, iteratively eliminate the
    //  weakest proxy (lowest ratio of its own triangles to the total triangles of its alive
    //  conflicting neighbors). A 105-tri proxy conflicting with 7 high-detail nodes totaling
    //  7,814 tris scores 0.013 and is dropped before any of the high-detail nodes.
    std::vector<u8> dropped_phase2(N, 0);
    for (;;) {
        int worst = -1;
        double worst_ratio = 1e30;
        u32 worst_tris = 0;
        for (size_t i = 0; i < N; ++i) {
            if (!alive[i] || conflicts[i].empty()) continue;
            double neighbor_tris = 0;
            for (u16 c : conflicts[i])
                if (alive[c]) neighbor_tris += std::max<u32>(info[c].tris, 1);
            if (neighbor_tris <= 0) continue;
            const double ratio = double(std::max<u32>(info[i].tris, 1)) / neighbor_tris;
            if (worst < 0 || ratio < worst_ratio - 1e-12 || (std::fabs(ratio - worst_ratio) <= 1e-12 && info[i].tris < worst_tris)) {
                worst = int(i);
                worst_ratio = ratio;
                worst_tris = info[i].tris;
            }
        }
        if (worst < 0) break;
        alive[size_t(worst)] = 0;
        dropped_phase2[size_t(worst)] = 1;
        ++f.dropped_proxies;
    }
    //  Phase 3: maximal independent set re-insertion for Phase 2 drops — if a node was dropped
    //  earlier because of a neighbor that was itself eliminated later, restore it (highest
    //  triangle count first). Never restores Phase 1 (lists8 == 0) proxies.
    std::vector<u16> dropped;
    for (u16 n : all_nodes)
        if (n < N && dropped_phase2[n]) dropped.push_back(n);
    std::stable_sort(dropped.begin(), dropped.end(), [&](u16 a, u16 b) { return info[a].tris > info[b].tris; });
    for (u16 n : dropped) {
        bool blocked = false;
        for (u16 c : conflicts[n])
            if (alive[c]) {
                blocked = true;
                break;
            }
        if (!blocked) {
            alive[n] = 1;
            --f.dropped_proxies;
        }
    }

    for (u16 n : all_nodes) {
        if (n < N && alive[n]) f.kept_nodes.push_back(n);
        else if (n < N) f.suppressed_mask[n] = 1;
    }
    // What stands in each dropped node's place: the kept nodes overlapping it (>= 50% of the smaller box). When the view's own
    // list names a dropped node, those are left out, so the game's choice for that place stands (select()).
    f.rivals.resize(N);
    for (size_t i = 0; i < N; ++i) {
        if (!f.suppressed_mask[i] || !info[i].valid) continue;
        const float vi = box_vol(info[i].mn, info[i].mx);
        for (u16 j : f.kept_nodes) {
            const float mv = std::min(vi, box_vol(info[j].mn, info[j].mx));
            if (mv > 1e-3f && inter_vol(info[i], info[j]) / mv >= 0.50f) f.rivals[i].push_back(j);
        }
    }
    return f;
}

void CourseProxyFilter::select(const std::vector<u16>& active_list, std::vector<u8>& state, std::vector<u16>& out) const {
    out.clear();
    out.reserve(kept_nodes.size() + active_list.size());
    size_t cap = suppressed_mask.size();
    for (u16 n : active_list) cap = std::max(cap, size_t(n) + 1);
    for (u16 n : kept_nodes) cap = std::max(cap, size_t(n) + 1);
    state.assign(cap, 0);
    // The view's own list whole and in its order (nearby transparent scenery keeps its painter's order; the animated nodes
    // are in it), so nothing the original draws from here goes missing.
    for (u16 n : active_list) {
        if (state[n]) continue;
        state[n] = 1;
        out.push_back(n);
    }
    // Then the kept nodes, but not those standing in for a node the list names (the near model where the list has the far one).
    for (u16 n : active_list)
        if (n < rivals.size())
            for (u16 r : rivals[n]) state[r] = 1;
    for (u16 n : kept_nodes) {
        if (state[n]) continue;
        state[n] = 1;
        out.push_back(n);
    }
}

void SoftwareOccluder::clear() { raw_.fill(0.0f); }

void SoftwareOccluder::rasterize_triangle(const render::Mat4& vp, const Tri& tri) {
    struct ClipV {
        float x, y, w;
    };
    auto xform = [&](const float p[3]) -> ClipV {
        return {
            vp.at(0, 0) * p[0] + vp.at(0, 1) * p[1] + vp.at(0, 2) * p[2] + vp.at(0, 3),
            vp.at(1, 0) * p[0] + vp.at(1, 1) * p[1] + vp.at(1, 2) * p[2] + vp.at(1, 3),
            vp.at(3, 0) * p[0] + vp.at(3, 1) * p[1] + vp.at(3, 2) * p[2] + vp.at(3, 3),
        };
    };
    constexpr float kNear = 0.25f;
    const ClipV in[3] = {xform(tri.v[0]), xform(tri.v[1]), xform(tri.v[2])};
    if (in[0].w <= kNear && in[1].w <= kNear && in[2].w <= kNear) return;
    if ((in[0].x < -in[0].w && in[1].x < -in[1].w && in[2].x < -in[2].w) ||
        (in[0].x > in[0].w && in[1].x > in[1].w && in[2].x > in[2].w) ||
        (in[0].y < -in[0].w && in[1].y < -in[1].w && in[2].y < -in[2].w) ||
        (in[0].y > in[0].w && in[1].y > in[1].w && in[2].y > in[2].w))
        return;

    ClipV poly[4];
    int n_out = 0;
    if (in[0].w >= kNear && in[1].w >= kNear && in[2].w >= kNear) {
        poly[0] = in[0], poly[1] = in[1], poly[2] = in[2], n_out = 3;
    } else {
        for (int i = 0; i < 3; ++i) {
            const ClipV& a = in[i];
            const ClipV& b = in[(i + 1) % 3];
            const bool a_in = a.w >= kNear, b_in = b.w >= kNear;
            if (a_in) poly[n_out++] = a;
            if (a_in != b_in) {
                const float t = (kNear - a.w) / (b.w - a.w);
                poly[n_out++] = {a.x + t * (b.x - a.x), a.y + t * (b.y - a.y), kNear};
            }
        }
        if (n_out < 3) return;
    }

    auto draw_tri = [&](const ClipV& c0, const ClipV& c1, const ClipV& c2) {
        const float iw0 = 0.998f / c0.w, iw1 = 0.998f / c1.w, iw2 = 0.998f / c2.w;
        float sx0 = (c0.x / c0.w * 0.5f + 0.5f) * float(kW);
        float sy0 = (c0.y / c0.w * 0.5f + 0.5f) * float(kH);
        float sx1 = (c1.x / c1.w * 0.5f + 0.5f) * float(kW);
        float sy1 = (c1.y / c1.w * 0.5f + 0.5f) * float(kH);
        float sx2 = (c2.x / c2.w * 0.5f + 0.5f) * float(kW);
        float sy2 = (c2.y / c2.w * 0.5f + 0.5f) * float(kH);
        float w0 = iw0, w1 = iw1, w2 = iw2;

        float area2 = (sx1 - sx0) * (sy2 - sy0) - (sy1 - sy0) * (sx2 - sx0);
        if (area2 <= 0.0f) {
            if (!tri.double_sided || area2 == 0.0f) return;
            std::swap(sx1, sx2);
            std::swap(sy1, sy2);
            std::swap(w1, w2);
            area2 = -area2;
        }
        if (area2 < 0.5f) return;

        const int ix0 = std::max(0, int(std::floor(std::min({sx0, sx1, sx2}))));
        const int ix1 = std::min(kW - 1, int(std::floor(std::max({sx0, sx1, sx2}))));
        const int iy0 = std::max(0, int(std::floor(std::min({sy0, sy1, sy2}))));
        const int iy1 = std::min(kH - 1, int(std::floor(std::max({sy0, sy1, sy2}))));
        if (ix0 > ix1 || iy0 > iy1) return;

        const float A0 = sy0 - sy1, B0 = sx1 - sx0, C0 = sx0 * sy1 - sx1 * sy0;
        const float A1 = sy1 - sy2, B1 = sx2 - sx1, C1 = sx1 * sy2 - sx2 * sy1;
        const float A2 = sy2 - sy0, B2 = sx0 - sx2, C2 = sx2 * sy0 - sx0 * sy2;

        const float inv_area = 1.0f / area2;
        const float diw_dx = ((w1 - w0) * (sy2 - sy0) - (w2 - w0) * (sy1 - sy0)) * inv_area;
        const float diw_dy = ((w2 - w0) * (sx1 - sx0) - (w1 - w0) * (sx2 - sx0)) * inv_area;
        const float iw_floor = std::min({w0, w1, w2});

        const float px0 = float(ix0) + 0.5f, py0 = float(iy0) + 0.5f;
        float r0 = A0 * px0 + B0 * py0 + C0;
        float r1 = A1 * px0 + B1 * py0 + C1;
        float r2 = A2 * px0 + B2 * py0 + C2;
        float riw = w0 + diw_dx * (px0 - sx0) + diw_dy * (py0 - sy0);

        // Watertight pixel-center rasterization so adjacent triangles of the same wall leave no
        // cracks along shared edges; build_tiles() erodes silhouettes conservatively afterward.
        for (int y = iy0; y <= iy1; ++y) {
            float e0 = r0, e1 = r1, e2 = r2, iw = riw;
            float* row = &raw_[size_t(y) * kW];
            bool hit = false;
            for (int x = ix0; x <= ix1; ++x) {
                if (e0 >= 0.0f && e1 >= 0.0f && e2 >= 0.0f) {
                    hit = true;
                    const float c_iw = iw > iw_floor ? iw : iw_floor;
                    if (c_iw > row[x]) row[x] = c_iw;
                } else if (hit) {
                    break; // convex triangle: once exited on this scanline, no more pixels inside
                }
                e0 += A0, e1 += A1, e2 += A2, iw += diw_dx;
            }
            r0 += B0, r1 += B1, r2 += B2, riw += diw_dy;
        }
    };
    draw_tri(poly[0], poly[1], poly[2]);
    if (n_out == 4) draw_tri(poly[0], poly[2], poly[3]);
}

void SoftwareOccluder::build_tiles() {
    // 5-tap conservative cross min-erosion (center + 4 orthogonal neighbors): preserves solid wall
    // interiors watertightly while shrinking silhouettes inward by 1 cell without over-eroding corners.
    for (int y = 0; y < kH; ++y) {
        const float* r_up = &raw_[size_t(std::max(y - 1, 0)) * kW];
        const float* r_mid = &raw_[size_t(y) * kW];
        const float* r_dn = &raw_[size_t(std::min(y + 1, kH - 1)) * kW];
        float* dst = &buf_[size_t(y) * kW];
        for (int x = 0; x < kW; ++x) {
            const float c = r_mid[x];
            if (c == 0.0f) {
                dst[x] = 0.0f;
                continue;
            }
            const float l = r_mid[x > 0 ? x - 1 : 0];
            const float r = r_mid[x + 1 < kW ? x + 1 : kW - 1];
            dst[x] = std::min({c, l, r, r_up[x], r_dn[x]});
        }
    }
    for (int ty = 0; ty < kTilesY; ++ty) {
        for (int tx = 0; tx < kTilesX; ++tx) {
            float mn = 1e30f;
            const int y0 = ty * kTileH, x0 = tx * kTileW;
            for (int y = y0; y < y0 + kTileH; ++y) {
                const float* row = &buf_[size_t(y) * kW + size_t(x0)];
                for (int x = 0; x < kTileW; ++x)
                    if (row[x] < mn) mn = row[x];
            }
            tile_min_[size_t(ty * kTilesX + tx)] = mn;
        }
    }
}

bool SoftwareOccluder::aabb_occluded(const render::Mat4& vp, const float mn[3], const float mx[3]) const {
    constexpr float kPad = 0.15f;
    constexpr float kNear = 0.25f;
    const float xs[2] = {mn[0] - kPad, mx[0] + kPad};
    const float ys[2] = {mn[1] - kPad, mx[1] + kPad};
    const float zs[2] = {mn[2] - kPad, mx[2] + kPad};
    float min_sx = 1e30f, max_sx = -1e30f, min_sy = 1e30f, max_sy = -1e30f, min_w = 1e30f;
    for (int i = 0; i < 8; ++i) {
        const float x = xs[i & 1], y = ys[(i >> 1) & 1], z = zs[(i >> 2) & 1];
        const float cw = vp.at(3, 0) * x + vp.at(3, 1) * y + vp.at(3, 2) * z + vp.at(3, 3);
        if (cw <= kNear) return false; // crosses or behind near plane: never cull
        const float cx = vp.at(0, 0) * x + vp.at(0, 1) * y + vp.at(0, 2) * z + vp.at(0, 3);
        const float cy = vp.at(1, 0) * x + vp.at(1, 1) * y + vp.at(1, 2) * z + vp.at(1, 3);
        const float iw = 1.0f / cw;
        const float sx = (cx * iw * 0.5f + 0.5f) * float(kW);
        const float sy = (cy * iw * 0.5f + 0.5f) * float(kH);
        if (sx < min_sx) min_sx = sx;
        if (sx > max_sx) max_sx = sx;
        if (sy < min_sy) min_sy = sy;
        if (sy > max_sy) max_sy = sy;
        if (cw < min_w) min_w = cw;
    }
    if (max_sx < 0.0f || min_sx >= float(kW) || max_sy < 0.0f || min_sy >= float(kH)) return true;

    const int qx0 = std::clamp(int(std::floor(min_sx)), 0, kW - 1);
    const int qx1 = std::clamp(int(std::floor(max_sx)), 0, kW - 1);
    const int qy0 = std::clamp(int(std::floor(min_sy)), 0, kH - 1);
    const int qy1 = std::clamp(int(std::floor(max_sy)), 0, kH - 1);
    const float box_max_iw = 1.0f / min_w;

    const int tx0 = qx0 / kTileW, tx1 = qx1 / kTileW;
    const int ty0 = qy0 / kTileH, ty1 = qy1 / kTileH;
    bool all_tiles_occluded = true;
    for (int ty = ty0; ty <= ty1 && all_tiles_occluded; ++ty)
        for (int tx = tx0; tx <= tx1; ++tx)
            if (tile_min_[size_t(ty * kTilesX + tx)] < box_max_iw) {
                all_tiles_occluded = false;
                break;
            }
    if (all_tiles_occluded) return true;

    for (int y = qy0; y <= qy1; ++y) {
        const float* row = &buf_[size_t(y) * kW];
        for (int x = qx0; x <= qx1; ++x)
            if (row[x] < box_max_iw) return false;
    }
    return true;
}

void CourseScene::build_proxy_table() const {
    if (proxy_table_built_) return;
    proxy_table_built_ = true;
    auto read_vls_lists = [&](int slot) {
        std::vector<std::vector<u16>> out;
        const ByteSpan b = file_.section(data_, slot);
        if (b.size() < 0x30 || std::memcmp(b.data(), "Vls0", 4) != 0) return out;
        const u16 nx = rd16(b, 0x10), nz = rd16(b, 0x12);
        const u32 cells_off = rd32(b, 0x14);
        std::vector<u32> seen_offs;
        for (u32 i = 0; i < u32(nx) * u32(nz); ++i) {
            if (cells_off + 4u * i + 4 > b.size()) break;
            const u32 cell = rd32(b, cells_off + 4u * i);
            if (!cell || cell >= b.size()) continue;
            for (size_t p = cell; p + 4 <= b.size(); p += 4) {
                const u32 pt = rd32(b, p);
                if (!pt || pt + 4 > b.size()) break;
                const u32 loff = rd32(b, pt);
                if (!loff || loff + 2 > b.size()) continue;
                if (std::find(seen_offs.begin(), seen_offs.end(), loff) != seen_offs.end()) continue;
                seen_offs.push_back(loff);
                const u16 count = rd16(b, loff);
                std::vector<u16> l;
                l.reserve(count);
                for (u16 k = 0; k < count && loff + 2 + 2u * k + 2 <= b.size(); ++k) l.push_back(rd16(b, loff + 2 + 2u * k));
                out.push_back(std::move(l));
            }
        }
        return out;
    };
    const auto l2 = read_vls_lists(course::kSlotWorldVis);
    const auto l8 = read_vls_lists(course::kSlotPhotoVis);
    proxy_filter_ = CourseProxyFilter::build(proxy_info_, all_scenery_nodes_, l2, l8);
    LOG_INFO("Draw distance proxy filter: %zu static nodes kept, %zu never-in-Vls0 dropped, %zu proxies suppressed (%zu conflict pairs)",
             proxy_filter_.kept_nodes.size(), proxy_filter_.dropped_unused, proxy_filter_.dropped_proxies, proxy_filter_.conflict_pairs);

    // Extract large solid opaque triangles (>= 1.5 m^2) per kept static node for conservative
    // software occlusion culling of distant non-Vls0 nodes (primarily dense towns like Assisi).
    const render::GpuModel::Geometry* g = scenery_ ? scenery_->geometry() : nullptr;
    if (g && !proxy_info_.empty()) {
        constexpr u32 kNonOcc = scene::kAlphaBlend | scene::kAdditive | scene::kAlphaTest | scene::kMultiplyDest | scene::kAlphaOnly |
                                scene::kDepthOnly | scene::kNoDepthWrite | scene::kAlphaFailBlend | scene::kDestAlphaTest | scene::kGlass |
                                scene::kCoplanarOverlay;
        const size_t N = proxy_info_.size();
        std::vector<std::vector<SoftwareOccluder::Tri>> per_node(N);
        const auto& meshes = scenery_->meshes();
        for (size_t mi = 0; mi < meshes.size(); ++mi) {
            const render::GpuModel::MeshInfo& m = meshes[mi];
            if (m.node < 0 || size_t(m.node) >= N) continue;
            if (size_t(m.node) < proxy_filter_.suppressed_mask.size() && proxy_filter_.suppressed_mask[size_t(m.node)]) continue;
            const size_t v_first = size_t(m.vertex_offset);
            const size_t v_end = mi + 1 < meshes.size() ? size_t(meshes[mi + 1].vertex_offset) : g->vertices.size();
            if (v_end < v_first || v_end > g->vertices.size()) continue;
            auto& dst = per_node[size_t(m.node)];
            for (const scene::Primitive& p : m.primitives) {
                if (p.flags & kNonOcc) continue;
                const bool dbl = (p.flags & scene::kDoubleSided) != 0;
                const size_t ibase = size_t(m.index_offset) + p.first_index;
                for (u32 k = 0; k + 2 < p.index_count && ibase + k + 2 < g->indices.size(); k += 3) {
                    const u32 i0 = g->indices[ibase + k], i1 = g->indices[ibase + k + 1], i2 = g->indices[ibase + k + 2];
                    if (i0 >= v_end - v_first || i1 >= v_end - v_first || i2 >= v_end - v_first) continue;
                    const auto& gv0 = g->vertices[v_first + i0].pos;
                    const auto& gv1 = g->vertices[v_first + i1].pos;
                    const auto& gv2 = g->vertices[v_first + i2].pos;
                    const render::Vec3 a = m.transform.transform_point({gv0[0], gv0[1], gv0[2]});
                    const render::Vec3 b = m.transform.transform_point({gv1[0], gv1[1], gv1[2]});
                    const render::Vec3 c = m.transform.transform_point({gv2[0], gv2[1], gv2[2]});
                    const render::Vec3 normal = render::cross(b - a, c - a);
                    // 0.5 * |normal| >= 1.5 m^2  <=>  |normal|^2 >= 9.0
                    if (render::dot(normal, normal) < 9.0f) continue;
                    SoftwareOccluder::Tri t;
                    t.v[0][0] = a.x, t.v[0][1] = a.y, t.v[0][2] = a.z;
                    t.v[1][0] = b.x, t.v[1][1] = b.y, t.v[1][2] = b.z;
                    t.v[2][0] = c.x, t.v[2][1] = c.y, t.v[2][2] = c.z;
                    t.double_sided = dbl;
                    dst.push_back(t);
                }
            }
        }
        occ_node_start_.resize(N + 1, 0);
        size_t total = 0;
        for (size_t n = 0; n < N; ++n) {
            occ_node_start_[n] = u32(total);
            total += per_node[n].size();
        }
        occ_node_start_[N] = u32(total);
        occ_tris_.reserve(total);
        for (auto& v : per_node) occ_tris_.insert(occ_tris_.end(), v.begin(), v.end());
    }
}

const std::vector<u16>* CourseScene::unlimited_nodes(const render::Vec3& eye, View base_view) const {
    if (all_scenery_nodes_.empty()) return nullptr;
    const std::vector<u16>* base = visible_nodes(eye, base_view);
    if (!base) return nullptr;
    build_proxy_table();
    // One list per list of the view's: the same pointer while the view's list stays, a new one when it switches (SceneryFade
    // fades by the list's identity).
    auto [it, made] = unlimited_lists_.try_emplace(base);
    if (made) proxy_filter_.select(*base, seen_nodes_, it->second);
    return &it->second;
}

const std::vector<u16>* CourseScene::cull_unlimited(const std::vector<u16>* nodes, const render::Vec3& eye, View base_view,
                                                    const render::Mat4& vp) const {
    const std::vector<u16>* base = visible_nodes(eye, base_view);
    if (!nodes || !base || occ_tris_.empty()) return nodes;

    // Extract 5 frustum planes (left, right, bottom, top, near) for quick AABB reject.
    float pl[5][4];
    for (int i = 0; i < 4; ++i) {
        pl[0][i] = vp.at(3, i) + vp.at(0, i); // left:   w + x >= 0
        pl[1][i] = vp.at(3, i) - vp.at(0, i); // right:  w - x >= 0
        pl[2][i] = vp.at(3, i) + vp.at(1, i); // bottom: w + y >= 0
        pl[3][i] = vp.at(3, i) - vp.at(1, i); // top:    w - y >= 0
        pl[4][i] = vp.at(3, i);               // near:   w >= 0
    }
    auto aabb_outside = [&](const float mn[3], const float mx[3]) {
        for (int k = 0; k < 5; ++k) {
            const float px = pl[k][0] >= 0 ? mx[0] : mn[0];
            const float py = pl[k][1] >= 0 ? mx[1] : mn[1];
            const float pz = pl[k][2] >= 0 ? mx[2] : mn[2];
            if (pl[k][0] * px + pl[k][1] * py + pl[k][2] * pz + pl[k][3] < 0.0f) return true;
        }
        return false;
    };

    // 1. The view's own list's nodes stay; the others (the extra ones) only inside the frustum.
    const size_t N = proxy_info_.size();
    size_t cap = N;
    for (u16 n : *base) cap = std::max(cap, size_t(n) + 1);
    for (u16 n : *nodes) cap = std::max(cap, size_t(n) + 1);
    seen_nodes_.assign(cap, 0);
    for (u16 n : *base) seen_nodes_[n] = 1;
    culled_nodes_.clear();
    culled_nodes_.reserve(nodes->size());
    std::vector<u8>& extra = culled_extra_;
    extra.clear();
    size_t extra_count = 0;
    for (u16 n : *nodes) {
        const bool own = seen_nodes_[n] != 0;
        if (!own && size_t(n) < N && proxy_info_[n].valid && aabb_outside(proxy_info_[n].mn, proxy_info_[n].mx)) continue;
        culled_nodes_.push_back(n);
        extra.push_back(own ? 0 : 1);
        extra_count += own ? 0 : 1;
    }
    // Only pay to rasterize foreground occluders when enough extra frustum-visible nodes exist.
    if (extra_count < 24) return &culled_nodes_;

    // 2. Rasterize large solid walls/hills from nearby frustum-visible nodes of the view's list (within 250 m).
    occ_.clear();
    constexpr float kMaxOccDist2 = 250.0f * 250.0f;
    for (size_t i = 0; i < culled_nodes_.size(); ++i) {
        if (extra[i]) continue;
        const u16 n = culled_nodes_[i];
        if (size_t(n) + 1 >= occ_node_start_.size()) continue;
        const u32 beg = occ_node_start_[n], end = occ_node_start_[size_t(n) + 1];
        if (beg >= end || size_t(n) >= N || !proxy_info_[n].valid) continue;
        const ProxyNodeInfo& info = proxy_info_[n];
        // Distance from eye to closest point of AABB
        const float dx = std::max({info.mn[0] - eye.x, 0.0f, eye.x - info.mx[0]});
        const float dy = std::max({info.mn[1] - eye.y, 0.0f, eye.y - info.mx[1]});
        const float dz = std::max({info.mn[2] - eye.z, 0.0f, eye.z - info.mx[2]});
        if (dx * dx + dy * dy + dz * dz > kMaxOccDist2) continue;
        if (aabb_outside(info.mn, info.mx)) continue;
        for (u32 ti = beg; ti < end; ++ti) occ_.rasterize_triangle(vp, occ_tris_[ti]);
    }
    occ_.build_tiles();

    // 3. Remove the extra nodes conservatively hidden behind those walls.
    size_t write = 0;
    for (size_t i = 0; i < culled_nodes_.size(); ++i) {
        const u16 n = culled_nodes_[i];
        if (extra[i] && size_t(n) < N && proxy_info_[n].valid && occ_.aabb_occluded(vp, proxy_info_[n].mn, proxy_info_[n].mx)) continue;
        culled_nodes_[write++] = n;
    }
    culled_nodes_.resize(write);
    return &culled_nodes_;
}

void CourseScene::add_items(std::vector<render::DrawItem>& items, const render::Vec3& eye, View view,
                            const gt3r::race::SceneryFade* fade, const std::vector<u16>* nodes_override,
                            float gadget_distance) const {
    const render::ItemLights* lights = env_.has_env ? &lights_ : nullptr;
    const bool mirror = view == View::Mirror || view == View::HalfMirror;
    // The sky is drawn round the camera with the view's translation taken off.
    const render::GpuModel* sky = mirror && mirror_sky_ ? mirror_sky_.get() : sky_.get();
    const render::GpuModel* planes = !(mirror && mirror_sky_) && animated_sky_.gpu && animated_sky_.gpu->valid() ? animated_sky_.gpu.get() : nullptr;
    for (const render::GpuModel* model : {sky, planes}) {
        if (!model) continue;
        // With its own depth (the dome's flat top lies behind its upper ring and must not cover
        // it), cleared after it; no fog.
        render::DrawItem it{model, render::translate(eye), 0};
        it.in_order = true;
        it.in_order_join = model == planes && sky;
        it.depth_reset = model == planes || !planes;
        it.no_fog = true;
        it.draw_distance = 0;
        it.lights = lights;
        items.push_back(it);
    }
    if (backdrop_ && !mirror) {
        render::DrawItem it{backdrop_.get(), {}, 0};
        it.draw_distance = 0;
        it.lights = lights;
        it.sphere_map = true;
        // Its depth is that of a point a hundred times nearer, so its far plane lies a hundred
        // times as far as the scenery's; the depth is cleared after it.
        backdrop_depth(it);
        it.frame_alpha = true;
        it.guard_band = true;
        it.in_order = true;
        it.depth_reset = true;
        items.push_back(it);
    }
    const std::vector<u16>* nodes = nodes_override ? nodes_override : fade ? fade->solid() : visible_nodes(eye, view);
    {
        render::DrawItem it{scenery_.get(), {}, 0};
        it.nodes = nodes;   // the list's models in its order
        it.in_order = true; // (in file order without a list)
        it.frame_alpha = true;
        it.lights = lights;
        it.sphere_map = true;
        it.guard_band = true;
        items.push_back(it);
        // The animated models with the scenery they were taken from.
        make_animated(nodes);
        if (animated_.gpu && animated_.gpu->valid()) {
            it.model = animated_.gpu.get();
            it.in_order_join = true;
            items.push_back(it);
        }
    }
    if (line_ && line_shown_ && (!mirror || line_in_mirror_)) {
        render::DrawItem it{line_.get(), {}, 0};
        it.in_order = true;
        it.lights = lights;
        it.guard_band = true;
        items.push_back(it);
    }
    // The cones and boards near the camera (lit by the course's lights, scene light 0 in the
    // program), each kind's shape at its place and turn.
    if (gadget_model_ && !mirror) {
        // Cone shadows: gated by scene light 0 (Env0 +0x10 bit 11: 0x33ED2C, 0x340174) and projected along
        // -scene_light0_dir (Env0 +0xAD0 -> 0x3E50E0 -> 0x3E4968). Normalize L so grazing threshold -0.05 is
        // scale-invariant (e.g. Laguna's |scene_light0_dir| ~= 0.047).
        const bool cone_shadows = (env_.scene_light_mask & 1) != 0 && !gadget_shadow_nodes_.empty();
        const render::Vec3 raw_l{-env_.scene_light0_dir[0], -env_.scene_light0_dir[1], -env_.scene_light0_dir[2]};
        const float l_len = render::length(raw_l);
        const render::Vec3 shadow_l = l_len > 1e-6f ? raw_l * (1.0f / l_len) : render::Vec3{0, -1, 0};
        for (size_t g = 0; g < gadgets_.placements.size(); ++g) {
            const Gadgets::Placement& p = gadgets_.placements[g];
            if (p.kind < 0 || size_t(p.kind) >= gadget_nodes_.size()) continue;
            // Where the cars have left it, or at its place.
            const GadgetBodies::Body* body = gadget_bodies_ && g < gadget_bodies_->bodies().size() ? &gadget_bodies_->bodies()[g] : nullptr;
            if (body && body->removed) continue;
            const course::Vec3 pos = body ? body->pos : p.position;
            const float dx = pos.x - eye.x, dy = pos.y - eye.y, dz = pos.z - eye.z;
            if (dx * dx + dy * dy + dz * dz > gadget_distance * gadget_distance) continue;
            const std::array<float, 9> r = body ? body->rot : Gadgets::rotation(p.angles);
            render::Mat4 at;
            for (int i = 0; i < 3; ++i)
                for (int j = 0; j < 3; ++j) at.at(i, j) = r[size_t(i * 3 + j)];
            at.at(0, 3) = pos.x, at.at(1, 3) = pos.y, at.at(2, 3) = pos.z;
            // The light on the road under it, and the road's plane there (0x3E29F8).
            if (gadget_light_.size() != gadgets_.placements.size()) gadget_light_.assign(gadgets_.placements.size(), {});
            GadgetLight& l = gadget_light_[g];
            if (!l.known || l.at.x != pos.x || l.at.y != pos.y || l.at.z != pos.z) {
                l.known = true, l.at = pos;
                road_.light_at(pos.x, pos.z, pos.y + 1.0f, l.sun, l.sky);
                float y;
                int tri = -1;
                l.plane = {0, 1, 0, -pos.y};
                if (road_.height_at(pos.x, pos.z, pos.y + 1.0f, y, &tri) && tri >= 0) {
                    const auto v3 = [&](int k) { const auto& q = road_.vertices[road_.triangles[size_t(tri)].v[size_t(k)]].pos; return render::Vec3{q.x, q.y, q.z}; };
                    const render::Vec3 a = v3(0);
                    render::Vec3 n = render::normalize(render::cross(v3(1) - a, v3(2) - a));
                    if (n.y < 0) n = n * -1.0f;
                    if (n.y > 0.2f) l.plane = {n.x, n.y, n.z, -render::dot(n, a)};
                }
                // (A cone that stands above the road file's surface, Tsukuba's pit lane: on the level it stands on.)
                float low = 0;
                for (const Gadgets::Kind& k : gadgets_.kinds)
                    if (k.index == p.kind)
                        for (const course::Vec3& h : k.hull) low = std::min(low, h.y);
                if (l.plane[0] * pos.x + l.plane[1] * (pos.y + low) + l.plane[2] * pos.z + l.plane[3] > 0.3f) l.plane = {0, 1, 0, -(pos.y + low)};
            }
            if (cone_shadows && size_t(p.kind) < gadget_shadow_nodes_.size()) {
                // Its shadow: the kind's second model thrown onto the road's plane along the light (0x3E4968), as strong as the
                // light there makes it (0x3983E0 -> 0x4A60E0).
                const float nl = l.plane[0] * shadow_l.x + l.plane[1] * shadow_l.y + l.plane[2] * shadow_l.z;
                if (nl < -0.05f) {
                    // p - L (n . p + d) / (n . L)
                    render::Mat4 flat;
                    const float Lv[3] = {shadow_l.x, shadow_l.y, shadow_l.z};
                    for (int i = 0; i < 3; ++i) {
                        for (int j = 0; j < 3; ++j) flat.at(i, j) = (i == j ? 1.0f : 0.0f) - Lv[i] * l.plane[size_t(j)] / nl;
                        flat.at(i, 3) = -Lv[i] * l.plane[3] / nl;
                    }
                    flat.at(1, 3) += 0.005f;
                    render::DrawItem sh{gadget_model_.get(), flat * at, 0};
                    sh.nodes = &gadget_shadow_nodes_[size_t(p.kind)];
                    sh.alpha = std::max(env_.shadow_factor(l.sun, l.sky), 0.0f);
                    items.push_back(sh);
                }
            }
            render::DrawItem it{gadget_model_.get(), at, 0};
            it.nodes = &gadget_nodes_[size_t(p.kind)];
            it.lights = lights;
            if (env_.car_light_mask)
                for (int k = 0; k < 3; ++k) it.light_scale[k] = env_.light_scale(l.sun, l.sky)[size_t(k)];
            items.push_back(it);
        }
    }
    if (fade)
        for (const gt3r::race::SceneryFade::Group& g : fade->faded()) {
            if (g.nodes.empty()) continue;
            render::DrawItem it{scenery_.get(), {}, 0};
            it.nodes = &g.nodes;
            it.fade = g.weight;
            it.fade_leaving = g.leaving;
            it.in_order = it.in_order_join = true;
            it.frame_alpha = true;
            it.lights = lights;
            it.sphere_map = true;
            it.guard_band = true;
            items.push_back(it);
        }
}

void CourseScene::add_reflection_sky_items(std::vector<render::DrawItem>& items, const render::Vec3& eye) const {
    if (!reflection_sky_) return;
    render::DrawItem it{reflection_sky_.get(), render::translate(eye), 0};
    it.background = true;
    items.push_back(it);
}

void CourseScene::add_after_items(std::vector<render::DrawItem>& items) const {
    if (!after_) return;
    render::DrawItem it{after_.get(), {}, 0};
    it.lights = env_.has_env ? &lights_ : nullptr;
    it.sphere_map = true;
    items.push_back(it);
}

bool CourseScene::add_env_items(std::vector<render::DrawItem>& items, const render::Vec3& eye, const render::Mat4& sky_rotation, gt3r::race::SceneryFade* fade,
                                float dt) const {
    if (!env_scenery_ && !env_sky_) return false;
    if (env_sky_) {
        render::DrawItem it{env_sky_.get(), render::translate(eye) * sky_rotation, 0};
        it.background = true;
        items.push_back(it);
    }
    if (env_scenery_) {
        render::DrawItem it{env_scenery_.get(), {}, 0};
        it.nodes = env_vis_.visible(eye.x, eye.y, eye.z);
        if (fade) fade->update(it.nodes, eye, dt), it.nodes = fade->solid();
        it.in_order = true;
        it.sphere_map = true;
        items.push_back(it);
        if (fade)
            for (const gt3r::race::SceneryFade::Group& g : fade->faded()) {
                if (g.nodes.empty()) continue;
                // Blended, not dithered as the view's own (DrawItem::fade): the dither's pixels are the 128-pixel picture's, dots
                // several pixels wide on the paint.
                render::DrawItem part{env_scenery_.get(), {}, 0};
                part.nodes = &g.nodes;
                part.alpha = g.weight;
                part.sphere_map = true;
                items.push_back(part);
            }
    }
    return true;
}

void CourseScene::add_env_highlights(std::vector<render::DrawItem>& items, const render::Vec3& eye, const CarLight& light) const {
    constexpr float kPlaceDist = 2.0f; // > 0.1 m env-cube near plane and nearer than overhead lamps
    for (int i = 0; i < light.highlight_count; ++i) {
        const CarLight::Highlight& h = light.highlights[size_t(i)];
        if (h.type < 0 || h.type >= 4 || h.alpha <= 0 || h.size <= 0) continue;
        const render::GpuModel* model = env_highlight_models_[size_t(h.type)].get();
        if (!model) continue;
        const float weight = std::clamp(env_.lamps[size_t(h.type)].disc_rgba[3] * h.alpha, 0.0f, 255.0f / 128.0f);
        if (weight <= 0) continue;
        const render::Vec3 delta = render::Vec3{h.pos.x, h.pos.y, h.pos.z} - eye;
        const float dist = render::length(delta);
        if (dist < 1e-3f) continue;
        const render::Vec3 dir = delta * (1.0f / dist);
        // 0x38F5D0 / 0x38F408 draws a disc of radius disc_size / dist in the sphere map (r = sin(theta / 2)).
        const float half_angle = std::min(2.0f * std::asin(std::min(h.size / dist, 0.85f)), 1.4f);
        const float rad = kPlaceDist * std::sin(half_angle);
        const render::Vec3 c = eye + dir * (kPlaceDist * std::cos(half_angle));
        const render::Vec3 ref = std::fabs(dir.y) < 0.9f ? render::Vec3{0, 1, 0} : render::Vec3{1, 0, 0};
        const render::Vec3 right = render::normalize(render::cross(ref, dir));
        const render::Vec3 up = render::cross(dir, right);
        render::Mat4 xform;
        for (int r = 0; r < 3; ++r) {
            xform.at(r, 0) = (&right.x)[r] * rad;
            xform.at(r, 1) = (&up.x)[r] * rad;
            xform.at(r, 2) = (&dir.x)[r] * rad;
            xform.at(r, 3) = (&c.x)[r];
        }
        render::DrawItem it{model, xform, 0};
        it.no_fog = true;
        it.alpha = std::min(weight, 1.0f);
        it.tint = weight > 1.0f ? weight : 1.0f;
        items.push_back(it);
    }
}

} // namespace gt4r::race
