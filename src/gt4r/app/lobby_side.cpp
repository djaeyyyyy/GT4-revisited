// Gran Turismo 4's side of the shared car page (lobby_side.h).

#include "gt4r/app/lobby_side.h"

#include "gt4r/app/mod_car_pictures.h"
#include "gt4r/audio/app_sound.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_liveries.h"
#include "gt4r/race/car_spec.h"
#include "gt4r/race/car_visual.h"
#include "gt4r/race/light_model.h"
#include "gt4r/race/mod_car_body.h"

#include "base/frame_clock.h"
#include "base/log.h"
#include "formats/gs_memory.h"
#include "formats/tex1.h"
#include "render/view3d.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <future>

namespace gt4r {

namespace render = gt3r::render;

void page_sound(App& app, const char* name) {
    if (audio::AppSound* s = app.sound()) s->menu().play(name);
}

// ---- The disc's pictures

DiscPictures::~DiscPictures() { clear(); }

void DiscPictures::clear() {
    for (auto& [path, p] : pictures_)
        if (p.texture) SDL_DestroyTexture(p.texture);
    pictures_.clear();
}

bool DiscPictures::draw(App& app, const std::string& path, const SDL_FRect& dst, float alpha, float bright, bool cover) {
    auto [it, fresh] = pictures_.try_emplace(path);
    Picture& p = it->second;
    if (fresh && app.vfs()) {
        auto decode = [&app](const std::string& file) -> std::optional<gt3r::Tex1::Image> {
            try {
                const std::optional<Bytes> data = app.vfs()->read(file);
                if (!data || !gt3r::Tex1::is_tex1(*data)) return std::nullopt;
                const gt3r::Tex1 set = gt3r::Tex1::parse(*data);
                if (set.textures.empty()) return std::nullopt;
                gt3r::GsMemory gs;
                set.upload(*data, gs);
                return set.decode(gs, 0);
            } catch (const std::exception&) {
                return std::nullopt; // (no picture)
            }
        };
        std::optional<gt3r::Tex1::Image> img = decode(path);
        if (!img && path.rfind("piece/car_mini/", 0) == 0) img = mod_car_picture(app, path, decode);
        // (a picture with nothing on it is none: the American disc's BMW logo)
        if (img && std::none_of(img->rgba.begin(), img->rgba.end(), [](u32 pixel) { return pixel >> 24; })) img.reset();
        if (img && img->width && img->height)
            if (SDL_Texture* t = SDL_CreateTexture(app.renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(img->width), int(img->height))) {
                SDL_UpdateTexture(t, nullptr, img->rgba.data(), int(img->width) * 4);
                SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
                p.texture = t, p.aspect = float(img->layout_width()) / float(std::max(1u, img->layout_height()));
            }
    }
    if (!p.texture || dst.w <= 0 || dst.h <= 0) return false;
    SDL_FRect at = dst, from{0, 0, float(p.texture->w), float(p.texture->h)};
    const float want = dst.w / dst.h;
    if (cover) {
        if (want > p.aspect) from.h *= p.aspect / want, from.y = (float(p.texture->h) - from.h) / 2;
        else from.w *= want / p.aspect, from.x = (float(p.texture->w) - from.w) / 2;
    } else {
        if (want > p.aspect) at.w = dst.h * p.aspect, at.x += (dst.w - at.w) / 2;
        else at.h = dst.w / p.aspect, at.y += (dst.h - at.h) / 2;
    }
    const u8 b = u8(std::clamp(bright, 0.0f, 1.0f) * 255 + 0.5f);
    SDL_SetTextureColorMod(p.texture, b, b, b);
    SDL_SetTextureAlphaModFloat(p.texture, std::clamp(alpha, 0.0f, 1.0f));
    SDL_RenderTexture(app.renderer(), p.texture, &from, &at);
    return true;
}

// ---- The turning car

struct TurningCar::State {
    std::string want, shown, label; // label#paint: asked for, the one drawn; the car drawn
    int rest = 0;
    std::future<std::unique_ptr<race::CarVisual>> loading;
    std::string loading_key;
    std::unique_ptr<race::CarVisual> sending, visual; // built and being sent to the GPU; drawn
    race::CarSpec next_spec, spec;
    std::unique_ptr<render::View3D> view;
    // Keep the whole car in the frame, even on the first preview.
    float yaw = 145, yaw_v = 0;
    int frames = 0;
    u64 ticks = 0;
};

TurningCar::TurningCar() = default;
TurningCar::~TurningCar() = default;

bool TurningCar::draw(App& app, const SDL_FRect& dst, const gt3r::PickerCar& car, int paint) {
    db::SpecDb* db = app.db();
    const std::string& label = car.label;
    if (!app.gpu() || !app.vfs() || !db || label.empty() || dst.w < 8 || dst.h < 8) return false;
    if (!s_) s_ = std::make_unique<State>();
    State& s = *s_;
    const std::string key = label + "#" + std::to_string(paint) + "#" + car.wheel + "#" + std::to_string(app.mods_generation());
    if (key != s.want) {
        s.want = key, s.rest = 0;
        if (label != s.label) s.visual.reset(), s.shown.clear(); // a new car: nothing until it is ready
    }
    // A model built: sent to the GPU a few pieces a picture.
    if (s.loading.valid() && s.loading.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
        try {
            s.sending = s.loading.get();
        } catch (const std::exception& e) {
            LOG_WARN("Online: car %s: %s", label.c_str(), e.what());
            s.shown = s.loading_key; // (not tried again)
        }
    }
    if (s.sending) {
        const Uint64 t0 = SDL_GetTicksNS();
        bool more = true;
        do more = s.sending->upload_one();
        while (more && SDL_GetTicksNS() - t0 < 2000000);
        s.sending->flush_upload();
        if (!more) {
            std::unique_ptr<race::CarVisual> ready = std::move(s.sending);
            if (s.loading_key == s.want) {
                const bool new_car = label != s.label || !s.visual;
                s.visual = std::move(ready), s.spec = s.next_spec, s.shown = s.loading_key, s.label = label;
                race::CarVisual::Shadow sh;
                sh.on = true, sh.light_factor = 0, sh.lift = 0; // (the shadow under the car alone)
                s.visual->set_shadow(sh);
                if (new_car) s.yaw = 145, s.yaw_v = 0, s.frames = 0, s.ticks = gt3r::frame_clock::now_ns();
            }
        }
    }
    // The next one once the choice has rested (scrolling through the strip stays quick), one at a time.
    if (s.shown != s.want && ++s.rest >= (s.visual ? 3 : 8) && !s.loading.valid() && !s.sending) {
        s.loading_key = s.want;
        try {
            const std::vector<db::CarEntry> cars = db->cars();
            const auto e = std::find_if(cars.begin(), cars.end(), [&](const db::CarEntry& c) { return c.label == label; });
            if (e == cars.end()) throw FormatError("no such car in the database");
            s.next_spec = race::read_car_spec(*db, label);
            race::CarVisual::Options o;
            o.reflection_by_draw = true, o.frame_alpha = app.per_pixel_reflections();
            const race::CarPaint cp = race::car_paint(*db, label, u32(std::max(paint, 0)));
            o.paint = cp.paint, o.livery = cp.livery, o.computed = cp.computed;
            std::optional<race::ModCarBody> b = race::mod_car_body(*db, label, true, 0, cp.index);
            race::colour_mod_body(b, cp);
            if (b) o.mod_body = std::make_shared<const race::ModCarBody>(std::move(*b));
            const race::AxleWheels wheels = race::mod_car_wheels(*db, label, car.wheel);
            s.loading = std::async(std::launch::async, [gpu = app.gpu(), vfs = app.vfs(), path = "car/menu/" + e->model, spec = s.next_spec, o, label, wheels]() mutable {
                const std::optional<Bytes> file = vfs->read(path);
                if (!file || !car::CarFile::is_car(*file)) throw FormatError("no showroom model " + path);
                const std::optional<Bytes> pat = vfs->read(path + ".pat");
                const std::optional<Bytes> rim = wheels.front.empty() ? std::nullopt : vfs->read("wheel/menu/" + wheels.front);
                if (rim) o.wheel = *rim; // (a view of the file, which lasts until the model is made)
                const std::optional<Bytes> rear = !wheels.own_rear() || wheels.rear.empty() ? std::nullopt : vfs->read("wheel/menu/" + wheels.rear);
                o.own_rear_wheel = wheels.own_rear();
                if (rear) o.wheel_rear = *rear;
                return race::CarVisual::make_unuploaded(*gpu, *file, pat ? ByteSpan(*pat) : ByteSpan{}, spec, o, label);
            });
        } catch (const std::exception& e) {
            LOG_WARN("Online: car %s: %s", label.c_str(), e.what());
            s.shown = s.want;
        }
    }
    if (!s.visual) return false;
    // 60 Hz steps: v += a / 60, v -= v c / 60, x += v / 60.
    const u64 now = gt3r::frame_clock::now_ns();
    const int steps = std::clamp(int(double(now - s.ticks) / 1e9 * 60.0 + 0.5), 0, 30);
    if (steps > 0) s.ticks = now;
    for (int i = 0; i < steps; ++i) {
        s.yaw_v += -10.0f / 60.0f;
        s.yaw_v -= s.yaw_v * 0.5f / 60.0f;
        s.yaw += s.yaw_v / 60.0f;
        ++s.frames;
    }
    const float fade = std::min(float(s.frames) / 8.0f, 1.0f);
    if (fade <= 0) return false;

    // At rest on the floor at the origin, the front at -z.
    race::CarState state;
    const auto at = [](float x, float y, float z) { return decltype(state.position){x, y, z}; };
    const float ride = (s.spec.ride_height[0] + s.spec.ride_height[1]) / 2;
    state.position = at(0, ride, 0), state.right = at(1, 0, 0), state.up = at(0, 1, 0), state.forward = at(0, 0, -1);
    for (int w = 0; w < 4; ++w) {
        const int axle = w / 2;
        state.wheels[w].center = at((w & 1) ? s.spec.half_track[axle] : -s.spec.half_track[axle], s.spec.tire_radius[axle],
                                    axle == 0 ? -s.spec.wheelbase / 2 : s.spec.wheelbase / 2);
    }
    // Framed by the car's length between the axles and its track (a body is about 1.7 wheelbases long).
    constexpr float kDegrees = 3.14159265f / 180.0f;
    const float hfov = 30.0f * kDegrees, elev = 10.0f * kDegrees, aspect = dst.w / dst.h;
    const float vfov = 2.0f * std::atan(std::tan(hfov * 0.5f) / aspect);
    const float radius = 0.5f * std::hypot(1.7f * s.spec.wheelbase, 2.2f * s.spec.half_track[0]);
    const float fit = std::max(radius / std::tan(hfov * 0.5f), (0.7f + 0.35f * radius) / std::tan(vfov * 0.5f));
    const float dist = std::max(0.5f, fit * 1.05f), yaw = s.yaw * kDegrees;
    const render::Vec3 target{0, 0.55f, 0};
    const render::Vec3 eye = target + render::Vec3{std::sin(yaw) * std::cos(elev), std::sin(elev), std::cos(yaw) * std::cos(elev)} * dist;
    const render::Mat4 view = render::look_at(eye, target, {0, 1, 0}), proj = render::perspective(vfov, aspect, 0.1f, 1000.0f);
    render::DrawOptions o;
    for (float& k : o.clear) k = 0;
    o.composite_alpha = fade, o.sort_blended = true, o.gt3_lighting = true;
    if (!db->prologue()) race::use_gt4_light_model(o);
    std::vector<render::DrawItem> items;
    s.visual->add_shadow_items(items, state);
    s.visual->add_items(items, state, eye);
    if (!s.view) s.view = std::make_unique<render::View3D>(*app.gpu());
    s.view->draw(app.renderer(), dst, view, proj, eye, items, o);
    SDL_FlushRenderer(app.renderer());
    return true;
}

// ---- The pages' side

void LobbySide::sound(const char* name) { page_sound(app_, name); }

std::vector<gt3r::PaintInfo> LobbySide::paints(const gt3r::PickerCar& c) {
    std::vector<gt3r::PaintInfo> out;
    if (cars_)
        for (const CarCatalog::Paint& p : cars_->paints(c.label)) out.push_back({u32(p.rgb[0]) | u32(p.rgb[1]) << 8 | u32(p.rgb[2]) << 16, p.name});
    if (out.empty()) out.push_back({0x808080, ""});
    // The catalog numbers unnamed colors. Avoid a second number next to
    // the lobby counter and give the lone finish a useful label.
    for (size_t i = 0; i < out.size(); ++i)
        if (out[i].name == "Color " + std::to_string(i + 1))
            out[i].name = out.size() == 1 ? "Fixed finish" : "";
    if (c.garage >= 0) return {out[size_t(std::clamp(c.paint, 0, int(out.size()) - 1))]}; // (its own)
    return out;
}

bool LobbySide::car_icon(const gt3r::PickerCar& c, const SDL_FRect& dst, float alpha, float bright) {
    return pictures_.draw(app_, "piece/car_mini/" + c.label + ".img", dst, alpha, bright);
}

std::vector<std::pair<std::string, std::string>> LobbySide::specs(const gt3r::PickerCar& c) {
    std::vector<std::pair<std::string, std::string>> out;
    if (const CarCatalog::Car* car = cars_ ? cars_->find(c.label) : nullptr; car && car->year) out.emplace_back("Year", std::to_string(car->year));
    if (facts)
        for (auto& f : facts(c)) out.push_back(std::move(f));
    if (c.garage >= 0) out.emplace_back("Setup", "garage parts and settings");
    else if (c.mod) out.emplace_back("Mod car", "others are offered it");
    return out;
}

bool LobbySide::maker_logo(const std::string& maker, const SDL_FRect& dst, float alpha) {
    if (!cars_) return false;
    for (const CarCatalog::Car& c : cars_->cars())
        if (c.maker == maker && !c.maker_key.empty())
            return pictures_.draw(app_, "piece/tuner_logo/" + c.maker_key + ".img", dst, alpha) ||
                   pictures_.draw(app_, "piece/tuner_logo2/" + c.maker_key + ".img", dst, alpha); // (the country page's button)
    return false;
}

void LobbySide::draw_card(const SDL_FRect& dst, const gt3r::PickerCar& c, int paint) {
    if (!card_car_.draw(app_, dst, c, c.garage >= 0 ? c.paint : paint)) car_icon(c, dst);
}

} // namespace gt4r
