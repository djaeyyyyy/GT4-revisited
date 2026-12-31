#pragma once

// The loading page between two menu projects (the program's LoadingPS2 in its "black" mode,
// docs/formats/menu.md "The loading page"): black fades in over the last page in 1 s; then the
// GT stripes or the GT logo (advertise/gtloading.img, one of the two at random) and the spinning
// tachometer (a picture of the program, 0x68C080) fade in over 1 s; at the end the whole page
// fades out in 0.25 s over the next project. Before a race ("capture", set by the scripts): the
// last page is held as it was, the tachometer fading in over it; at its end it fades out over
// the race's menus in 0.25 s (take_picture, App::fade_out_picture).

#include "base/log.h"
#include "disc/core_image.h"
#include "formats/gs_memory.h"
#include "formats/pcsx2_textures.h"
#include "formats/tex1.h"
#include "gt4r/app/app.h"
#include "gt4r/app/loading_timing.h"
#include "gt4r/disc/disc.h"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <utility>
#include <optional>

namespace gt4r {

class MenuLoading {
public:
    explicit MenuLoading(App& app) : app_(app) {}
    // The style (the setting), taken when a page begins.
    void set_quick(bool quick) { timing_.quick = quick; }
    ~MenuLoading() {
        for (SDL_Texture* t : {logo_, stripes_, tacho_, kept_})
            if (t) SDL_DestroyTexture(t);
    }

    // The page shown from now; `pick` chooses the picture (the program's random bit, 0x579358).
    void begin(unsigned pick) {
        load();
        drawn_ = 0;
        t_ = 0, ending_ = -1, stripes_pick_ = (pick & 1) != 0, angle_ = 0;
        active_ = true, capture_ = false;
    }
    // The capture mode (0x104B68): the picture drawn last is kept.
    void begin_capture() {
        load();
        drawn_ = 0;
        t_ = 0, ending_ = -1, angle_ = 0;
        active_ = capture_ = true;
    }
    // The pages' picture, kept for the capture (the menus close their pages when they end: called on each picture from the
    // scripts' asking for the mode on).
    void keep(SDL_Texture* page) {
        SDL_Renderer* r = app_.renderer();
        if (kept_ && (kept_->w != page->w || kept_->h != page->h)) drop_kept();
        if (!kept_ && !(kept_ = SDL_CreateTexture(r, SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_TARGET, page->w, page->h))) return;
        SDL_Texture* before = SDL_GetRenderTarget(r);
        SDL_SetRenderTarget(r, kept_);
        SDL_SetTextureBlendMode(page, SDL_BLENDMODE_NONE);
        SDL_RenderTexture(r, page, nullptr, nullptr);
        SDL_SetRenderTarget(r, before);
        SDL_SetTextureBlendMode(kept_, SDL_BLENDMODE_NONE);
    }
    // The race takes the screen: the page stops here; its picture goes on fading out (take_picture).
    void stop() {
        active_ = capture_ = false;
        drop_kept();
    }
    // The capture's picture as it is now, the tachometer drawn into it, given to the caller (null without one): the page fades
    // out over what comes next in 0.25 s (LoadingConfigPS2Capture::vf2 0x104A60: its fader set to -0.25, stepped by 0x10AE40).
    SDL_Texture* take_picture() {
        if (!capture_ || !kept_) return nullptr;
        SDL_Renderer* r = app_.renderer();
        const float a = timing_.capture_tacho(t_);
        if (tacho_ && a > 0) {
            SDL_Texture* before = SDL_GetRenderTarget(r);
            SDL_SetRenderTarget(r, kept_);
            const float sx = float(kept_->w) / 640, sy = float(kept_->h) / 480, k = 480.0f / 448.0f;
            SDL_SetTextureBlendMode(tacho_, SDL_BLENDMODE_BLEND);
            SDL_SetTextureColorMod(tacho_, 130, 130, 150);
            SDL_SetTextureAlphaMod(tacho_, u8(a * 255));
            const SDL_FRect dst{288 * sx, 309 * k * sy, 64 * sx, 64 * k * sy};
            SDL_RenderTextureRotated(r, tacho_, nullptr, &dst, angle_, nullptr, SDL_FLIP_NONE);
            SDL_SetRenderTarget(r, before);
        }
        return std::exchange(kept_, nullptr);
    }
    bool active() const { return active_; }
    // True once the black is whole: the next project may start under it.
    // (The capture: in the original style once the tachometer is whole, in the quick style once the page is drawn. ❓ The
    // original's shows when the race's loader is under way and stays while the disc loads; ours is read at once after it.)
    bool covered() const { return active_ && (capture_ ? timing_.capture_ready(t_, drawn_) : t_ >= timing_.cover()); }
    // The next project has started: the page holds a moment (❓ the original holds it while the
    // disc loads; ours loads at once) and fades out.
    void end() {
        if (ending_ < 0) ending_ = timing_.ends_at(t_);
    }
    // `dt` seconds of the menus.
    void step(float dt) {
        if (!active_) return;
        t_ += dt;
        angle_ = std::fmod(angle_ + 720.0f * dt, 360.0f); // two turns a second (0x104150)
        if (loading::Timing::gone(t_, ending_)) active_ = false, LOG_INFO("Loading page (%s): %.2f s", timing_.quick ? "quick" : "original", double(t_));
    }

