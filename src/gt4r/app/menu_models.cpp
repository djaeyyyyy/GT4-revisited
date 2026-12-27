#include "gt4r/app/menu_models.h"

#include "base/log.h"
#include "gt4r/app/app.h"
#include "gt4r/app/menu_image_key.h"
#include "gt4r/app/menu_face3d.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/menu/runtime.h"
#include "render/gpu_context.h"
#if GT3R_GLES
#include "render/gpu_gles.h"
#endif

#include <cmath>
#include <cstring>
#include <type_traits>

namespace gt4r {

namespace render = gt3r::render;
using menu_face3d::kDeg;

bool MenuModels::PictureKey::operator==(const PictureKey& o) const {
    static_assert(std::is_trivially_copyable_v<render::Mat4> && std::is_trivially_copyable_v<render::Vec3>);
    return model == o.model && env == o.env && width == o.width && height == o.height && msaa == o.msaa &&
           !std::memcmp(&placed, &o.placed, sizeof placed) && !std::memcmp(&view, &o.view, sizeof view) &&
           !std::memcmp(&proj, &o.proj, sizeof proj) && !std::memcmp(&eye, &o.eye, sizeof eye) &&
           !std::memcmp(light, o.light, sizeof light);
}

bool MenuModels::PictureKey::same_scene(const PictureKey& o) const {
    return model == o.model && env == o.env && msaa == o.msaa && !std::memcmp(&placed, &o.placed, sizeof placed) &&
           !std::memcmp(&view, &o.view, sizeof view) && !std::memcmp(&eye, &o.eye, sizeof eye) && !std::memcmp(light, o.light, sizeof light);
}

MenuModels::PictureKey MenuModels::key_of(const render::Mat4& view, const render::Mat4& proj, const render::Vec3& eye, const render::DrawOptions& o,
                                          int width, int height) const {
    PictureKey key;
    key.model = items_.front().model, key.env = o.env_sphere;
    key.placed = items_.front().transform, key.view = view, key.proj = proj, key.eye = eye;
    float* l = key.light;
    for (int i = 0; i < 3; ++i) *l++ = o.light_ambient[i], *l++ = o.light_diffuse[i], *l++ = o.light_specular[i];
    *l++ = o.light_dir.x, *l++ = o.light_dir.y, *l++ = o.light_dir.z;
    for (int k = 0; k < 3; ++k)
        for (int i = 0; i < 3; ++i) *l++ = o.fill_dir[k][i], *l++ = o.fill_diffuse[k][i], *l++ = o.fill_specular[k][i];
    *l++ = float(o.fill_count);
    key.width = width, key.height = height, key.msaa = app_.gpu()->msaa();
    return key;
}

void MenuModels::keep_spare_view(const menu::LiveWidget* face, SDL_Point shown) {
    const auto it = views_.find(face);
    if (it == views_.end()) return;
    if (it->second) {
        if (spare_views_.size() >= kSpareViews) spare_views_.erase(spare_views_.begin()); // (the oldest)
        spare_views_.push_back({std::move(it->second), shown});
    }
    views_.erase(it);
}

void MenuModels::keep_spare(Picture& p) {
    if (!p.valid) return release(p);
    if (spare_.size() >= kSparePictures) release(spare_.front().picture), spare_.erase(spare_.begin()); // (the oldest)
    spare_.push_back({p, 0});
    p = Picture{};
}

MenuModels::MenuModels(App& app) : app_(app) {
    if (app.gpu()) view_ = std::make_unique<render::View3D>(*app.gpu());
}

void MenuModels::flush_batch() {
    if (batch_cmd_) {
        SDL_SubmitGPUCommandBuffer(batch_cmd_);
        batch_cmd_ = nullptr;
    }
}

MenuModels::~MenuModels() {
    flush_batch();
    for (auto& [w, f] : faces_) release(f.picture);
    for (Spare& s : spare_) release(s.picture);
    models_.clear();
    views_.clear(), spare_views_.clear();
    picture_views_.clear();
    view_.reset();
    if (app_.gpu())
        for (auto& [k, t] : env_)
            if (t) app_.gpu()->release_texture(t);
}

void MenuModels::release(Picture& p) {
    if (p.texture) SDL_DestroyTexture(p.texture);
    if (p.gpu && app_.gpu()) SDL_ReleaseGPUTexture(app_.gpu()->device(), p.gpu);
    p = Picture{};
}

void MenuModels::release_pictures() {
    flush_batch();
    for (auto& [w, f] : faces_) release(f.picture);
    for (Spare& s : spare_) release(s.picture);
    faces_.clear(), spare_.clear();
    views_.clear(), spare_views_.clear();
    picture_views_.clear();
}

void MenuModels::begin_frame() {
    ++shown_;
    for (auto& [w, f] : faces_) f.seen = false;
}

void MenuModels::end_frame() {
    flush_batch();
    for (auto it = faces_.begin(); it != faces_.end();)
        if (it->second.widget.expired() || (!it->second.seen && ++it->second.unseen > kUnseenPictures))
            keep_spare(it->second.picture), keep_spare_view(it->first, it->second.shown), it = faces_.erase(it);
        else if (it->second.seen) it->second.unseen = 0, ++it;
        else ++it;
    for (auto it = spare_.begin(); it != spare_.end();)
        if (++it->idle > kSpareFor) release(it->picture), it = spare_.erase(it);
        else ++it;
    // The views of picture sizes no face has drawn at for a while (another page, the window
    // resized) go with their targets.
    for (auto it = picture_views_.begin(); it != picture_views_.end();) {
        if (it->second.used) it->second.used = false, it->second.idle = 0;
        if (++it->second.idle > 300) it = picture_views_.erase(it);
        else ++it;
    }
}

const render::GpuModel* MenuModels::model(menu::Project* project, const std::string& page, const menu::ModelFaceSettings& s) {
    const std::string key = (s.from_disk ? std::string() : page) + "|" + s.model_set_path;
    if (const auto it = models_.find(key); it != models_.end()) return it->second.get();
    std::unique_ptr<render::GpuModel>& m = models_[key];
    try {
        // From the page's picture packs by the entry's name, or (model_set_from_disk) the disc.
        std::optional<Bytes> file;
        if (s.from_disk) {
            std::string path = s.model_set_path;
            while (!path.empty() && path[0] == '/') path.erase(0, 1);
            file = app_.vfs()->read(path);
        } else if (project)
            file = project->entry(page, s.model_set_path);
        if (!file) throw FormatError("not found");
        // A model's reflection passes look up the set's own pictures by the normal in view (the prize
        // pages' pouch and cups), added to what is drawn.
        gt3r::gtm1::Options mo;
        mo.static_env_maps = true;
        const gt3r::scene::Model built = mdls::build_model(*file, mo, mdls::Scene{}, s.model_set_path);
        m = std::make_unique<render::GpuModel>(*app_.gpu(), built);
    } catch (const std::exception& e) {
        LOG_WARN("Menu model %s: %s", s.model_set_path.c_str(), e.what());
    }
    return m.get();
}

float MenuModels::model_radius(const render::GpuModel& m) {
    const auto [it, added] = radii_.try_emplace(&m, 0.0f);
    if (!added) return it->second;
    // Each mesh's sphere placed by its transform (its radius by the transform's largest scale),
    // then the farthest of them from the model's origin, about which the face turns it.
    float r = 0;
    for (const render::GpuModel::MeshInfo& mesh : m.meshes()) {
        const render::Mat4& t = mesh.transform;
        float scale = 0;
        for (int col = 0; col < 3; ++col)
            scale = std::max(scale, render::length({t.at(0, col), t.at(1, col), t.at(2, col)}));
        r = std::max(r, render::length(t.transform_point(mesh.center)) + mesh.radius * scale);
    }
    return it->second = r;
}

SDL_GPUTexture* MenuModels::env_texture(menu::Project* project, const std::string& page, const std::string& path) {
    const gt3r::Tex1::Image* img = project && !path.empty() ? project->image(page, path, true) : nullptr;
    if (!img || !img->width || !img->height) return nullptr;
    SDL_GPUTexture*& t = env_[image_key(*img)];
    if (!t) {
        render::Uploader up(app_.gpu()->device());
        t = up.texture_rgba(img->width, img->height, reinterpret_cast<const u32*>(img->rgba.data()), false);
        up.submit();
    }
    return t;
}

bool MenuModels::draw_kept(Face& f, const SDL_FRect& shown, const SDL_FRect& src, int width, int height, const render::Mat4& view, const render::Mat4& proj,
                           const render::Vec3& eye, const render::DrawOptions& o, float opacity) {
#if GT3R_GLES
    if (render::gles::active()) return false; // (the OpenGL ES device draws each face through its view, as before)
#endif
    render::GpuContext& gpu = *app_.gpu();
    Picture& p = f.picture;
    if (p.gpu && (p.width != width || p.height != height)) flush_batch(), release(p);
    if (!p.gpu) {
        SDL_GPUTextureCreateInfo ti{};
        ti.type = SDL_GPU_TEXTURETYPE_2D;
        ti.format = render::GpuContext::kColorFormat;
        ti.usage = SDL_GPU_TEXTUREUSAGE_COLOR_TARGET | SDL_GPU_TEXTUREUSAGE_SAMPLER;
        ti.width = u32(width), ti.height = u32(height);
        ti.layer_count_or_depth = 1;
        ti.num_levels = 1;
        ti.sample_count = SDL_GPU_SAMPLECOUNT_1;
        p.gpu = SDL_CreateGPUTexture(gpu.device(), &ti);
        if (p.gpu) p.texture = render::wrap_texture(app_.renderer(), p.gpu, width, height);
        if (!p.gpu || !p.texture) {
            release(p);
            return false;
        }
        p.width = width, p.height = height;
    }

    const PictureKey key = key_of(view, proj, eye, o, width, height);
    if (!p.valid || !(key == p.key)) {
        PictureView& pv = picture_views_[{width, height}];
        if (!pv.view) pv.view = std::make_unique<render::View3D>(gpu);
        pv.used = true;
        p.valid = false;
        if (!batch_cmd_) batch_cmd_ = SDL_AcquireGPUCommandBuffer(gpu.device());
        if (!pv.view->draw_to(p.gpu, width, height, view, proj, eye, items_, o, batch_cmd_)) return false;
        p.key = key, p.valid = true;
    }
    // As View3D lays its picture over the page: a transparent clear, so blended, at the face's opacity.
    SDL_SetTextureBlendMode(p.texture, SDL_BLENDMODE_BLEND);
    SDL_SetTextureAlphaModFloat(p.texture, std::clamp(opacity, 0.0f, 1.0f));
    SDL_RenderTexture(app_.renderer(), p.texture, &src, &shown);
    return true;
}

void MenuModels::draw(const menu::LiveWidget& face, menu::Project* project, const std::string& page, const menu::Rect& at, const SDL_FRect& dst, float opacity) {
    if (!view_) return;
    const menu::ModelFaceSettings s = menu::model_face_settings(face.data);
    if (s.model_set_path.empty()) return;
    const render::GpuModel* m = model(project, page, s);
    if (!m) return;

    Face& f = faces_[&face];
    f.widget = const_cast<menu::LiveWidget&>(face).weak_from_this();
    f.seen = true;
    // The rotation the runtime turned it to (before its first step, the layout's).
    const float* turn = face.model_turn.path == s.model_set_path ? face.model_turn.rotate : s.rotate;

    // The program draws over the whole page; here a part of it three times the face's size
    // around it (a face's model stays near its rectangle), so many small faces stay cheap.
    const menu::Rect around{at.x - at.w, at.y - at.h, at.w * 3, at.h * 3};
    const float x0 = std::max(around.x, 0.0f), y0 = std::max(around.y, 0.0f);
    const menu::Rect part{x0, y0, std::min(around.x + around.w, 640.0f) - x0, std::min(around.y + around.h, 480.0f) - y0};
    if (part.w <= 0 || part.h <= 0) return;
    const menu::FaceView& v = s.view;
    const render::Mat4 view = menu_face3d::view_of(v);
    const render::Vec3 eye{v.camera_trans[0], v.camera_trans[1], v.camera_trans[2]};
    // Model = T(translate) Rz Rx Ry (0x21AB38).
    const render::Mat4 placed = render::translate({s.translate[0], s.translate[1], s.translate[2]}) * render::rotate_z(turn[2] * kDeg) *
                                render::rotate_x(turn[0] * kDeg) * render::rotate_y(turn[1] * kDeg);
    render::DrawOptions o;
    for (float& k : o.clear) k = 0;
    o.composite_alpha = std::clamp(opacity, 0.0f, 1.0f);
    o.sort_blended = true;
    o.lod = 0;
    menu_face3d::light(v, o);
    if (SDL_GPUTexture* env = env_texture(project, page, s.env_image_path)) o.env_sphere = env, o.reflection_strength = 1.0f;
    items_.clear();
    items_.push_back({m, placed, 0});
    items_.back().sphere_map = true;

    // A kept picture covers only where the model can be: the square around the sphere that holds
    // it however it is turned (about its pivot), seen from the face's camera, as page units from
    // the face's corner. That part stays the same while the model turns and while the face moves
    // over the page (the projection is centred on the face), so the picture is drawn again only
    // when what it shows changes; and it is small, where the face's part of the page is large.
    if (at.w > 0 && at.h > 0 && dst.w > 0 && dst.h > 0) {
        const float r = model_radius(*m);
        const render::Vec3 c = view.transform_point({s.translate[0], s.translate[1], s.translate[2]});
        const menu::FaceProjection fp = menu::FaceProjection::of(v.view_angle, menu::Rect{0, 0, at.w, at.h});
        // The sphere's outline across and up: the tangents of the centre's angle less and more the
        // half angle the sphere fills, each in the plane of that axis and the view's.
        const float depth = -c.z;
        auto outline = [&](float across, float& lo, float& hi) {
            const float d = std::sqrt(across * across + depth * depth), a = std::atan2(across, depth);
            if (d <= r) return false;
            const float half = std::asin(r / d);
            if (a - half <= -1.55f || a + half >= 1.55f) return false;
            lo = std::tan(a - half), hi = std::tan(a + half);
            return true;
        };
        float tx_lo = 0, tx_hi = 0, ty_lo = 0, ty_hi = 0;
        if (r > 0 && depth - r > v.near && outline(c.x, tx_lo, tx_hi) && outline(c.y, ty_lo, ty_hi)) {
            const float x_lo = fp.cx + fp.fx * tx_lo, x_hi = fp.cx + fp.fx * tx_hi;
            const float y_lo = fp.cy - fp.fy * ty_hi, y_hi = fp.cy - fp.fy * ty_lo;
            // Pixels a page unit: the console's (640 x 448 for the page) or, with sharp menu
            // models, the screen's (at the 3D's render scale, as a view sizes a repeated picture).
            const bool sharp = app_.video().sharp_menu_models;
            float kx = menu_face3d::kConsolePixels.x, ky = menu_face3d::kConsolePixels.y;
            if (sharp) {
                float sx = 1, sy = 1;
                int lw = 0, lh = 0;
                SDL_RendererLogicalPresentation mode;
                SDL_FRect lr;
                if (SDL_GetRenderLogicalPresentation(app_.renderer(), &lw, &lh, &mode) && lw > 0 && lh > 0 &&
                    SDL_GetRenderLogicalPresentationRect(app_.renderer(), &lr))
                    sx = lr.w / float(lw), sy = lr.h / float(lh);
                // A picture first made during a cross transition stays at the size it will have
                // when the page settles, just like a model drawn through its own view below.
                const float scale = std::min(app_.gpu()->render_scale(), 1.0f) / page_scale_;
                kx = dst.w / at.w * sx * scale, ky = dst.h / at.h * sy * scale;
            }
            // Keep a nearby size as a face grows or shrinks, within the same resolution setting.
            const auto fits = [&](const Picture& p) {
                return p.sharp == sharp && p.kx >= kx / 2 && p.kx <= kx * 2 && p.ky >= ky / 2 && p.ky <= ky * 2;
            };
            // A new face (its page opened again): a spare picture of the same model seen the same way.
            if (!f.picture.gpu && !spare_.empty()) {
                const PictureKey scene = key_of(view, {}, eye, o, 0, 0);
                for (auto it = spare_.begin(); it != spare_.end(); ++it) {
                    const Picture& s = it->picture;
                    if (fits(s) && s.key.same_scene(scene)) {
                        f.picture = s, spare_.erase(it);
                        break;
                    }
                }
            }
            const Picture& had = f.picture;
            if (had.valid && fits(had)) kx = had.kx, ky = had.ky;
            // A pixel's margin; sizes rounded up to 32 pixels (a few sizes, so a few views),
            // the part grown to match about its middle.
            constexpr int kStep = 32;
            const int width = std::max(kStep, (int(std::ceil((x_hi - x_lo) * kx)) + 2 + kStep - 1) / kStep * kStep);
            const int height = std::max(kStep, (int(std::ceil((y_hi - y_lo) * ky)) + 2 + kStep - 1) / kStep * kStep);
            const float mx = (x_lo + x_hi) / 2, my = (y_lo + y_hi) / 2, hw = float(width) / kx / 2, hh = float(height) / ky / 2;
            const menu::Rect drawn{mx - hw, my - hh, hw * 2, hh * 2}; // (from the face's corner)
            const render::Mat4 proj = menu_face3d::projection_of(v, menu::Rect{0, 0, at.w, at.h}, drawn);
            // What of it lies on the page, as a part of the picture.
            const float ax = at.x + drawn.x, ay = at.y + drawn.y;
            const float vx0 = std::max(ax, 0.0f), vy0 = std::max(ay, 0.0f);
            const float vx1 = std::min(ax + drawn.w, 640.0f), vy1 = std::min(ay + drawn.h, 480.0f);
            if (vx1 <= vx0 || vy1 <= vy0) return; // (off the page)
            const menu::Rect on_page{vx0, vy0, vx1 - vx0, vy1 - vy0};
            const SDL_FRect src{(vx0 - ax) * kx, (vy0 - ay) * ky, on_page.w * kx, on_page.h * ky};
            if (draw_kept(f, menu_face3d::on_screen(on_page, at, dst), src, width, height, view, proj, eye, o, opacity)) {
                f.picture.sharp = sharp;
                f.picture.kx = kx, f.picture.ky = ky;
                return;
            }
        }
    }

    release(f.picture);
    const render::Mat4 proj = menu_face3d::projection_of(v, at, part);
    const SDL_FRect shown = menu_face3d::on_screen(part, at, dst);
    // A supersampled picture (render scale above 100%) is not kept once for each draw: the face's
    // view, drawn once in the shown picture, takes the render scale; drawn again in it (the page
    // drawn twice), the shared view at 100% (DrawOptions::repeated). While a transition grows the
    // page (set_page_scale), the shared view too, so the face's own view keeps the targets it has
    // once the page is in.
    std::unique_ptr<render::View3D>& own = views_[&face];
    const SDL_Point size{int(std::lround(shown.w / page_scale_)), int(std::lround(shown.h / page_scale_))}; // (once the page is in)
    if (!own && !spare_views_.empty()) {
        // (A spare view that drew at this size, else the last let go.)
        auto pick = spare_views_.end() - 1;
        for (auto it = spare_views_.begin(); it != spare_views_.end(); ++it)
            if (it->shown.x == size.x && it->shown.y == size.y) pick = it;
        own = std::move(pick->view), spare_views_.erase(pick);
    }
    if (!own) own = std::make_unique<render::View3D>(*app_.gpu());
    f.shown = size;
    render::View3D* v3 = own.get();
    if (f.drawn == shown_ || page_scale_ != 1) v3 = view_.get(), o.repeated = true;
    f.drawn = shown_;
    if (!app_.video().sharp_menu_models) menu_face3d::set_console_size(o, part);
    else if (page_scale_ != 1) { // (the shared view: o.repeated)
        // A growing page (set_page_scale): the picture made at the size View3D::draw makes it for the face once the page
        // is in (the screen's pixels at the scale its targets are made for), and stretched over the grown face.
        float sx = 1, sy = 1;
        int lw = 0, lh = 0;
        SDL_RendererLogicalPresentation mode;
        SDL_FRect lr;
        if (SDL_GetRenderLogicalPresentation(app_.renderer(), &lw, &lh, &mode) && lw > 0 && lh > 0 && SDL_GetRenderLogicalPresentationRect(app_.renderer(), &lr))
            sx = lr.w / float(lw), sy = lr.h / float(lh);
        const render::GpuContext& gpu = *app_.gpu();
        const float alloc = std::clamp(std::max(gpu.render_scale(), gpu.render_ceiling()), 0.5f, 1.0f); // (o.repeated: at most 1)
        o.fixed_width = std::max(1, int(std::lround(shown.w / page_scale_ * sx * alloc)));
        o.fixed_height = std::max(1, int(std::lround(shown.h / page_scale_ * sy * alloc)));
    }
    v3->draw(app_.renderer(), shown, view, proj, eye, items_, o);
}

} // namespace gt4r
