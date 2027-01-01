#pragma once

// A course as the race view draws it: the sky, the backdrop, the scenery by the visibility list
// of the camera's place, the models drawn after the cars, and the scenery of the cars'
// reflection picture. docs/formats/course.md "The race view's frame".
//
// The model sets go through the shared engine's decoder (formats/model/mdls.h) and its renderer;
// the environment block is the shared engine's layout and is read by its own reader.

#include "formats/course/visibility.h"
#include "gt4r/formats/course/course_file.h"
#include "gt4r/formats/course/runway.h"
#include "gt4r/race/animated_models.h"
#include "gt4r/race/gadgets.h"
#include "race/clut_animations.h"
#include "race/occluder.h"
#include "race/road_shade.h"
#include "race/scenery_fade.h"
#include "race/sun_glare.h"
#include "render/gpu_model.h"
#include "render/screen_batch.h"
#include "render/view3d.h"

#include <array>
#include <future>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gt4r::race {

struct CarLight;
namespace render = gt3r::render;

// Per-node bounds and triangle count used to detect mutually exclusive LOD proxy meshes
// in slot 1 scenery when drawing unlimited distance (ignoring Vls0 culling).
struct ProxyNodeInfo {
    bool valid = false;
    float mn[3] = {1e9f, 1e9f, 1e9f}, mx[3] = {-1e9f, -1e9f, -1e9f};
    u32 tris = 0;
    u32 lists2 = 0, lists8 = 0;
};

struct CourseProxyFilter {
    std::vector<u16> kept_nodes;      // static invariant max-detail non-conflicting set (slot 2 nodes, proxies removed)
    std::vector<u8> suppressed_mask;  // 1 if static node was dropped (unused or low-detail proxy); animated nodes stay 0
    std::vector<std::vector<u16>> rivals; // per dropped node: the kept nodes overlapping it (left out where a list names it)
    size_t dropped_unused = 0;
    size_t dropped_proxies = 0;
    size_t conflict_pairs = 0;

    // Builds a static, invariant max-detail node set from per-node bounds (`info`), unique
    // slot 2 and slot 8 Vls0 lists, and all static scenery node IDs:
    //  1. Drops nodes never referenced by any slot 2 list (unused alternate-layout / dead meshes).
    //  2. Builds the conflict graph of pairs that never co-occur in slot 2 and overlap >= 50% of
    //     the smaller box's volume.
    //  3. Resolves every conflict statically once (preferring slot 8 nodes and higher total
    //     detail over low-detail proxy shells) so the drawn node set never swaps or pops in
    //     as the camera moves.
    static CourseProxyFilter build(std::vector<ProxyNodeInfo>& info, const std::vector<u16>& all_nodes,
                                   const std::vector<std::vector<u16>>& slot2_lists,
                                   const std::vector<std::vector<u16>>& slot8_lists);

    // Emits `active_list` whole and in its order (nothing the original draws from there goes
    // missing), followed by the nodes of `kept_nodes` that are not in it and do not stand in for
    // a node it names (`rivals`).
    void select(const std::vector<u16>& active_list, std::vector<u8>& scratch_state, std::vector<u16>& out) const;
};

// Conservative 128x72 software occlusion depth buffer (inv_w = 1/w, larger = nearer) used by
// Unlimited draw distance to skip distant non-Vls0 nodes completely hidden behind solid opaque
// foreground walls/hills without altering any visible pixel.
struct SoftwareOccluder {
    static constexpr int kW = 128;
    static constexpr int kH = 72;
    static constexpr int kTileW = 8;
    static constexpr int kTileH = 8;
    static constexpr int kTilesX = kW / kTileW; // 16
    static constexpr int kTilesY = kH / kTileH; // 9

    struct Tri {
        float v[3][3];
        bool double_sided = false;
    };

    void clear();
    void rasterize_triangle(const render::Mat4& view_proj, const Tri& tri);
    // Applies a 1-pixel 5-tap cross conservative min-erosion (keeping interior seams watertight while
    // eroding all exterior silhouettes inward by 1 full cell) and builds coarse tile minimums.
    void build_tiles();
    // True when the AABB (expanded by 0.15 m) is wholly off screen, or at or behind solid occluders
    // across every pixel it covers. Never culls boxes crossing or behind the near plane.
    bool aabb_occluded(const render::Mat4& view_proj, const float mn[3], const float mx[3]) const;