    // Over the page's 640 x 480 at (x, 0), `scale` screen pixels a page unit.
    void draw(float x, float scale) {
        if (!active_) return;
        SDL_Renderer* r = app_.renderer();
        if (capture_) return draw_capture(x, scale);
        const float out = loading::Timing::out(t_, ending_);
        const float black = timing_.black(t_) * out;
        const float picture = timing_.picture(t_) * out;
        SDL_SetRenderDrawBlendMode(r, SDL_BLENDMODE_BLEND);
        SDL_SetRenderDrawColor(r, 0, 0, 0, u8(black * 255));
        const SDL_FRect whole{x, 0, 640 * scale, 480 * scale};
        SDL_RenderFillRect(r, &whole);
        if (picture <= 0) return;
        // Places on the 640 x 448 frame buffer, shown over 480 lines.
        const float k = 480.0f / 448.0f;
        auto quad = [&](SDL_Texture* t, float x0, float y0, float x1, float y1, double angle, SDL_Color c) {
            if (!t) return;
            SDL_SetTextureBlendMode(t, SDL_BLENDMODE_BLEND);
            SDL_SetTextureColorMod(t, c.r, c.g, c.b);
            SDL_SetTextureAlphaMod(t, u8(picture * 255));
            const SDL_FRect dst{x + x0 * scale, y0 * k * scale, (x1 - x0) * scale, (y1 - y0) * k * scale};
            SDL_RenderTextureRotated(r, t, nullptr, &dst, angle, nullptr, SDL_FLIP_NONE);
        };
        if (stripes_pick_) quad(stripes_, 240, 176, 400, 256, 0, {255, 255, 255, 255});
        else quad(logo_, 220, 168, 412, 264, 0, {255, 255, 255, 255});
        // The tachometer's light picture (tex 1: the needle and its trail), (130, 130, 150),
        // turning clockwise about (320, 341).
        quad(tacho_, 288, 309, 352, 373, angle_, {130, 130, 150, 255});
    }

private:
    void drop_kept() {
        if (kept_) SDL_DestroyTexture(kept_), kept_ = nullptr;
    }
    void draw_capture(float x, float scale) {
        SDL_Renderer* r = app_.renderer();
        const SDL_FRect whole{x, 0, 640 * scale, 480 * scale};
        if (kept_) SDL_RenderTexture(r, kept_, nullptr, &whole);
        ++drawn_;
        const float a = timing_.capture_tacho(t_);
        if (!tacho_ || a <= 0) return;
        const float k = 480.0f / 448.0f;
        SDL_SetTextureBlendMode(tacho_, SDL_BLENDMODE_BLEND);
        SDL_SetTextureColorMod(tacho_, 130, 130, 150);
        SDL_SetTextureAlphaMod(tacho_, u8(a * 255));
        const SDL_FRect dst{x + 288 * scale, 309 * k * scale, 64 * scale, 64 * k * scale};
        SDL_RenderTextureRotated(r, tacho_, nullptr, &dst, angle_, nullptr, SDL_FLIP_NONE);
    }
    SDL_Texture* texture(const gt3r::Tex1::Image& img) {
        if (!img.width || !img.height) return nullptr;
        SDL_Texture* t = SDL_CreateTexture(app_.renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(img.width), int(img.height));
        if (t) SDL_UpdateTexture(t, nullptr, img.rgba.data(), int(img.width * 4)), SDL_SetTextureScaleMode(t, SDL_SCALEMODE_LINEAR);
        return t;
    }
    std::optional<gt3r::Tex1::Image> decode(ByteSpan data, size_t index) {
        if (!gt3r::Tex1::is_tex1(data)) return std::nullopt;
        const gt3r::Tex1 set = gt3r::Tex1::parse(data);
        if (set.textures.size() <= index) return std::nullopt;
        gt3r::GsMemory gs;
        set.upload(data, gs);
        if (auto replacement = gt3r::texture_pack::pcsx2_ui_picture(set, gs, index)) return replacement; // (drawn in the same boxes)
        return set.decode(gs, index);
    }
    void load() {
        if (tried_) return;
        tried_ = true;
        try {
            if (const std::optional<Bytes> f = app_.vfs()->read("advertise/gtloading.img")) {
                if (auto img = decode(*f, 0)) logo_ = texture(*img);
                if (auto img = decode(*f, 1)) stripes_ = texture(*img);
            }
            // The program's own picture of the tachometer: the one Tex1 in the program's data (Gran Turismo 4 US 0x68C080,
            // Japan's SCPS-17001 0x682A00, Korea's SCKA-30001 0x68C000; Europe's at v1.01's place).
            if (Disc* disc = app_.disc()) {
                const std::shared_ptr<const gt3r::CoreImage> image = disc->program_image();
                const ByteSpan program(image->program);
                static constexpr u8 kMagic[4] = {'T', 'e', 'x', '1'};
                const auto at = std::search(program.begin(), program.end(), std::begin(kMagic), std::end(kMagic));
                if (at != program.end() && size_t(program.end() - at) > 0x40 && std::search(at + 4, program.end(), std::begin(kMagic), std::end(kMagic)) == program.end())
                    if (auto img = decode(program.subspan(size_t(at - program.begin())), 1)) tacho_ = texture(*img);
            }
        } catch (const std::exception& e) {
            LOG_WARN("Loading page: %s", e.what());
        }
    }

    bool capture_ = false;
    loading::Timing timing_;
    int drawn_ = 0; // frames of the capture shown
    SDL_Texture* kept_ = nullptr; // the picture the capture holds
    App& app_;
    bool tried_ = false, active_ = false, stripes_pick_ = true;
    float t_ = 0, ending_ = -1, angle_ = 0;
    SDL_Texture *logo_ = nullptr, *stripes_ = nullptr, *tacho_ = nullptr;
};

} // namespace gt4r
