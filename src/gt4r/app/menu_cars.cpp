#include "gt4r/app/menu_cars.h"

#include "base/log.h"
#include "gt4r/app/app.h"
#include "gt4r/app/menu_image_key.h"
#include "gt4r/app/menu_movies.h"
#include "gt4r/app/menu_face3d.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/menu/runtime.h"
#include "gt4r/menu/stage_env.h"
#include "gt4r/menu/stage_motion.h"
#include "gt4r/formats/db/car_parts.h"
#include "gt4r/formats/db/specdb.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/race/light_model.h"
#include "gt4r/sim/equipment.h"
#include "gt4r/sim/program.h"
#include "gt4r/sim/showroom.h"
#include "platform/render_scale.h"
#include "render/gpu_context.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <future>

namespace gt4r {

namespace render = gt3r::render;
using render::Mat4;
using render::Vec3;

namespace {

using menu_face3d::kDeg;
constexpr int kEnvSize = 128; // the stage's reflection picture (the program's is 256 x 256)

course::Vec3 cv(const Vec3& v) { return {v.x, v.y, v.z}; }
Vec3 apply(const Mat4& m, const Vec3& v, float w) {
    return {m.at(0, 0) * v.x + m.at(0, 1) * v.y + m.at(0, 2) * v.z + m.at(0, 3) * w, m.at(1, 0) * v.x + m.at(1, 1) * v.y + m.at(1, 2) * v.z + m.at(1, 3) * w,
            m.at(2, 0) * v.x + m.at(2, 1) * v.y + m.at(2, 2) * v.z + m.at(2, 3) * w};
}

// The car standing in the model's frame `model`: its axes and its wheels at rest, so that the
// body is drawn with its origin (the middle of the wheelbase on its underside) at the frame's.
// `hang`: how far each axle's wheels hang below the body (the jack's lift).
// The stage's thrown shadow: how much lower each point of a throw lies per meter it stands above the floor, so that the depth
// test keeps one surface over each point (Shadow::height_drop). The tallest body (about 1.5 m) spreads 0.22 mm, a tire 0.1 mm:
// within the 0.25 mm between a layer's body and its tires and the 0.5 mm between layers.
constexpr float kStageShadowDrop = 1.5e-4f;

race::CarState rest_state(const Mat4& model, const race::CarSpec& spec, const std::array<float, 2>& hang = {0, 0}) {
    race::CarState s;
    s.position = cv(apply(model, {0, 0, 0}, 1));
    s.right = cv(render::normalize(apply(model, {1, 0, 0}, 0)));
    s.up = cv(render::normalize(apply(model, {0, 1, 0}, 0)));
    s.forward = cv(render::normalize(apply(model, {0, 0, -1}, 0))); // the front is at -z
    for (int w = 0; w < 4; ++w) {
        const int axle = w / 2;
        const float x = (w & 1) ? spec.half_track[axle] : -spec.half_track[axle];
        const float z = axle == 0 ? -spec.wheelbase / 2 : spec.wheelbase / 2;
        s.wheels[w].center = cv(apply(model, {x, spec.tire_radius[axle] - spec.ride_height[axle] - hang[size_t(axle)], z}, 1));
    }
    return s;
}

// Gran Turismo 3's camera for the prize cars' roulette: the eye and look-at springs, 40 degrees across the page. From further
// back and lower on the page than there: this page has its "Congratulations" over the cars, and the whole carousel stands
// clear of it.
constexpr float kRouletteAngle = 30.53f; // across the page's height
constexpr float kRouletteBack = 1.4f, kRouletteLower = 60;
std::pair<Vec3, Vec3> roulette_camera(const gt3r::game::CarGetRoulette& w) {
    const Vec3 look{w.look[0].x.host(), w.look[1].x.host(), w.look[2].x.host()}, eye{w.eye[0].x.host(), w.eye[1].x.host(), w.eye[2].x.host()};
    return {look + (eye - look) * kRouletteBack, look};
}

} // namespace

MenuCars::MenuCars(App& app) : app_(app), mods_seen_(app.mods_generation()) {
    if (app.gpu()) view_ = std::make_unique<render::View3D>(*app.gpu());
    // The car list and the database tables a car's model needs, read while the menus load: on
    // the first car page they would hold up its first picture (about 16 ms).
    if (db::SpecDb* db = app_.db(); db && view_) {
        const auto cars = db->cars();
        for (const db::CarEntry& e : cars) models_[e.label] = e.model;
        if (!cars.empty()) {
            const std::string& code = cars.front().label;
            (void)race::read_car_spec(*db, code), (void)race::car_paints(*db, code), (void)race::mod_car_body(*db, code, true, 0, 0);
        }
    }
}

MenuCars::~MenuCars() {
    cars_.clear();
    view_.reset();
    mirror_view_.reset();
    stage_view_.reset();
    shadow_view_.reset();
    shadow_quad_.reset();
    release_target(mirror_target_);
    if (behind_) SDL_DestroyTexture(behind_);
    release_target(stage_target_);
    for (Target& t : focus_targets_) release_target(t);
    release_target(shadow_target_);
    if (app_.gpu())
    {
        for (auto& [k, t] : env_)
            if (t) app_.gpu()->release_texture(t);
        if (env_picture_) app_.gpu()->release_texture(env_picture_);
    }
}

bool MenuCars::ensure_target(Target& t, int w, int h, bool wrap) {
    if (!app_.gpu() || w <= 0 || h <= 0) return false;
    if (t.gpu && t.w == w && t.h == h && (!wrap || t.texture)) return true;
    release_target(t);
    SDL_GPUTextureCreateInfo ti{};
    ti.type = SDL_GPU_TEXTURETYPE_2D;
    ti.format = render::GpuContext::kColorFormat;
    ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
    ti.width = u32(w), ti.height = u32(h);
    ti.layer_count_or_depth = 1;
    ti.num_levels = 1;
    ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
    t.gpu = SDL_CreateGPUTexture(app_.gpu()->device(), &ti);
    if (t.gpu && wrap) t.texture = render::wrap_texture(app_.renderer(), t.gpu, w, h);
    if (!t.gpu || (wrap && !t.texture)) {
        release_target(t);
        return false;
    }
    t.w = w, t.h = h;
    return true;
}

void MenuCars::release_target(Target& t) {
    if (t.texture) SDL_DestroyTexture(t.texture), t.texture = nullptr;
    if (t.gpu && app_.gpu()) SDL_ReleaseGPUTexture(app_.gpu()->device(), t.gpu), t.gpu = nullptr;
    t.w = t.h = 0;
}

void MenuCars::release_pictures() {
    faces_.clear();
    spare_views_.clear();
    for (auto& v : roulette_views_) v.reset();
    ++shown_, keep_cars(); // (no face drawn now: only the last few cars stay while another screen is up)
    for (render::View3D* v : {view_.get(), mirror_view_.get(), stage_view_.get(), shadow_view_.get()})
        if (v) v->release_picture_targets();
    if (behind_) SDL_DestroyTexture(behind_), behind_ = nullptr;
    release_target(mirror_target_);
    release_target(stage_target_);
    for (Target& t : focus_targets_) release_target(t);
    release_target(shadow_target_);
    fading_ = fading_now_ = false;
    waiting_ = waiting_now_ = any_face_ = loading_now_ = false;
}

void MenuCars::begin_frame(u64 frame, u64 motion_frame) {
    if (mods_seen_ != app_.mods_generation()) {
        // The same car and paint can have new tire pictures after a rescan.
        mods_seen_ = app_.mods_generation();
        cars_.clear();
        models_.clear();
    }
    frame_ = frame, motion_frame_ = motion_frame, ++shown_;
    fading_now_ = false;
    for (auto& [w, f] : faces_) f.seen = false;
}

void MenuCars::end_frame() {
    fading_ = fading_now_;
    waiting_ = waiting_now_, waiting_now_ = false;
    for (auto it = faces_.begin(); it != faces_.end();)
        if (!it->second.seen || it->second.widget.expired()) {
            if (it->second.view && spare_views_.size() < 2) spare_views_.push_back(std::move(it->second.view));
            it = faces_.erase(it);
        } else
            ++it;
    any_face_ = waiting_ || loading_now_ || !faces_.empty();
    loading_now_ = false;
    if (!any_face_) spare_views_.clear();
    if (roulette_drawn_ != shown_)
        for (auto& v : roulette_views_) v.reset();
    if (!fading_ && !any_face_ && behind_) SDL_DestroyTexture(behind_), behind_ = nullptr;
    keep_cars();
}

MenuCars::Car* MenuCars::car(const std::string& code, int color, const std::string& wing, const std::string& fitted_wheel) {
    const race::AxleWheels wheels = app_.db() ? race::mod_car_wheels(*app_.db(), code, fitted_wheel) : race::AxleWheels{fitted_wheel, fitted_wheel};
    const std::string& wheel = wheels.front;
    const bool per_pixel = app_.per_pixel_reflections(); // (a changed setting builds the car again)
    const std::string key = code + "#" + std::to_string(color) + "#" + wing + "#" + wheel + (wheels.own_rear() ? "/rear:" + wheels.rear : std::string()) +
                            (per_pixel ? "#p" : "");
    std::unique_ptr<Car>& c = cars_[key];
    if (c) {
        c->used = shown_;
        if (c->failed) return nullptr;
        if (c->loading.valid()) {
            // Built on a worker; sent to the GPU here, on the thread that draws, a few models a
            // picture (about 3 ms of each).
            if (c->loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return nullptr;
            try {
                c->building = c->loading.get();
            } catch (const std::exception& e) {
                LOG_WARN("Menu car %s: %s", code.c_str(), e.what());
                c->failed = true;
                return nullptr;
            }
        }
        if (c->building) {
            const Uint64 t0 = SDL_GetTicksNS();
            bool more = true;
            // A piece a picture, more while they have taken under 2 ms: a piece is a texture's creation (on Vulkan a submit
            // each, a few of them some ms on a phone), so a car comes in over some tens of pictures.
            do more = c->building->upload_one();
            while (more && SDL_GetTicksNS() - t0 < 2000000);
            c->building->flush_upload();
            if (more) return nullptr;
            c->visual = std::move(c->building);
            LOG_INFO("Menu car %s ready %.1f ms after it was asked for", code.c_str(), double(SDL_GetTicksNS() - c->asked) / 1e6);
        }
        return c->visual ? c.get() : nullptr;
    }
    c = std::make_unique<Car>();
    c->asked = SDL_GetTicksNS(), c->used = shown_;
    c->waiting = true, c->code = code, c->color = color, c->wing = wing, c->wheel = wheel, c->wheels = wheels, c->per_pixel = per_pixel;
    return nullptr;
}

void MenuCars::start(Car& c) {
    c.waiting = false;
    const Uint64 t0 = SDL_GetTicksNS();
    const std::string& code = c.code;
    const std::string& wing = c.wing;
    const std::string& wheel = c.wheel;
    db::SpecDb* db = app_.db();
    if (!db || !app_.gpu()) {
        c.failed = true;
        return;
    }
    if (models_.empty())
        for (const db::CarEntry& e : db->cars()) models_[e.label] = e.model;
    const auto model = models_.find(code);
    try {
        // The database here (its tables are read when first asked for, by this thread); the files are read and the models
        // built on a worker, so that the menus go on moving while a car loads (a car's showroom model is some hundred KB:
        // its read held the frame, flipping through the arcade's cars or the license tests).
        if (model == models_.end()) throw FormatError("no such car in the database");
        const std::string path = "car/menu/" + model->second;
        c.spec = race::read_car_spec(*db, code);
        race::CarVisual::Options o;
        o.reflection_by_draw = true;
        o.frame_alpha = c.per_pixel;
        const race::CarPaint cp = race::car_paint(*db, code, u32(std::max(c.color, 0)));
        o.paint = cp.paint, o.livery = cp.livery, o.computed = cp.computed;
        // (a mod car's body, mod_car_body.h: for a GT4 car file, which the worker tells)
        std::optional<race::ModCarBody> b = race::mod_car_body(*db, code, true, 0, cp.index);
        race::colour_mod_body(b, cp);
        if (b) o.mod_body = std::make_shared<const race::ModCarBody>(std::move(*b));
        render::GpuContext* gpu = app_.gpu();
        c.loading = std::async(std::launch::async, [gpu, vfs = app_.vfs(), path, spec = c.spec, o, code, wing, wheel, rear = c.wheels]() mutable {
            std::optional<Bytes> file = vfs->read(path);
            if (!file || !(car::CarFile::is_car(*file) || race::CarVisual::is_gt3_car(*file))) throw FormatError("no showroom model " + path); // (Prologue's: Gran Turismo 3's car files)
            const bool gt4_car = car::CarFile::is_car(*file);
            if (!gt4_car) o.mod_body.reset();
            std::optional<Bytes> pat = vfs->read(path + ".pat");
            // A fitted wing: its showroom model set (wing/menu/<label>).
            std::optional<Bytes> wing_file = wing.empty() || !gt4_car ? std::nullopt : vfs->read("wing/menu/" + wing);
            if (!wing.empty() && !wing_file) LOG_WARN("Menu car %s: no wing model wing/menu/%s", code.c_str(), wing.c_str());
            // A fitted wheel: its showroom model set (wheel/menu/<label>).
            std::optional<Bytes> wheel_file = wheel.empty() || !gt4_car ? std::nullopt : vfs->read("wheel/menu/" + wheel);
            if (!wheel.empty() && !wheel_file) LOG_WARN("Menu car %s: no wheel model wheel/menu/%s", code.c_str(), wheel.c_str());
            if (wing_file) o.wing = *wing_file; // (views of the files, which last until the model is made)
            if (wheel_file) o.wheel = *wheel_file;
            // A mod car's own rear rim (its showroom model set; none read: the body car's at the rear).
            std::optional<Bytes> rear_file;
            if (rear.own_rear() && gt4_car) {
                o.own_rear_wheel = true;
                if (!rear.rear.empty()) rear_file = vfs->read("wheel/menu/" + rear.rear);
                if (!rear.rear.empty() && !rear_file) LOG_WARN("Menu car %s: no wheel model wheel/menu/%s", code.c_str(), rear.rear.c_str());
                if (rear_file) o.wheel_rear = *rear_file;
            }
            return race::CarVisual::make_unuploaded(*gpu, *file, pat ? ByteSpan(*pat) : ByteSpan{}, spec, o, code);
        });
        LOG_INFO("Menu car %s%s%s%s%s asked for (%.1f ms on the drawing thread, %.1f ms after it was first asked for)", code.c_str(), wing.empty() ? "" : ", wing ",
                 wing.c_str(), wheel.empty() ? "" : ", wheel ", wheel.c_str(), double(SDL_GetTicksNS() - t0) / 1e6, double(t0 - c.asked) / 1e6);
    } catch (const std::exception& e) {
        LOG_WARN("Menu car %s: %s", code.c_str(), e.what());
        c.failed = true;
    }
}

void MenuCars::keep_cars() {
    // Beyond the cars the faces draw, the last few asked for stay built (a page shown again shows its car at once); a
    // showroom model and its pictures are some megabytes, so the rest are let go. At most two are built at a time.
    constexpr size_t kKept = 4, kWorkers = 2;
    std::vector<std::map<std::string, std::unique_ptr<Car>>::iterator> spare;
    size_t working = 0;
    for (auto it = cars_.begin(); it != cars_.end();) {
        Car* c = it->second.get();
        const bool busy = c && c->loading.valid() && c->loading.wait_for(std::chrono::seconds(0)) != std::future_status::ready;
        working += busy;
        bool drawn = false;
        for (const auto& [w, f] : faces_) drawn = drawn || f.car == it->first;
        if (!c || (c->waiting && c->used != shown_)) {
            it = cars_.erase(it); // (never started: no longer wanted)
            continue;
        }
        if (!drawn && c->used != shown_ && !busy && !c->failed && !c->waiting) spare.push_back(it); // (a failed car stays: not tried again)
        ++it;
    }
    if (spare.size() > kKept) {
        std::sort(spare.begin(), spare.end(), [](const auto& a, const auto& b) { return a->second->used > b->second->used; });
        for (size_t i = kKept; i < spare.size(); ++i) cars_.erase(spare[i]);
    }
    std::vector<Car*> waiting;
    for (auto& [k, c] : cars_)
        if (c->waiting) waiting.push_back(c.get());
    std::sort(waiting.begin(), waiting.end(), [](const Car* a, const Car* b) { return a->asked > b->asked; });
    for (Car* c : waiting)
        if (working < kWorkers) start(*c), working += c->loading.valid();
}

SDL_GPUTexture* MenuCars::env_texture(menu::Project* project, const std::string& page, const std::string& path) {
    const gt3r::Tex1::Image* img = project && !path.empty() ? project->image(page, path, true) : nullptr;
    if (!img || !img->width || !img->height || !app_.gpu()) return nullptr;
    SDL_GPUTexture*& t = env_[image_key(*img)];
    if (!t) {
        render::Uploader up(app_.gpu()->device());
        t = up.texture_rgba(img->width, img->height, reinterpret_cast<const u32*>(img->rgba.data()), false);
        up.submit();
    }
    return t;
}

void MenuCars::load_stage() {
    if (stage_tried_) return;
    stage_tried_ = true;
    try {
        if (const std::optional<Bytes> f = app_.vfs()->read("menu/select/bg.mdl")) {
            // Its models are the backdrops the light motion cross-fades.
            const u32 count = f->size() > 0x18 ? rd16(*f, 0x16) : 0;
            for (u32 i = 0; i < count && i < 8; ++i) {
                mdls::Options mo;
                mo.model = int(i);
                gt3r::scene::Model bg = mdls::build_model(*f, mo, "bg" + std::to_string(i));
                // (Its program writes no depth: the backdrops share their places.)
                for (gt3r::scene::Mesh& mesh : bg.meshes)
                    for (gt3r::scene::Primitive& p : mesh.primitives) p.flags |= gt3r::scene::kNoDepthWrite;
                stage_.push_back(std::make_unique<render::GpuModel>(*app_.gpu(), bg));
            }
        }
        if (const std::optional<Bytes> f = app_.vfs()->read("menu/select/tire.mdl")) {
            // A cylinder of radius 1 and length 1 about x, drawn black with the thrown shadows only: blended over what the
            // depth-only copy left on top (the stage's shadow below).
            gt3r::scene::Model tire = mdls::build_model(*f, mdls::Options{}, "tire");
            for (gt3r::scene::Mesh& mesh : tire.meshes) {
                for (gt3r::scene::Vertex& v : mesh.vertices) v.color = 0xFF000000u;
                for (gt3r::scene::Primitive& p : mesh.primitives)
                    p.texture = -1, p.flags = gt3r::scene::kUnlit | gt3r::scene::kDoubleSided | gt3r::scene::kAlphaBlend | gt3r::scene::kNoDepthWrite;
            }
            stage_tire_ = std::make_unique<render::GpuModel>(*app_.gpu(), tire);
            for (gt3r::scene::Mesh& mesh : tire.meshes)
                for (gt3r::scene::Primitive& p : mesh.primitives) p.flags = gt3r::scene::kDepthOnly | gt3r::scene::kDoubleSided;
            stage_tire_depth_ = std::make_unique<render::GpuModel>(*app_.gpu(), tire);
        }
        if (const std::optional<Bytes> f = app_.vfs()->read("menu/select/camera.mot"))
            camera_motion_ = std::make_unique<menu::StageMotion>(menu::StageMotion::parse(*f));
        if (const std::optional<Bytes> f = app_.vfs()->read("menu/select/light.mot"))
            light_motion_ = std::make_unique<menu::StageMotion>(menu::StageMotion::parse(*f));
        Mat4 view, proj;
        Vec3 eye;
        if (const std::optional<Bytes> f = app_.vfs()->read("menu/select/env.mdl"); f && stage_camera({}, view, proj, eye)) {
            std::array<std::array<float, 3>, 3> rows;
            for (int r = 0; r < 3; ++r)
                for (int c = 0; c < 3; ++c) rows[size_t(r)][size_t(c)] = view.at(r, c);
            // (From 0.8 m above the car's place: the stage's middle, where the pages that keep this stage put it.)
            env_loading_ = std::async(std::launch::async, [file = *f, rows] {
                std::vector<SphereMap> maps;
                const u32 count = file.size() > 0x18 ? rd16(file, 0x16) : 0;
                for (u32 i = 0; i < count && i < 8; ++i) {
                    mdls::Options mo;
                    mo.model = int(i);
                    maps.push_back(menu::sphere_map(mdls::build_model(file, mo, "env" + std::to_string(i)), {0, 0.8f, 0}, rows, kEnvSize));
                }
                return maps;
            });
        }
    } catch (const std::exception& e) {
        LOG_WARN("Car stage: %s", e.what());
    }
}

SDL_GPUTexture* MenuCars::stage_environment() {
    if (env_loading_.valid() && env_loading_.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            env_maps_ = env_loading_.get();
        } catch (const std::exception& e) {
            LOG_WARN("Car stage's reflection: %s", e.what());
        }
    }
    if (env_maps_.empty() || !light_motion_) return nullptr;
    if (env_picture_ && frame_ - env_made_ < 4 && frame_ >= env_made_) return env_picture_;
    std::vector<float> w;
    w.reserve(env_maps_.size());
    for (size_t i = 0; i < env_maps_.size(); ++i)
        w.push_back(std::clamp(light_motion_->named_at("Alpha" + std::to_string(i), stage_time_, i == 0 ? 1.0f : 0.0f), 0.0f, 1.0f));
    if (env_picture_ && env_weights_.size() == w.size()) {
        bool same = true;
        for (size_t i = 0; i < w.size() && same; ++i) same = std::fabs(w[i] - env_weights_[i]) < 0.5f / 255.0f;
        if (same) {
            env_made_ = frame_;
            return env_picture_;
        }
    }
    env_made_ = frame_;
    env_weights_ = w;
    std::vector<std::pair<size_t, float>> active;
    for (size_t i = 0; i < w.size(); ++i)
        if (w[i] > 1e-4f) active.push_back({i, w[i]});
    env_pixels_.resize(size_t(kEnvSize) * kEnvSize);
    for (size_t k = 0; k < env_pixels_.size(); ++k) {
        float r = 0, g = 0, b = 0;
        for (const auto& [i, wi] : active) {
            const auto& px = env_maps_[i][k];
            r += wi * px[0], g += wi * px[1], b += wi * px[2];
        }
        env_pixels_[k] = 0xFF000000u | u32(std::clamp(r, 0.0f, 255.0f)) | (u32(std::clamp(g, 0.0f, 255.0f)) << 8) |
                         (u32(std::clamp(b, 0.0f, 255.0f)) << 16);
    }
    render::Uploader up(app_.gpu()->device());
    if (!env_picture_) env_picture_ = up.texture_rgba(kEnvSize, kEnvSize, env_pixels_.data(), false);
    else up.update_rgba(env_picture_, kEnvSize, kEnvSize, env_pixels_.data(), false, true);
    up.submit();
    return env_picture_;
}

const menu::StageMotion* MenuCars::option_motion(menu::Project* project, const std::string& page, const std::string& path) {
    auto [it, fresh] = option_motions_.try_emplace(page + ":" + path);
    if (fresh && project) try {
            if (const std::optional<Bytes> f = project->entry(page, path); f && menu::StageMotion::is_motion(*f))
                it->second = std::make_unique<menu::StageMotion>(menu::StageMotion::parse(*f));
        } catch (const std::exception& e) {
            LOG_WARN("Car face motion %s: %s", path.c_str(), e.what());
        }
    return it->second && it->second->camera ? it->second.get() : nullptr;
}

// A skinned set's reflection passes (shapes of kind 2, ALPHA 0x58: Cd + Cs x Ad) add the set's own
// sphere-map picture weighted by the frame alpha its clothes' texture wrote there (pitmanFix.mdl's
// draw program: alpha test off, the base shape opaque). The weight is put into the pass's vertex
// colours: the texture's alpha where the base shape has the same vertex.
void weigh_reflections(gt3r::scene::Model& m) {
    struct Place {
        u32 w[3];
        bool operator<(const Place& o) const { return std::memcmp(w, o.w, sizeof w) < 0; }
    };
    for (gt3r::scene::Mesh& mesh : m.meshes) {
        std::map<Place, float> written;
        auto place = [](const gt3r::scene::Vertex& v) {
            Place p;
            std::memcpy(p.w, v.pos, sizeof p.w);
            return p;
        };
        for (const gt3r::scene::Primitive& p : mesh.primitives) {
            if ((p.flags & (gt3r::scene::kEnvironmentMap | gt3r::scene::kAlphaBlend)) || p.texture < 0) continue;
            const gt3r::scene::Texture& t = m.textures[size_t(p.texture)];
            if (!t.width || !t.height) continue;
            for (u32 i = p.first_index; i < p.first_index + p.index_count; ++i) {
                const gt3r::scene::Vertex& v = mesh.vertices[mesh.indices[i]];
                const int x = int(std::floor((v.uv[0] - std::floor(v.uv[0])) * float(t.width))), y = int(std::floor((v.uv[1] - std::floor(v.uv[1])) * float(t.height)));
                const u32 c = t.rgba[size_t(std::clamp(y, 0, int(t.height) - 1)) * t.width + size_t(std::clamp(x, 0, int(t.width) - 1))];
                written[place(v)] = float(c >> 24) / 255.0f;
            }
        }
        std::vector<bool> done(mesh.vertices.size(), false);
        for (const gt3r::scene::Primitive& p : mesh.primitives) {
            if (!(p.flags & gt3r::scene::kEnvironmentMap)) continue;
            for (u32 i = p.first_index; i < p.first_index + p.index_count; ++i) {
                const u32 k = mesh.indices[i];
                if (done[k]) continue;
                done[k] = true;
                gt3r::scene::Vertex& v = mesh.vertices[k];
                const auto it = written.find(place(v));
                const float w = it == written.end() ? 0.0f : it->second;
                u32 c = v.color & 0xFF000000u;
                for (int b = 0; b < 3; ++b) c |= u32(float((v.color >> (8 * b)) & 0xFF) * w + 0.5f) << (8 * b);
                v.color = c;
            }
        }
    }
}

const MenuCars::ModelSet* MenuCars::model_set(menu::Project* project, const std::string& page, const std::string& path) {
    auto [it, fresh] = model_sets_.try_emplace(page + ":" + path);
    if (fresh) {
        it->second = std::make_unique<ModelSet>();
        if (project && app_.gpu()) try {
                if (const std::optional<Bytes> f = project->entry(page, path); f && mdls::is_mdls(*f)) {
                    ModelSet& set = *it->second;
                    set.bones = mdls::read_bones(*f);
                    set.symbols = mdls::read_symbols(*f);
                    const mdls::SkinTable skin = set.bones.empty() ? mdls::SkinTable{} : mdls::SkinTable::of(*f);
                    if (!skin.empty())
                        for (const mdls::Symbol& sym : set.symbols)
                            if (sym.name == "SKINNING") set.skinned_model = int(sym.value);
                    const u32 count = rd16(*f, 0x16);
                    for (u32 i = 0; i < count && i < 16; ++i) {
                        gt3r::gtm1::Options mo;
                        mo.node = int(i);
                        mo.static_env_maps = !set.bones.empty(); // (the mechanic's own reflection picture)
                        gt3r::scene::Model m = mdls::build_model(*f, mo, mdls::Scene{}, path + "#" + std::to_string(i));
                        if (!set.bones.empty()) weigh_reflections(m);
                        else mdls::soft_draws_write_no_depth(m);
                        // The page sees the face's picture through its alpha: an opaque
                        // primitive's texels are opaque there (the clothes' texture alpha weighs
                        // the reflection passes in the frame, not what shows).
                        if (!set.bones.empty()) {
                            std::vector<bool> opaque(m.textures.size(), false), blended(m.textures.size(), false);
                            for (const gt3r::scene::Mesh& mesh : m.meshes)
                                for (const gt3r::scene::Primitive& p : mesh.primitives)
                                    if (p.texture >= 0 && size_t(p.texture) < m.textures.size() && p.index_count)
                                        ((p.flags & (gt3r::scene::kAlphaBlend | gt3r::scene::kAlphaTest | gt3r::scene::kAdditive)) ? blended : opaque)[size_t(p.texture)] = true;
                            for (size_t t = 0; t < m.textures.size(); ++t)
                                if (opaque[t] && !blended[t])
                                    for (u32& c : m.textures[t].rgba) c |= 0xFF000000u;
                        }
                        set.models.push_back(std::make_unique<render::GpuModel>(*app_.gpu(), m));
                        if (int(i) == set.skinned_model) set.skin = race::FigureSkin(m.meshes, skin);
                    }
                }
            } catch (const std::exception& e) {
                LOG_WARN("Car face models %s: %s", path.c_str(), e.what());
            }
    }
    return it->second.get();
}

const menu::SkeletonMotion* MenuCars::skeleton_motion(menu::Project* project, const std::string& page, const std::string& path) {
    auto [it, fresh] = skeleton_motions_.try_emplace(page + ":" + path);
    if (fresh && project) try {
            if (const std::optional<Bytes> f = project->entry(page, path); f && menu::SkeletonMotion::is_motion(*f))
                it->second = std::make_unique<menu::SkeletonMotion>(menu::SkeletonMotion::parse(*f));
        } catch (const std::exception& e) {
            LOG_WARN("Car face motion %s: %s", path.c_str(), e.what());
        }
    return it->second.get();
}

struct MenuCars::Sim {
    sim::Program program;
    sim::Showroom showroom;
    Sim(db::SpecDb& db, Disc& disc) : program(sim::Program::load(disc)), showroom(db, program) {}
};

std::array<float, 2> MenuCars::wheel_droop(const std::string& code) {
    auto [it, fresh] = droops_.try_emplace(code, std::array<float, 2>{0, 0});
    if (!fresh) return it->second;
    try {
        db::SpecDb* db = app_.db();
        if (!db || !app_.disc()) return it->second;
        if (!sim_) sim_ = std::make_unique<Sim>(*db, *app_.disc());
        sim::Equipment eq;
        if (!sim::stock_equipment(*db, code, eq)) return it->second;
        if (const auto d = sim_->showroom.droop(eq))
            for (size_t a = 0; a < 2; ++a) it->second[a] = std::max((*d)[a].host(), 0.0f);
    } catch (const std::exception& e) {
        LOG_WARN("Menu car %s: wheel droop: %s", code.c_str(), e.what());
    }
    LOG_INFO("Menu car %s: wheels hang %.3f / %.3f m on the jack", code.c_str(), double(it->second[0]), double(it->second[1]));
    return it->second;
}

std::array<float, 2> MenuCars::body_length(const std::string& code, const race::CarSpec& spec) {
    auto [it, fresh] = body_lengths_.try_emplace(code, std::array<float, 2>{spec.wheelbase / 2 + 0.9f, spec.wheelbase / 2 + 0.9f});
    if (!fresh) return it->second;
    // The body's box of the car's first paint row (VARIATION +0x18 / +0x1C, mm): how far it
    // reaches ahead of and behind its middle.
    if (db::SpecDb* db = app_.db()) {
        const db::Labels* cars = db->labels("GENERIC_CAR");
        const db::Table* link = db->table("CAR_VARIATION_american");
        const db::Table* rows = db->table("VARIATIONamerican");
        const std::optional<u32> id = cars ? cars->id(code) : std::nullopt;
        if (id && link && rows) {
            const ByteSpan l = link->row(*id);
            size_t first = 0;
            if (l.size() >= 4 && rows->rows(rd32(l, 0), first) > 0) {
                const ByteSpan r = rows->row_at(first);
                float ahead = 0, behind = 0;
                if (r.size() >= 0x20) std::memcpy(&ahead, r.data() + 0x18, 4), std::memcpy(&behind, r.data() + 0x1C, 4);
                if (ahead > 500 && ahead < 5000 && behind > 500 && behind < 5000) it->second = {ahead / 1000, behind / 1000};
            }
        }
    }
    return it->second;
}

void MenuCars::add_model_motions(Face& f, const menu::CarFaceSettings& s, const menu::CarMotion& m, menu::Project* project, const std::string& page,
                                 const Mat4& car, const race::CarSpec& spec, float fade, std::vector<render::DrawItem>& out) {
    std::vector<const ModelSet*> sets;
    for (const std::string& path : s.model_sets) sets.push_back(model_set(project, page, path));
    if (m.model_motions.empty()) {
        // Without motions each set is drawn as it is stored (garageShadow.mdl).
        for (const ModelSet* set : sets)
            if (set)
                for (const auto& g : set->models) out.push_back(render::DrawItem{g.get(), Mat4::identity(), 0});
        return;
    }
    // The places on the car the motions start from (0x156AA0, table 0x68FDC0), in the car's frame
    // (x to its right, the front at -z): the outer faces of the left tires at the axles, midway
    // and three quarters back, and the body's ends on its centre line.
    const float front = -spec.wheelbase / 2, rear = spec.wheelbase / 2, mid = (front + rear) / 2;
    const float left_front = -(spec.half_track[0] + spec.tire_width[0] / 2), left_rear = -(spec.half_track[1] + spec.tire_width[1] / 2);
    const std::array<float, 2> ends = body_length(s.car_code, spec);
    struct Place {
        float x, z, yaw;
    };
    const Place places[11] = {{0, 0, 0},
                              {left_front, front, 0},
                              {-left_front, front, 180},
                              {left_rear, rear, 0},
                              {-left_rear, rear, 180},
                              {left_front, mid, 0},
                              {-left_front, mid, 180},
                              {left_front, front + 0.75f * (rear - front), 0},
                              {-left_front, front + 0.75f * (rear - front), 180},
                              {0, mid - ends[0], -90},
                              {0, mid + ends[1], 90}};
    if (f.posed.size() < m.model_motions.size()) f.posed.resize(m.model_motions.size());
    for (size_t e = 0; e < m.model_motions.size(); ++e) {
        const menu::CarMotion::ModelMotion& mm = m.model_motions[e];
        const int index = mm.set >= 0 && size_t(mm.set) < sets.size() ? mm.set : 0;
        const ModelSet* set = index < int(sets.size()) ? sets[size_t(index)] : nullptr;
        const menu::SkeletonMotion* motion = skeleton_motion(project, page, mm.path);
        if (!set || set->models.empty() || !motion) continue;
        const Place& p = places[mm.align >= 0 && mm.align <= 10 ? mm.align : 0];
        const float k = m.model_scale;
        // The motion's start: the car's matrix, the place, turned, scaled (flattened onto the
        // floor for a shadow).
        const Mat4 start = car * render::translate({p.x, 0, p.z}) * render::rotate_y((mm.rot + p.yaw) * kDeg) * render::scale({k, mm.shadow ? 0.0f : k, k});
        const float t = m.clock.time(motion_frame_, motion->length(), motion->loop_start());
        const std::map<std::string, Mat4> nodes = motion->nodes(t, start);
        // A symbol named as a node: that model drawn there (the oil change's cart, careerPos).
        for (const mdls::Symbol& sym : set->symbols) {
            const auto at = nodes.find(sym.name);
            if (at == nodes.end() || sym.value >= set->models.size()) continue;
            render::DrawItem it{set->models[sym.value].get(), at->second, 0};
            it.alpha = fade;
            out.push_back(it);
        }
        // The skinned model moved by the bones.
        if (set->skinned_model < 0 || size_t(set->skinned_model) >= set->models.size()) continue;
        if (const render::GpuModel* g = f.posed[e].pose(*app_.gpu(), *set->models[size_t(set->skinned_model)], set->skin, menu::palette(set->bones, nodes))) {
            render::DrawItem it{g, Mat4::identity(), 0};
            it.sphere_map = true;
            it.alpha = fade;
            out.push_back(it);
        }
    }
}

bool MenuCars::stream_view(const menu::LiveWidget& face, menu::CarFaceSettings& s) {
    const std::string name = face.data.text("model_stream");
    if (name.empty() || !movies || !app_.vfs()) return false;
    Face& f = faces_[&face];
    menu::LiveWidget& live = const_cast<menu::LiveWidget&>(face);
    f.widget = live.weak_from_this();
    f.seen = true;
    if (f.stream != name) {
        f.stream = name, f.stream_told = false, f.stream_file.reset();
        const std::string path = menu::model_stream_path(movies->root(), name);
        if (const std::optional<Bytes> file = app_.vfs()->read(path)) f.stream_file = menu::read_model_stream(*file);
        if (!f.stream_file) LOG_WARN("Model stream %s: not read", path.c_str());
    }
    // ❓ Only the film's clock (sync_mpeg, as its one page asks).
    const double t = movies->film_time().value_or(0);
    if (!f.stream_file) return false;
    f.stream_file->apply(f.stream_file->frame_at(t), s.view);
    s.advanced = false;
    if (f.stream_file->ended(t) && !f.stream_told) {
        f.stream_told = true;
        if (on_event) on_event(live, "onStreamFinish");
    }
    return true;
}

// The stage's time: 1/60 s a picture, round the light motion's length to its loop's start (0x157378).
void MenuCars::step_stage() {
    if (stage_stepped_ == 0 || stage_stepped_ > frame_) stage_stepped_ = frame_ ? frame_ - 1 : 0;
    stage_time_ += float(std::min<u64>(frame_ - stage_stepped_, 10)) / 60.0f;
    stage_stepped_ = frame_;
    const float len = light_motion_ ? light_motion_->length() : 0;
    if (len > 0 && stage_time_ > len) stage_time_ -= len - light_motion_->loop_start();
}

bool MenuCars::stage_camera(const menu::FaceView& v, Mat4& view, Mat4& proj, Vec3& eye) const {
    if (!camera_motion_ || !camera_motion_->camera) return false;
    // The stage's camera (menu/select/camera.mot at the stage's time): its eye, the point it looks at and its up; its field of
    // view across the page's height (0x1D5C00).
    const auto& c = *camera_motion_->camera;
    auto at_t = [&](int i) { return camera_motion_->at(c[size_t(i)], stage_time_); };
    eye = {at_t(0), at_t(1), at_t(2)};
    view = render::look_at(eye, {at_t(3), at_t(4), at_t(5)}, {at_t(6), at_t(7), at_t(8)});
    menu::FaceView sv = v;
    sv.view_angle = (camera_motion_->fov ? camera_motion_->at(*camera_motion_->fov, stage_time_) : 0.45f) / kDeg;
    sv.near = 0.1f, sv.far = 100;
    proj = menu_face3d::projection_of(sv, {0, 0, 640, 480}, {0, 0, 640, 480});
    return true;
}

// The backdrops averaged by their weights at the stage's time (light.mot's Alpha0 .. Alpha3), one over another at its part of
// the sum so far (0x1D5588), then faded to black by what the sum lacks of 1 (0x1D5620).
std::vector<render::DrawItem> MenuCars::backdrops() const {
    std::vector<render::DrawItem> out;
    if (!light_motion_) return out;
    std::vector<float> weights;
    float whole = 0, sum = 0;
    for (size_t i = 0; i < stage_.size(); ++i) {
        weights.push_back(std::clamp(light_motion_->named_at("Alpha" + std::to_string(i), stage_time_, i == 0 ? 1.0f : 0.0f), 0.0f, 1.0f));
        whole += weights[i];
    }
    for (size_t i = 0; i < stage_.size(); ++i)
        if (stage_[i] && weights[i] > 0) {
            sum += weights[i];
            if (weights[i] / sum < 1.0f / 128) continue;
            render::DrawItem it{stage_[i].get(), Mat4::identity(), -2};
            it.alpha = weights[i] / sum;
            it.tint = std::min(whole, 1.0f);
            it.in_order = true;
            out.push_back(it);
        }
    return out;
}

bool MenuCars::draw_backdrops(const std::vector<render::DrawItem>& backdrops, const Mat4& view, const Mat4& proj, const Vec3& eye,
                              const SDL_FRect& page_rect, float opacity, SDL_GPUCommandBuffer* batch_cmd) {
    if (!app_.gpu()) return false;
    if (!stage_view_) stage_view_ = std::make_unique<render::View3D>(*app_.gpu());
    // The soft focus: the backdrops drawn into a picture of their own, box-downsampled to 320 x 224 and blurred there
    // across and then down (7 taps, Gaussian sigma 2.5 pixels), all in GPU passes. The sharp picture is the page's size
    // with MSAA; with [video] menu_car_stage smaller (automatic: on phones and tablets) at most 640 x 480, one sample.
    const bool smaller = settings::smaller_menu_car_stage(app_.video().menu_car_stage, gt3r::platform::is_mobile());
    constexpr int kW = 320, kH = 224;
    const int rw = std::max(1, int(page_rect.w + 0.5f));
    const int rh = std::max(1, int(page_rect.h + 0.5f));
    const int sw = smaller ? std::min(rw, 640) : rw;
    const int sh = smaller ? std::min(rh, 480) : rh;
    if (!ensure_target(stage_target_, sw, sh, true) || !ensure_target(focus_targets_[0], kW, kH, true) ||
        !ensure_target(focus_targets_[1], kW, kH, false))
        return false;
    render::DrawOptions o;
    o.clear[0] = o.clear[1] = o.clear[2] = 0, o.clear[3] = 1;
    o.repeated = true;
    o.sort_blended = true;
    o.gt3_lighting = true;
    if (app_.db() && !app_.db()->prologue()) race::use_gt4_light_model(o);
    SDL_GPUCommandBuffer* cmd = batch_cmd ? batch_cmd : SDL_AcquireGPUCommandBuffer(app_.gpu()->device());
    if (!cmd) return false;
    const bool ok = stage_view_->draw_to(stage_target_.gpu, sw, sh, view, proj, eye, backdrops, o, cmd, smaller) &&
                    stage_view_->blur_to(stage_target_.gpu, sw, sh, focus_targets_[1].gpu, focus_targets_[0].gpu, kW, kH, 7, 2.5f, cmd);
    if (!batch_cmd) {
        SDL_SubmitGPUCommandBuffer(cmd);
        if (ok) composite_backdrops(page_rect, opacity);
    }
    return ok;
}

void MenuCars::composite_backdrops(const SDL_FRect& page_rect, float opacity) {
    SDL_Renderer* r = app_.renderer();
    for (SDL_Texture* t : {stage_target_.texture, focus_targets_[0].texture}) {
        if (!t) continue;
        SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaModFloat(t, t == stage_target_.texture ? opacity : opacity * 76.0f / 128);
        SDL_RenderTexture(r, t, nullptr, &page_rect);
    }
}

void MenuCars::roulette_light(const Mat4& to_page, const SDL_FRect& page_rect, float x, float z, float half, float alpha) {
    constexpr int kAround = 48;
    static constexpr float kRing[3] = {0, 0.55f, 1}, kBright[3] = {0.95f, 0.6f, 0};
    if (alpha <= 0) return;
    std::vector<SDL_Vertex> points;
    std::vector<int> index;
    for (int ring = 0; ring < 3; ++ring)
        for (int k = 0; k <= kAround; ++k) {
            const float a = 2 * 3.14159265f * float(k) / kAround;
            const Vec3 p{x + half * kRing[ring] * std::cos(a), gt3r::game::CarGetRoulette::kSpotDrop, z + half * kRing[ring] * std::sin(a)};
            const float pw = to_page.at(3, 0) * p.x + to_page.at(3, 1) * p.y + to_page.at(3, 2) * p.z + to_page.at(3, 3);
            if (pw < 0.05f) return; // (behind the eye)
            const Vec3 q = apply(to_page, p, 1);
            SDL_Vertex o{};
            o.position = {page_rect.x + (q.x / pw + 1) * 0.5f * page_rect.w, page_rect.y + (1 - q.y / pw) * 0.5f * page_rect.h};
            o.color = {1, 1, 1, kBright[ring] * alpha};
            points.push_back(o);
            if (ring > 0 && k > 0) {
                const int b = int(points.size()) - 1, up = b - (kAround + 1);
                index.insert(index.end(), {up - 1, up, b, up - 1, b, b - 1});
            }
        }
    SDL_Renderer* r = app_.renderer();
    SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
    SDL_RenderGeometry(r, nullptr, points.data(), int(points.size()), index.data(), int(index.size()));
}

void MenuCars::draw_roulette(menu::PrizeRoulette& roulette, const menu::Rect& at, const SDL_FRect& dst, float opacity) {
    roulette.drawn = true;
    std::vector<Car*> built(roulette.cars.size(), nullptr);
    bool all = true;
    for (size_t i = 0; i < built.size(); ++i) {
        const menu::PrizeRoulette::Car& c = roulette.cars[i];
        built[i] = car(c.car, c.paint, {}, {});
        if (built[i]) continue;
        // (A car that can't be shown leaves its place empty.)
        const auto held = std::find_if(cars_.begin(), cars_.end(), [&](const auto& k) { return k.first.rfind(c.car + "#" + std::to_string(c.paint) + "#", 0) == 0; });
        if (held == cars_.end() || !held->second || !held->second->failed) all = false;
    }
    loading_now_ = true; // (a face of this picture: what it draws with is kept)
    if (!all && !roulette.ready) return;
    roulette.ready = true;
    const gt3r::game::CarGetRoulette& w = roulette.wheel;
    if (w.n <= 0 || w.cam_state == 0) return; // (its first step places the camera)
    if (roulette_drawn_ == shown_) return;    // (one picture of each view a frame)
    roulette_drawn_ = shown_;

    // The light left under the other cars: black on this page's dark side they would not be seen at all.
    constexpr float kResting = 0.25f;
    const menu::Rect page_part{0, 0, 640, 480};
    const SDL_FRect page_rect = menu_face3d::on_screen(page_part, at, dst);
    menu::FaceView v;
    v.view_angle = kRouletteAngle, v.far = 1000, v.perfect_dark = true;
    const Mat4 proj = menu_face3d::projection_of(v, {0, kRouletteLower, 640, 480}, page_part);
    const auto [eye, look] = roulette_camera(w);
    const Mat4 view = render::look_at(eye, look, {0, 1, 0});
    const Mat4 to_page = proj * view;

    const float won = opacity, others = w.others_opacity() * opacity;
    SDL_Renderer* r = app_.renderer();
    auto light = [&](size_t i, float alpha) {
        float x = 0, z = 0;
        w.place(int(i), x, z);
        roulette_light(to_page, page_rect, x, z, w.side.host() * 0.5f, alpha);
    };
    auto cars = [&](bool lit, float alpha) {
        if (alpha <= 0) return;
        items_.clear();
        for (size_t i = 0; i < built.size(); ++i) {
            if (!built[i] || w.current[i] != lit) continue;
            float x = 0, z = 0;
            w.place(int(i), x, z);
            const race::CarSpec& spec = built[i]->spec;
            const Mat4 placed = render::translate({x, lit ? 0.0f : w.sink.host(), z}) * render::rotate_y(w.heading[i].host() * kDeg) *
                                render::translate({0, (spec.ride_height[0] + spec.ride_height[1]) / 2, 0});
            built[i]->visual->add_items(items_, rest_state(placed, spec), eye);
        }
        if (items_.empty()) return;
        for (render::DrawItem& it : items_) it.tint = 0, it.reflection_scale = 0; // (black, as Gran Turismo 3 shows them)
        render::DrawOptions o;
        for (float& k : o.clear) k = 0;
        o.composite_alpha = std::clamp(alpha, 0.0f, 1.0f);
        o.sort_blended = true;
        menu_face3d::light(v, o);
        if (!app_.video().sharp_menu_models) menu_face3d::set_console_size(o, page_part);
        std::unique_ptr<render::View3D>& own = roulette_views_[lit];
        if (!own) own = std::make_unique<render::View3D>(*app_.gpu());
        own->draw(r, page_rect, view, proj, eye, items_, o);
    };
    for (size_t i = 0; i < built.size(); ++i)
        if (!w.current[i]) light(i, std::max(w.spot[i].host(), kResting) * others);
    cars(false, others);
    for (size_t i = 0; i < built.size(); ++i)
        if (w.current[i]) light(i, w.spot[i].host() * won);
    cars(true, won);
}

bool MenuCars::copy_page_picture() {
    SDL_Renderer* r = app_.renderer();
    SDL_Texture* page = SDL_GetRenderTarget(r);
    if (!page) return false;
    if (behind_ && (behind_->w != page->w || behind_->h != page->h)) SDL_DestroyTexture(behind_), behind_ = nullptr;
    if (!behind_) behind_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, page->w, page->h);
    if (!behind_ || !SDL_SetRenderTarget(r, behind_)) return false;
    SDL_SetTextureBlendMode(page, SDL_BLENDMODE_NONE);
    SDL_SetTextureAlphaMod(page, 255);
    SDL_RenderTexture(r, page, nullptr, nullptr);
    SDL_SetRenderTarget(r, page);
    return true;
}