    std::array<float, kW * kH> raw_{};
    std::array<float, kW * kH> buf_{};
    std::array<float, kTilesX * kTilesY> tile_min_{};
};

// Direct sunlight for the extra road highlight in Full lighting.
gt3r::race::RoadSunMap road_sun_map(const course::Runway& road);

class CourseScene {
public:
    // Builds the models from a course file's bytes; `section` the race's road section (a license test's, a mission's: its own
    // cones and gates are placed too), -1 none. Throws FormatError.
    CourseScene(render::GpuContext& ctx, ByteSpan course_file, const std::string& name, int section = -1);
    ~CourseScene();

    // A race's view, its mirror; a split screen's half and its mirror (their own lists: slots 4 and 7); the race view with
    // the race object's list switch off (race +0xE334 = 0: a photo's exposure 0x334730 and the race's photo finder 0x3C5430;
    // RacePS2Base::vf110 0x3403B8 then draws by slot 8's lists, every model on a course without them: 0x397048).
    enum class View { Race, Mirror, Half, HalfMirror, Photo };
    // Appends the draw items for a camera at `eye`, in the game's order: sky, backdrop (the depth
    // is reset after it), then the scenery's models named by the view's list for `eye` (with
    // `fade`: those drawn whole and, dithered, those coming or going).
    void add_items(std::vector<render::DrawItem>& items, const render::Vec3& eye, View view = View::Race,
                   const gt3r::race::SceneryFade* fade = nullptr, const std::vector<u16>* nodes_override = nullptr,
                   float gadget_distance = 400.0f) const;
    // The driving line on the road, drawn after the scenery: off until asked for. Prologue's is the course's own (slot 27), in the
    // mirror too; a Gran Turismo 4 license test's is a model set of its own (`crs/bestline/`), in the race view alone.
    void set_driving_line(bool on) { line_shown_ = on; }
    bool has_driving_line() const { return line_ != nullptr; }
    void load_driving_line(render::GpuContext& ctx, ByteSpan set, const std::string& name);
    // The models drawn after the cars (slot 17), all of them.
    void add_after_items(std::vector<render::DrawItem>& items) const;
    // The cars' reflection picture: its sky (slot 23) turned by `sky_rotation`, then slot 5 by
    // slot 6's list for `eye`. `fade`: stepped towards that list by `dt` seconds, the models coming or going blended by their
    // weight (null: the list as it is). False when the course has neither.
    bool add_env_items(std::vector<render::DrawItem>& items, const render::Vec3& eye, const render::Mat4& sky_rotation,
                       gt3r::race::SceneryFade* fade = nullptr, float dt = 0) const;
    // The course lamps' highlights in the cars' reflection picture (0x38F5D0): up to six additive radial discs from `light`.
    void add_env_highlights(std::vector<render::DrawItem>& items, const render::Vec3& eye, const CarLight& light) const;

    // The course's animated models (flags, people who step back from the road): the start of a
    // race, a step of it, and once per drawn frame their shapes as they are now (with the colors below).
    void restart_animations();
    void animate(float seconds, std::span<const CarState> cars);
    void upload_animations(std::span<const CarState> cars);
    // The colors its texture sets animate (signs, lights, the start signal: docs/formats/course.md "Color animations"): a
    // run's start, `countdown` the seconds of its start's hold; a step of the race, the hold's too.
    void restart_colors(float countdown);
    void animate_colors(float seconds);
    // Where its animations and colors are, to be put back (ours: the free photo mode).
    struct AnimationState {
        AnimatedModels::Saved scenery, sky;
        std::vector<gt3r::ClutPlayer> colors;
    };
    AnimationState animation_state() const;
    void set_animation_state(const AnimationState& s);

    // The course as it was built, for another race on it: undoes what a race changes. The animations and colors go back to
    // their start (their pictures with the next upload_animations), no model is shaped, no cones are moved, no license
    // test's line is loaded.
    void begin_again();

    // The road reflection's sets (slots 9 and 13 with their lists 10 and 14) as a course file in
    // the shared engine's layout, for its own reflection pass; empty when the course has neither slot 9 nor slot 50
    // (race::road_reflection_course).
    ByteSpan reflection_course() const { return reflection_course_; }
    // False: the course has no slot 9, its reflection is the sky's (slot 50) and the cars'.
    bool reflection_scenery() const { return reflection_scenery_; }
    // The reflection buffer's sky (slot 50), round the camera.
    void add_reflection_sky_items(std::vector<render::DrawItem>& items, const render::Vec3& eye) const;
    // The reflection's strength on the road: the environment's color and gain (Env0 +0xC10..+0xC1C).
    float reflection_gain() const { return reflection_gain_; }

    // The scenery models the view draws from `eye` (null: all of them). Valid while the scene lives.
    const std::vector<u16>* visible_nodes(const render::Vec3& eye, View view = View::Race) const {
        return vis_[size_t(view)].visible(eye.x, eye.y, eye.z);
    }
    // The scenery nodes of the unlimited draw distance for a camera at `eye`: `base_view`'s list
    // whole, then every other node the proxy filter keeps that does not stand in for one the list
    // names (CourseProxyFilter::select). The pointer stays the same while the view's list does.
    const std::vector<u16>* unlimited_nodes(const render::Vec3& eye, View base_view = View::Race) const;
    // `nodes` less the nodes not in `base_view`'s list that lie outside the frustum of `view_proj`
    // or are conservatively hidden behind solid walls and hills near the camera (SoftwareOccluder).
    const std::vector<u16>* cull_unlimited(const std::vector<u16>* nodes, const render::Vec3& eye, View base_view,
                                           const render::Mat4& view_proj) const;
    // The environment block's values (fog, lights, sun, shadows), as the shared engine reads them.
    const gt3r::race::SunParams& env() const { return env_; }
    // The race view's far plane (m): Env0 +0x20, which the one-view draw puts on the screen every picture (0x33EB9C); every
    // course of the discs has one (test course_far_planes_disc). Without it the screen keeps the far plane it starts with,
    // 750 m (0x3FB430).
    float far_clip() const { return env_.has_env && env_.far_clip > 0 ? env_.far_clip : kScreenFar; }
    static constexpr float kScreenFar = 750;
    // The picture's scale (Env0 +0x38). The models' stored colors carry race::stored_color_scale of it.
    float color_scale() const { return color_scale_; }
    // The weight of the frame's second multiply, on the sky, the backdrop, the scenery and the road's reflection (Env0 +0x3C,
    // course::scenery_multiply_fix): 127 on the disc's courses.
    int scenery_fix() const { return scenery_fix_; }
    // The division of the course's smaller picture of the tire smoke (course::smoke_picture_division, Env0 +0x914 / +0x91C): 2 on
    // `ss_gion` and `tsukuba_wet`, 1 elsewhere. Over 1, [video] smoke_picture smaller draws the smoke at a quarter of the view's size.
    int smoke_division() const { return smoke_division_; }
    const course::Runway& road() const { return road_; }
    void apply_road_sun(render::CinemaOptions& cinema);
    // The cones and boards where the road file puts them (still: ❓ the program knocks them about).
    const Gadgets& gadgets() const { return gadgets_; }
    // The cones and boards where the cars have left them (null: at their places); kept by the caller.
    void set_gadget_bodies(const class GadgetBodies* bodies) { gadget_bodies_ = bodies; }
    // Opaque scenery and backdrop triangles, for sight tests (the sun's glare, the lamp glows).
    const gt3r::race::Occluder& occluder() const {
        if (occluder_job_.valid()) occluder_job_.wait();
        return occluder_;
    }
    // The sections other parts of the race view read (views of the scene's own copy of the file, kept while it is; empty: none).
    ByteSpan section(int slot) const;
    // Mean colors of the sky's upper half and of the scenery: what a car's paint reflects where no
    // reflection picture is drawn.
    const float* sky_color() const { return sky_rgb_; }
    const float* horizon_color() const { return horizon_; }
    const float* ground_color() const { return ground_; }
    struct Stats {
        size_t models = 0, triangles = 0, textures = 0;
    };
    const Stats& stats() const { return stats_; }

private:
    // A set's animated models: a model holding their pictures, and their shapes of the frame.
    struct AnimatedSet {
        AnimatedModels models;
        std::unique_ptr<render::GpuModel> textures, gpu;
        // The frame's shapes are made only for the models a view draws (a course's crowd is hundreds of people, few of them
        // in a view's list): by model number, the ones in gpu; `all`: every one of them is.
        std::vector<u8> is_animated; // 1 at model numbers animated by `models`
        std::vector<u8> made;        // currently resident in `gpu`
        std::vector<u8> frame_used;  // requested during the current frame (for periodic pruning)
        bool all = false;
        bool pose_dirty = true;
        int prune_counter = 0;
        std::vector<gt3r::scene::Vertex> verts; // (flat staging for GPU animated updates)
        std::vector<u32> indices;
        std::vector<render::GpuModel::MeshInfo> mesh_infos;
        AnimatedModels::FastCache fast_cache;
    };
    // The scenery's animated models in `nodes` (null: all of them) shaped and in animated_.gpu, with those made before this frame.
    void make_animated(const std::vector<u16>* nodes) const;
    // `cluts`: the set's color animations are played (clut_animations_). `adjust`: run on the built model before it is uploaded.
    std::unique_ptr<render::GpuModel> build(render::GpuContext& ctx, int slot, const std::string& label, bool keep, bool sheen,
                                            gt3r::scene::Model* out = nullptr, AnimatedSet* animated = nullptr, bool cluts = false,
                                            void (*adjust)(gt3r::scene::Model&, const std::string&) = nullptr);
    std::unique_ptr<render::GpuModel> build_set(render::GpuContext& ctx, ByteSpan set, const std::string& label, bool keep, bool sheen,
                                                gt3r::scene::Model* out = nullptr, AnimatedSet* animated = nullptr, bool cluts = false,
                                                void (*adjust)(gt3r::scene::Model&, const std::string&) = nullptr);