void MenuCars::lay_dissolve(float alpha) {
    fading_now_ = true; // (the pages stay in a picture of their own)
    SDL_Renderer* r = app_.renderer();
    if (!behind_ || !SDL_GetRenderTarget(r)) return;
    SDL_SetTextureBlendMode(behind_, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaModFloat(behind_, std::clamp(alpha, 0.0f, 1.0f));
    SDL_RenderTexture(r, behind_, nullptr, nullptr);
}

void MenuCars::draw(const menu::LiveWidget& face, menu::Project* project, const std::string& page, const menu::Rect& at, const SDL_FRect& dst, float opacity) {
    if (!view_) return;
    // The prize cars' roulette in the face's place; once only the car won is left, the face shows that car (below).
    std::shared_ptr<menu::PrizeRoulette> roulette = menu::prize_roulette_of(face);
    if (roulette && !roulette->revealing()) return draw_roulette(*roulette, at, dst, opacity);
    const bool handed_over = roulette && face.data.number("visible", 1) != 0; // (the script shows its car now)
    menu::CarFaceSettings s = menu::car_face_settings(face.data);
    if (roulette && !handed_over) s.car_code = roulette->cars[size_t(roulette->won)].car, s.car_color = roulette->cars[size_t(roulette->won)].paint;
    if (s.car_code.empty()) return;
    // Arcade's color page lists a car's liveries after the paints it shows: its faces are given the page's place.
    if (project && project->name() == "arcade" && app_.db()) s.car_color = race::pick_of_place(*app_.db(), s.car_code, s.car_color);
    const bool streamed = stream_view(face, s);
    if (s.advanced) {
        load_stage(), step_stage();
        if (stage_.empty()) s.advanced = false; // (a disc without the stage, Prologue's: its car faces know no such action)
    }
    // The wing drawn with the car: the one the wing shop shows ("default": the car's own spoiler), else the one fitted to
    // the face's garage car (its WING row's label).
    std::string wing = s.wing && *s.wing != "default" ? *s.wing : std::string();
    if (!s.wing)
        if (const s64 part = menu::car_face_wing(face); part != db::kNoPart && db::part_table(part) == u32(db::PartTable::Wing) && app_.db())
            if (const db::Labels* l = app_.db()->labels("WING"))
                if (const std::string* name = l->label(db::part_row_id(part))) wing = *name;
    // The wheels: the ones the wheel shop tries on, else the ones fitted to the face's garage car (its WHEEL row's label).
    std::string wheel = s.wheel && *s.wheel != "default" ? *s.wheel : std::string();
    if (!s.wheel)
        if (const s64 part = menu::car_face_wheel(face); part != db::kNoPart && db::part_table(part) == u32(db::PartTable::Wheel) && app_.db())
            if (const db::Labels* l = app_.db()->labels("WHEEL"))
                if (const std::string* name = l->label(db::part_row_id(part))) wheel = *name;
    std::string key = s.car_code + "#" + std::to_string(s.car_color) + "#" + wing + "#" + wheel + (app_.per_pixel_reflections() ? "#p" : "");
    Car* c = car(s.car_code, s.car_color, wing, wheel);
    if (!c)
        // Another paint, wing or wheel of the car the face shows: the face keeps showing the one it has until this one is ready.
        if (const auto it = faces_.find(&face); it != faces_.end() && it->second.car.compare(0, s.car_code.size() + 1, s.car_code + "#") == 0)
            if (const auto held = cars_.find(it->second.car); held != cars_.end() && held->second && held->second->visual)
                c = held->second.get(), key = it->second.car;
    if (!c) {
        if (!s.advanced) waiting_now_ = true; // (its fade comes next: fading())
        loading_now_ = true;
        // (The stage stands there while a car loads.)
        Mat4 view, proj;
        Vec3 eye;
        if (s.advanced && !stage_.empty() && stage_camera(s.view, view, proj, eye))
            draw_backdrops(backdrops(), view, proj, eye, menu_face3d::on_screen({0, 0, 640, 480}, at, dst), opacity);
        if (const auto it = face.extras.find("car_model"); it != face.extras.end())
            if (const auto cell = std::dynamic_pointer_cast<script::Variable>(it->second))
                if (const auto held = cell->value.as<menu::CarModelObject>()) {
                    if (const auto asked = cars_.find(key); asked != cars_.end() && asked->second && asked->second->failed) held->m.failed_car = s.car_code;
                    if (held->m.dissolve > 0) lay_dissolve(held->m.dissolve); // (the car it takes the place of stays until this one is ready)
                }
        return;
    }

    // The car model the scripts move (face.car_model), made when they first ask for it.
    menu::LiveWidget& live = const_cast<menu::LiveWidget&>(face);
    std::shared_ptr<menu::CarModelObject> model;
    if (const auto it = live.extras.find("car_model"); it != live.extras.end())
        if (auto cell = std::dynamic_pointer_cast<script::Variable>(it->second)) model = cell->value.as<menu::CarModelObject>();
    if (!model) {
        model = menu::make_car_model_object([this] { return motion_frame_; });
        live.extras["car_model"] = std::make_shared<script::Variable>(menu::object_value(model));
    }
    Face& f = faces_[&face];
    if (model->m.placed_car != s.car_code) {
        // A car set on the face (by its code): placed where the layout says and faded in.
        model->m.set_car(s.trans, s.rotate);
        model->m.placed_car = s.car_code;
    }
    f.widget = live.weak_from_this();
    f.car = key;
    f.seen = true;
    menu::CarMotion& m = model->m;
    if (roulette) {
        if (!roulette->pose) {
            // Turning on from where the roulette had it, at the place the page's script brings its car to.
            const gt3r::game::CarGetRoulette& w = roulette->wheel;
            model->first_picture = m, model->first_picture->placed_car.clear();
            m.motion = 1;
            for (int i = 0; i < 3; ++i) m.cur[i] = m.t[i] = m.r[i] = 0;
            m.cur_rx = m.cur_rz = 0, m.yaw = w.heading[size_t(roulette->won)].host(), m.spin_velocity = w.spin.host() * 60, m.spin_force = 0;
            m.alpha = m.cur_alpha = 1;
        } else if (handed_over) {
            m.yaw = roulette->pose->yaw, m.spin_velocity = roulette->pose->spin_velocity, m.spin_force = 0;
            for (int i = 0; i < 3; ++i) m.cur[i] = roulette->pose->cur[i];
            m.alpha = m.cur_alpha = 1;
        }
    }
    if (!model->first_picture) model->first_picture = m;
    // One step a picture of the menus, however often the screen is drawn; none while held still (still()).
    if (f.stepped == 0 || f.stepped > frame_) f.stepped = frame_ ? frame_ - 1 : 0;
    for (int n = 0; !still_ && f.stepped < frame_ && n < 10; ++n, ++f.stepped) m.step();
    f.stepped = frame_;
    if (handed_over) menu::end_prize_roulette(live), roulette.reset();
    else if (roulette) roulette->pose = m;

    // The camera's picture covers the whole page.
    const menu::Rect page_part{0, 0, 640, 480};
    const SDL_FRect page_rect = menu_face3d::on_screen(page_part, at, dst);
    const menu::FaceView& v = s.view;
    Mat4 proj = menu_face3d::projection_of(v, at, page_part);
    Mat4 view = menu_face3d::view_of(v);
    // (A model stream's camera, mode 1: turned about the vertical first, then tipped.)
    if (streamed)
        view = render::rotate_z(-v.camera_rotate[2] * kDeg) * render::rotate_x(-v.camera_rotate[0] * kDeg) * render::rotate_y(-v.camera_rotate[1] * kDeg) *
               render::translate({-v.camera_trans[0], -v.camera_trans[1], -v.camera_trans[2]});
    Vec3 eye{v.camera_trans[0], v.camera_trans[1], v.camera_trans[2]};
    // The "advanced" stage takes the car at (x, y, -z) turned half round (0x1D5B88).
    const float z = s.advanced ? -m.cur[2] : m.cur[2];
    const float yaw = s.advanced ? m.yaw + 180 : m.yaw;
    if (s.advanced) stage_camera(v, view, proj, eye);
    const menu::StageMotion* om = s.advanced || s.option_motion.empty() ? nullptr : option_motion(project, page, s.option_motion);
    // The page's camera motion (loadModelOptionMotion) at its clock's time (0 until the page plays
    // it): its eye, the point looked at, its up and field of view; and its named values: `fade`
    // the opacity of the model sets (not drawn under 0.02), `lift` the car raised on a jack,
    // `shadowOpacity` the car's shadow (0x156F18).
    float fade = 1, lift = 0, shadow_opacity = -1, motion_time = 0;
    if (om) {
        const float t = motion_time = m.clock.time(motion_frame_, om->length(), m.option_loop_start);
        fade = std::clamp(om->named_at("fade", t, 1.0f), 0.0f, 1.0f);
        lift = std::max(om->named_at("lift", t, 0.0f), 0.0f);
        if (om->named.count("shadowOpacity")) shadow_opacity = std::clamp(om->named_at("shadowOpacity", t, 1.0f), 0.0f, 1.0f);
        const auto& c = *om->camera;
        auto at_t = [&](int i) { return om->at(c[size_t(i)], t); };
        eye = {at_t(0), at_t(1), at_t(2)};
        view = render::look_at(eye, {at_t(3), at_t(4), at_t(5)}, {at_t(6), at_t(7), at_t(8)});
        menu::FaceView sv = v;
        if (om->fov) sv.view_angle = om->at(*om->fov, t) / kDeg;
        sv.far = std::max(sv.far, 100.0f);
        proj = menu_face3d::projection_of(sv, at, page_part);
    }
    if (roulette && roulette->blend() < 1) {
        // The roulette's camera, about the car where it stands here, on its way to the face's.
        const gt3r::game::CarGetRoulette& w = roulette->wheel;
        const float k = roulette->blend();
        float x = 0, zc = 0;
        w.place(roulette->won, x, zc);
        const Vec3 car_at{m.cur[0], 0, z}, from{x, 0, zc};
        const auto [eye0, look0] = roulette_camera(w);
        const Vec3 ahead{-view.at(2, 0), -view.at(2, 1), -view.at(2, 2)}, look1 = eye + ahead * std::sqrt(render::dot(eye - car_at, eye - car_at));
        auto mix = [k](const Vec3& a, const Vec3& b) { return a + (b - a) * k; };
        eye = mix(eye0 - from + car_at, eye);
        view = render::look_at(eye, mix(look0 - from + car_at, look1), {0, 1, 0});
        menu::FaceView rv = v;
        rv.view_angle = kRouletteAngle + (v.view_angle - kRouletteAngle) * k, rv.far = std::max(v.far, 100.0f);
        const menu::Rect low{at.x, at.y + kRouletteLower * (1 - k), at.w, at.h};
        proj = menu_face3d::projection_of(rv, low, page_part);
        roulette_light(proj * view, page_rect, car_at.x, car_at.z, w.side.host() * 0.5f, (1 - k) * opacity);
    }
    const Mat4 placed = render::translate({m.cur[0], m.cur[1], z}) * render::rotate_z(m.cur_rz * kDeg) * render::rotate_x(m.cur_rx * kDeg) *
                        render::rotate_y(yaw * kDeg);
    // The model's origin is on the body's underside: the tires stand on y = 0 with the body
    // raised by its ride height (❓ judged from the pictures: the program's ShowRoomCar is not read).
    const float ride = (c->spec.ride_height[0] + c->spec.ride_height[1]) / 2;
    // On a jack (`lift`) the body is raised and each wheel hangs below it by the smaller of the lift
    // and its axle's travel (0x156950; the showroom car's suspension, 0x364B30): the wheels stay on
    // the ground until the lift exceeds their travel.
    std::array<float, 2> hang{0, 0};
    if (lift > 0) {
        const std::array<float, 2> travel = wheel_droop(s.car_code);
        for (size_t a = 0; a < 2; ++a) hang[a] = std::clamp(travel[a], 0.0f, lift);
    }
    const race::CarState state = rest_state(placed * render::translate({0, ride + lift, 0}), c->spec, hang);

    // The 2D renderer reads a view's picture when the frame is submitted, and a supersampled one
    // (render scale above 100%) is not kept once for each draw: the face's own view, drawn once
    // in the shown picture, takes the render scale. Drawn again in the same picture (the page
    // drawn twice), the shared view at 100% (DrawOptions::repeated). While a transition grows the page
    // (set_page_scale), the shared view too, so the face's own view keeps the targets it has once the page is in.
    render::View3D* v3 = view_.get();
    render::DrawOptions o;
    if (f.drawn != shown_ && page_scale_ == 1) {
        if (!f.view && !spare_views_.empty()) f.view = std::move(spare_views_.back()), spare_views_.pop_back();
        if (!f.view) f.view = std::make_unique<render::View3D>(*app_.gpu());
        v3 = f.view.get(), f.drawn = shown_;
    } else
        o.repeated = true;
    for (float& k : o.clear) k = 0;
    o.composite_alpha = std::clamp(m.cur_alpha * opacity, 0.0f, 1.0f);
    o.sort_blended = true;
    if (app_.db() && !app_.db()->prologue()) race::use_gt4_light_model(o); // (the cars' glints seen from the camera)
    // The stage's lights from light.mot at its time (CustumLightPosition 0x1D6C98): each one's place
    // as the direction toward it, in the world, with its ambient, diffuse and specular; the global
    // ambient 0. (Light 3, all zero, lights nothing. The file's ColorScale is not read by the
    // program.) Light 0 throws the car's shadow: shadowDarkness0 its strength, shadowBlur0 how far
    // its layers spread; bottomShadow is the shadow under the car.
    // A page's camera motion lights its car too: GT Auto's have a key light to the car's side and a fill from the camera's.
    menu::FaceView lit = v;
    if (om && !om->lights.empty()) menu::light_by_motion(lit, *om, motion_time);
    float stage_dark = 0, stage_blur = 0;
    race::CarVisual::Shadow stage_shadow;
    render::Vec3 shear{0, 0, 0};
    const bool stage_lights = s.advanced && light_motion_ && !light_motion_->lights.empty();
    if (stage_lights) {
        menu::light_by_motion(lit, *light_motion_, stage_time_);
        for (float& a : lit.world_ambient) a = 0;
        const render::Vec3 l0 = render::normalize({lit.lights[0].pos[0], lit.lights[0].pos[1], lit.lights[0].pos[2]});
        if (l0.y > 0.2f) shear = {-l0.x / l0.y, 0, -l0.z / l0.y};
        const float bottom = std::clamp(light_motion_->named_at("bottomShadow", stage_time_, 0.7f), 0.01f, 1.0f);
        const float dark = std::clamp(light_motion_->named_at("shadowDarkness0", stage_time_, 0.6f), 0.0f, 1.0f);
        stage_shadow.on = true;
        stage_shadow.alpha = std::round(bottom * 64) / 64;
        stage_shadow.light_factor = 1 / stage_shadow.alpha; // (the thrown shape whole: its layers weigh it)
        stage_shadow.depth_pass = true, stage_shadow.height_drop = kStageShadowDrop;
        stage_shadow.lift = 0; // (on the floor, at the wheels' contact points)
        stage_dark = dark, stage_blur = std::max(light_motion_->named_at("shadowBlur0", stage_time_, 0.0f), 0.0f);
    }
    menu_face3d::light(lit, o);
    // (a model stream's car: the film's reflection picture)
    SDL_GPUTexture* env = streamed ? movies->film_reflection() : s.advanced ? stage_environment() : nullptr;
    if (!env) env = env_texture(project, page, s.env_image);
    if (env) {
        o.env_sphere = env;
        // The reflection's factors, C0 ([0x6238A0]) + C1 ([0x62389C]) min(V.N, 0): the stage's 1.5 and 0.8 (0x1D5C00), a car
        // face's 1.3 and 1.1 (0x156820).
        o.reflection_strength = s.advanced ? 1.5f : 1.3f;
        o.reflection_fresnel = s.advanced ? 0.8f / 1.5f : 1.1f / 1.3f;
    }
    // The car's own shadow under it, in light 0's shadow colour.
    race::CarVisual::Shadow sh;
    sh.on = true;
    for (int i = 0; i < 3; ++i) sh.rgb[i] = v.lights[0].sdw[i];
    sh.alpha = shadow_opacity >= 0 ? shadow_opacity : v.lights[0].sdw[3];
    sh.light_factor = 0; // (a car face asks for no thrown shadow, only the car's own under it: 0x451D18)
    sh.lift = 0;         // on the floor: the showroom's sponsor's lift (virtual 16, 0x459D60) is 0
    if (stage_lights) sh = stage_shadow;
    // (set_shadow makes the shadows' models anew: only when the look changes; the light's
    // direction is set apart, every picture.)
    if (!c->shadow_set || sh != c->shadow) c->visual->set_shadow(sh), c->shadow = sh, c->shadow_set = true;
    c->visual->set_shadow_shear(shear);
    items_.clear();
    // The backdrops' picture stands under the car's, whose own alpha fades only the car and its shadow (0x1D6378).
    // The backdrop and blur passes and the stage's shadow go into one command buffer, submitted before the 2D
    // composites that show them are queued. (Without that buffer draw_backdrops submits and composites on its own.)
    SDL_GPUCommandBuffer* stage_cmd =
        s.advanced && !stage_.empty() && app_.gpu() ? SDL_AcquireGPUCommandBuffer(app_.gpu()->device()) : nullptr;
    const bool backdrop_drawn =
        s.advanced && !stage_.empty() && draw_backdrops(backdrops(), view, proj, eye, page_rect, opacity, stage_cmd);
    const bool backdrop_pending = backdrop_drawn && stage_cmd; // (composited below, after stage_cmd is submitted)
    // The page's other models (loadModelSet: a mechanic, a shadow), moved by their motions.
    std::vector<render::DrawItem> sets;
    if (!s.advanced && fade >= 0.02f) add_model_motions(f, s, m, project, page, placed, c->spec, fade, sets);
    // A normal face's car fading in: the page as it is behind the face is read first, the car is drawn whole (at the
    // face's opacity alone), and what was behind is laid back over everything at 1 - the car's alpha, so the car fades in
    // as one body. The picture read back lies 2.5 pixels right and 5 lines down of the frame buffer's (640 x 448), so
    // all the page drawn before the car shows a copy that fades as the car comes in (recordings of the original's course
    // pages and GT Auto: the copy's share 1 - the car's alpha, at that offset; ❓ the program's drawing is not read).
    SDL_Renderer* r2d = app_.renderer();
    const float car_alpha = std::clamp(m.cur_alpha, 0.0f, 1.0f);
    bool lay_behind = false;
    if (!s.advanced && car_alpha < 1) {
        fading_now_ = true;
        if (copy_page_picture()) {
            lay_behind = true;
            o.composite_alpha = std::clamp(opacity, 0.0f, 1.0f);
        }
    }
    // `mirror` (normal mode): first the car and those models turned upside down about the floor
    // they stand on, without the car's shadow, its picture added to the page at 0.3 of its alpha
    // (0x156820; the composite's ALPHA 0x68, Cs x FIX + Cd, 0x2175D4); then the car.
    if (s.mirror && !s.advanced) {
        std::vector<render::DrawItem> mirrored = sets;
        c->visual->add_items(mirrored, state, eye);
        if (roulette)
            for (render::DrawItem& it : mirrored) it.tint = it.reflection_scale = roulette->shade();
        render::DrawOptions mo = o;
        mo.mirrored = true;
        mo.composite_alpha = 1;
        mo.repeated = true; // (one view for every face's mirror)
        const Mat4 flip = render::scale({1, -1, 1});
        const Vec3 under{eye.x, -eye.y, eye.z};
        // Its own view: a view's picture is read when the frame is submitted, so one view
        // drawn twice a frame would show its last picture twice.
        if (!mirror_view_) mirror_view_ = std::make_unique<render::View3D>(*app_.gpu());
        SDL_Renderer* r = app_.renderer();
        // At the screen's pixels (drawn straight to the window the page's units are the logical 640 x 480's, stretched; into
        // the pages' own picture, a fading car's, they are pixels already), and at the size the face has once a growing page
        // is in (set_page_scale).
        float px = 1, py = 1;
        {
            int lw = 0, lh = 0;
            SDL_RendererLogicalPresentation mode;
            SDL_FRect lr;
            if (SDL_GetRenderLogicalPresentation(r, &lw, &lh, &mode) && lw > 0 && lh > 0 && SDL_GetRenderLogicalPresentationRect(r, &lr))
                px = std::max(lr.w / float(lw), 1.0f), py = std::max(lr.h / float(lh), 1.0f);
        }
        // With [video] menu_car_stage smaller (automatic: on phones and tablets) at most 640 x 480, one sample.
        const bool smaller = settings::smaller_menu_car_stage(app_.video().menu_car_stage, gt3r::platform::is_mobile());
        const int rw = std::max(1, int(page_rect.w / page_scale_ * px + 0.5f));
        const int rh = std::max(1, int(page_rect.h / page_scale_ * py + 0.5f));
        const int tw = smaller ? std::min(rw, 640) : rw;
        const int th = smaller ? std::min(rh, 480) : rh;
        mo.clear[0] = mo.clear[1] = mo.clear[2] = 0, mo.clear[3] = 1;
        if (ensure_target(mirror_target_, tw, th, true) &&
            mirror_view_->draw_to(mirror_target_.gpu, tw, th, view * flip, proj, under, mirrored, mo, nullptr, smaller)) {
            SDL_SetTextureBlendMode(mirror_target_.texture, SDL_BLENDMODE_ADD);
            SDL_SetTextureAlphaModFloat(mirror_target_.texture, o.composite_alpha * 0.3f);
            SDL_RenderTexture(r, mirror_target_.texture, nullptr, &page_rect);
        }
    }
    items_.insert(items_.end(), sets.begin(), sets.end());
    // (On a jack the shadow stays on the floor: it lies on the plane through the tires' lowest points, which the wheels
    // leave once the lift exceeds their travel, so it is placed by the car standing on its wheels.)
    if (!stage_lights) {
        const size_t first = items_.size();
        c->visual->add_shadow_items(items_, lift > 0 ? rest_state(placed * render::translate({0, ride, 0}), c->spec) : state);
        // Drawn before the car, as a car face's draw does (0x451A00 → 0x451D18, then the car): the shadow, writing no depth,
        // is then covered by the tires instead of laid over them after (the blended pass), which showed it hanging above
        // the floor across their bottoms.
        for (size_t i = first; i < items_.size(); ++i) items_[i].in_order = true;
    }
    else {
        // The stage's shadow (0x1D6378, 0x1D6968): per sample, five throws of the shape along the light tilted
        // sideways by the blur, weighing 1/2, 1/4 .. 1/32 (the alpha bits they write), all the samples averaged. Here
        // each is a layer over the last, at the alpha that leaves the sum where they all cover; each is the body's
        // shape and the four tires' (tire.mdl at each wheel's width and radius, 0x452808), drawn once where it covers:
        // the layer's shapes go to the depth buffer first, each point of them lower by kStageShadowDrop per meter it
        // stands above the floor and the tires a hair above the body, then in color, which the depth test lets through
        // only from the top surface over each point. The layers go into shadow_items_.
        shadow_items_.clear();
        std::vector<render::DrawItem> thrown;
        c->visual->add_shadow_items(thrown, state);
        if (thrown.size() < 2) {
            shadow_items_.insert(shadow_items_.end(), thrown.begin(), thrown.end());
        } else {
            const float lx = lit.lights[0].pos[0], ly = lit.lights[0].pos[1], lz = lit.lights[0].pos[2];
            const render::Vec3 n = render::normalize({lx, ly, lz}), r2 = render::normalize({-n.z, 0, n.x});
            constexpr int kSamples = 4;
            static const float kTurn[6] = {-1, 1, -2, 2, -3, 3}; // (0x6956B8)
            float before = 0;
            int layer = 0;
            std::vector<render::DrawItem> one, tires;
            one.reserve(2), tires.reserve(4);
            for (int p = 1; p < 6; ++p)
                for (int i = 0; i < kSamples; ++i) {
                    const float angle = stage_blur * float(10 + p) / 16 * kDeg, phi = (float(i) + 0.125f) / kSamples + kTurn[p] / 8;
                    const float k = std::tan(angle) * std::sin(3.14159265f * phi);
                    const render::Vec3 l{n.x + r2.x * k, n.y, n.z + r2.z * k};
                    if (l.y < 0.1f) continue;
                    const float w = stage_dark * float(1 << (7 - p)) / 128 / kSamples;
                    c->visual->set_shadow_shear({-l.x / l.y, 0, -l.z / l.y});
                    one.clear(), tires.clear();
                    c->visual->add_shadow_items(one, state);
                    one[0].alpha = w / (1 - before);
                    one[0].in_order = true;
                    const float height = 0.0005f * float(layer++); // (each layer over the last)
                    if (stage_tire_) {
                        // Onto the floor along the light.
                        Mat4 flat;
                        flat.m = {1, 0, 0, 0, -l.x / l.y, -kStageShadowDrop, -l.z / l.y, 0, 0, 0, 1, 0, 0, height + 0.00025f, 0, 1};
                        for (int k4 = 0; k4 < 4; ++k4) {
                            const int axle = k4 / 2;
                            const float width = c->spec.tire_width[axle], radius = c->spec.tire_radius[axle];
                            const course::Vec3 &right = state.right, &up = state.up, &ahead = state.forward, &at_w = state.wheels[k4].center;
                            Mat4 wheel;
                            wheel.m = {right.x * width,  right.y * width,  right.z * width,  0, up.x * radius, up.y * radius, up.z * radius, 0,
                                       -ahead.x * radius, -ahead.y * radius, -ahead.z * radius, 0, at_w.x - right.x * width / 2,
                                       at_w.y - right.y * width / 2, at_w.z - right.z * width / 2, 1};
                            render::DrawItem tire{stage_tire_.get(), flat * wheel, 0};
                            tire.alpha = one[0].alpha, tire.in_order = true;
                            tires.push_back(tire);
                        }
                        one[0].transform = render::translate({0, height, 0}) * one[0].transform;
                    }
                    // The layer's depth: its shapes' top surfaces (the tires', a hair above the body's, where they cover).
                    if (const render::GpuModel* body_depth = c->visual->shadow_depth_model(); body_depth && stage_tire_depth_) {
                        render::DrawItem d{body_depth, one[0].transform, 0};
                        d.in_order = true;
                        shadow_items_.push_back(d);
                        for (const render::DrawItem& t : tires) {
                            render::DrawItem td{stage_tire_depth_.get(), t.transform, 0};
                            td.in_order = true;
                            shadow_items_.push_back(td);
                        }
                    }
                    shadow_items_.insert(shadow_items_.end(), tires.begin(), tires.end());
                    shadow_items_.push_back(one[0]);
                    before += w;
                }
            // The shape under the car, on the floor with the throws: drawn after them over a cleared depth (the throws'
            // depth writes, a hair above the floor, would hide it).
            if (layer > 0 && shadow_items_.back().in_order) shadow_items_.back().depth_reset = true;
            for (auto it = thrown.begin() + 1; it != thrown.end(); ++it) {
                render::DrawItem d = *it;
                d.in_order = true;
                shadow_items_.push_back(d);
            }
        }
        // With [video] menu_car_stage smaller (automatic: on phones and tablets) the layers are drawn every frame into a
        // 640 x 480 picture of their own, one sample (in stage_cmd), then laid behind the car inside v3->draw so the car
        // occludes its shadow cleanly while fading in and never switches shadow methods mid-fade.
        constexpr int kShadowW = 640, kShadowH = 480;
        bool shadow_drawn = false;
        if (settings::smaller_menu_car_stage(app_.video().menu_car_stage, gt3r::platform::is_mobile()) &&
            !shadow_items_.empty() && ensure_target(shadow_target_, kShadowW, kShadowH, false)) {
            if (!shadow_view_) shadow_view_ = std::make_unique<render::View3D>(*app_.gpu());
            if (!shadow_quad_) {
                gt3r::scene::Model m;
                gt3r::scene::Mesh mesh;
                mesh.name = "shadow_quad";
                const float xy[4][2] = {{-1, 1}, {1, 1}, {1, -1}, {-1, -1}};
                const float uv[4][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 1}};
                for (int i = 0; i < 4; ++i) {
                    gt3r::scene::Vertex vt;
                    vt.pos[0] = xy[i][0], vt.pos[1] = xy[i][1], vt.pos[2] = 0;
                    vt.normal[2] = 1;
                    vt.uv[0] = uv[i][0], vt.uv[1] = uv[i][1];
                    vt.color = 0xFFFFFFFFu;
                    mesh.vertices.push_back(vt);
                }
                mesh.indices = {0, 1, 2, 0, 2, 3};
                gt3r::scene::Primitive p;
                p.index_count = 6;
                p.flags = gt3r::scene::kUnlit | gt3r::scene::kDoubleSided | gt3r::scene::kNoDepthWrite |
                          gt3r::scene::kAlphaBlend;
                mesh.primitives.push_back(p);
                m.meshes.push_back(std::move(mesh));
                m.compute_bounds();
                shadow_quad_ = std::make_unique<render::GpuModel>(*app_.gpu(), m);
            }
            render::DrawOptions so;
            for (float& k : so.clear) k = 0;
            so.sort_blended = false;
            shadow_drawn = shadow_quad_ && shadow_quad_->valid() &&
                           shadow_view_->draw_to(shadow_target_.gpu, kShadowW, kShadowH, view, proj, eye,
                                                 shadow_items_, so, stage_cmd, true);
        }
        if (shadow_drawn) {
            const float sx = proj.at(0, 0), sy = proj.at(1, 1);
            const float ox = proj.at(0, 2), oy = proj.at(1, 2);
            const float near_z = proj.at(2, 3) / std::max(1.0f + proj.at(2, 2), 1e-4f);
            const float d = std::max(1.0f, 2.0f * near_z);
            Mat4 qm;
            qm.at(0, 0) = d / sx, qm.at(0, 3) = d * ox / sx;
            qm.at(1, 1) = d / sy, qm.at(1, 3) = d * oy / sy;
            qm.at(2, 3) = -d;
            render::DrawItem sq{shadow_quad_.get(), render::inverse(view) * qm, 0};
            sq.background = true;
            sq.no_fog = true;
            sq.texture = shadow_target_.gpu;
            items_.push_back(sq);
        } else {
            items_.insert(items_.end(), shadow_items_.begin(), shadow_items_.end());
        }
    }
    if (stage_cmd) {
        SDL_SubmitGPUCommandBuffer(stage_cmd);
        if (backdrop_pending) composite_backdrops(page_rect, opacity);
    }
    const size_t before_car = items_.size();
    c->visual->add_items(items_, state, eye);
    if (roulette) {
        for (size_t i = 0; i < before_car; ++i) items_[i].alpha *= roulette->shade(); // (its shadow)
        for (size_t i = before_car; i < items_.size(); ++i) items_[i].tint = items_[i].reflection_scale = roulette->shade();
    }
    if (!app_.video().sharp_menu_models) menu_face3d::set_console_size(o, page_part);
    else if (page_scale_ != 1) {
        // A growing page (set_page_scale): the picture made at the size View3D::draw makes it for the face once the page
        // is in (the screen's pixels at the scale its targets are made for), and stretched over the grown face.
        float sx = 1, sy = 1;
        int lw = 0, lh = 0;
        SDL_RendererLogicalPresentation mode;
        SDL_FRect lr;
        if (SDL_GetRenderLogicalPresentation(r2d, &lw, &lh, &mode) && lw > 0 && lh > 0 && SDL_GetRenderLogicalPresentationRect(r2d, &lr))
            sx = lr.w / float(lw), sy = lr.h / float(lh);
        const render::GpuContext& gpu = *app_.gpu();
        const float alloc = std::clamp(std::max(gpu.render_scale(), gpu.render_ceiling()), 0.5f, 1.0f); // (o.repeated: at most 1)
        o.fixed_width = std::max(1, int(std::lround(page_rect.w / page_scale_ * sx * alloc)));
        o.fixed_height = std::max(1, int(std::lround(page_rect.h / page_scale_ * sy * alloc)));
    }
    o.mod_shaders = render::DrawOptions::ShaderMods::MenuCar;
    v3->draw(app_.renderer(), page_rect, view, proj, eye, items_, o);
    m.drawn_car = s.car_code;
    if (m.keep_picture) fading_now_ = true, copy_page_picture();
    else if (m.dissolve > 0) lay_dissolve(m.dissolve);
    if (lay_behind) {
        constexpr float kBehindX = 2.5f, kBehindY = 5.0f * 480 / 448; // (page units)
        const SDL_FRect back{kBehindX * page_rect.w / 640, kBehindY * page_rect.h / 480, float(behind_->w), float(behind_->h)};
        SDL_SetTextureBlendMode(behind_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureAlphaModFloat(behind_, 1 - car_alpha);
        SDL_RenderTexture(r2d, behind_, nullptr, &back);
        // The strips the offset leaves bare along the picture's left and top edges take the copy's edge pixels, so the car
        // does not show there at full strength while it fades in.
        const float bw = float(behind_->w), bh = float(behind_->h);
        const SDL_FRect left_src{0, 0, 1, bh}, left_dst{0, back.y, back.x, bh};
        const SDL_FRect top_src{0, 0, bw, 1}, top_dst{back.x, 0, bw, back.y};
        const SDL_FRect corner_src{0, 0, 1, 1}, corner_dst{0, 0, back.x, back.y};
        SDL_RenderTexture(r2d, behind_, &left_src, &left_dst);
        SDL_RenderTexture(r2d, behind_, &top_src, &top_dst);
        SDL_RenderTexture(r2d, behind_, &corner_src, &corner_dst);
    }
}

} // namespace gt4r