    Bytes data_;
    course::CourseFile file_;
    course::Runway road_;
    render::GpuContext& gpu_;
    render::SpriteTexture road_sun_;
    bool road_sun_tried_ = false;
    float road_sun_x_ = 0, road_sun_z_ = 0, road_sun_scale_ = 1;
    gt3r::race::SunParams env_;
    float color_scale_ = 1;
    int scenery_fix_ = 128;
    int smoke_division_ = 1;
    mutable AnimatedSet animated_; // the scenery's (its shapes made as views ask for them: make_animated)
    AnimatedSet animated_sky_;     // the sky's (aeroplanes and their trails)
    gt3r::race::ClutAnimations clut_animations_; // the scenery's, the backdrop's, the sky's and the reflection picture's
    Bytes reflection_course_;
    bool reflection_scenery_ = true;
    float reflection_gain_ = 1;
    std::unique_ptr<render::GpuModel> reflection_sky_;
    std::unique_ptr<render::GpuModel> scenery_, line_, after_, backdrop_, sky_, mirror_sky_, env_scenery_, env_sky_;
    std::array<std::unique_ptr<render::GpuModel>, 4> env_highlight_models_;
    bool line_shown_ = false, line_in_mirror_ = false;
    Gadgets gadgets_;
    const class GadgetBodies* gadget_bodies_ = nullptr;
    std::unique_ptr<render::GpuModel> gadget_model_;
    std::vector<std::vector<u16>> gadget_nodes_, gadget_shadow_nodes_; // per kind: its shape's model, its shadow's
    struct GadgetLight {
        bool known = false;
        course::Vec3 at;
        float sun = 1, sky = 1;
        std::array<float, 4> plane{0, 1, 0, 0};
    };
    mutable std::vector<GadgetLight> gadget_light_;
    std::array<gt3r::course::Visibility, 5> vis_; // slot 1's lists per View
    gt3r::course::Visibility env_vis_;            // slot 5's
    std::vector<u16> all_scenery_nodes_;
    mutable bool proxy_table_built_ = false;
    mutable std::vector<ProxyNodeInfo> proxy_info_;
    mutable CourseProxyFilter proxy_filter_;
    mutable std::vector<u8> seen_nodes_;
    mutable std::unordered_map<const std::vector<u16>*, std::vector<u16>> unlimited_lists_;
    mutable std::vector<u16> culled_nodes_;
    mutable std::vector<u8> culled_extra_;
    mutable std::vector<SoftwareOccluder::Tri> occ_tris_;
    mutable std::vector<u32> occ_node_start_;
    mutable SoftwareOccluder occ_;
    void build_proxy_table() const;
    gt3r::race::Occluder occluder_;
    std::future<void> occluder_job_; // builds its tree; occluder() waits for it (after occluder_: it ends first)
    render::ItemLights lights_;
    Stats stats_;
    float horizon_[3] = {0.62f, 0.70f, 0.80f}, sky_rgb_[3] = {0.35f, 0.55f, 0.85f}, ground_[3] = {0.18f, 0.17f, 0.16f};
};

} // namespace gt4r::race
