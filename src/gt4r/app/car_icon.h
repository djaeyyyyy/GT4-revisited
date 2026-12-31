#pragma once

// The disc's small pictures as the app's own pages show them. DiscPicture: a Tex1 picture by its path (the lobby's course
// logo, piece/crs_logo/<course>.img). CarIcon: a car's icon (the Car database, the save editor, the lobby), the disc's
// piece/car_mini/<label>.img, the picture the dealers' and Arcade's car lists show (50 x 30), a mod car's own thumbnail or its
// body car's icon (mod_car_pictures.h). Each keeps the last one drawn.
//
// The disc's larger piece/car_pict pictures are not used: no page of the menus shows them, 81 of them are one picture of
// another car, 5 are blank, and some show the car in another paint than its icon.

#include "gt4r/app/app.h"
#include "gt4r/app/mod_car_pictures.h"

#include "formats/gs_memory.h"
#include "formats/tex1.h"

#include <SDL3/SDL_render.h>

#include <algorithm>
#include <optional>
#include <string>

namespace gt4r {

// Reads a disc Tex1 file's first picture; nullopt when the file is missing, is no Tex1 or does not decode.
inline auto tex1_picture_reader(App& app) {
    return [&app](const std::string& file) -> std::optional<gt3r::Tex1::Image> {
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
}

class DiscPicture {
public:
    // Many course maps and logos use only a corner of a transparent canvas.
    explicit DiscPicture(bool trim = false) : trim_(trim) {}
    DiscPicture(const DiscPicture&) = delete;
    DiscPicture& operator=(const DiscPicture&) = delete;
    ~DiscPicture() {
        if (texture_) SDL_DestroyTexture(texture_);
    }
    // Drawn as large as `box` holds in its own shape, in the box's middle; false when there is no such picture.
    bool draw_in(App& app, const std::string& path, const SDL_FRect& box, float alpha = 1) {
        load(app, path);
        if (!texture_) return false;
        const float lw = float(width_) * source_.w / float(texture_->w);
        const float lh = float(height_) * source_.h / float(texture_->h);
        const float k = std::min(box.w / lw, box.h / lh);
        const float w = k * lw, h = k * lh;
        const SDL_FRect at{box.x + (box.w - w) / 2, box.y + (box.h - h) / 2, w, h};
        SDL_SetTextureAlphaModFloat(texture_, alpha);
        SDL_RenderTexture(app.renderer(), texture_, &source_, &at);
        return true;
    }

protected:
    const bool trim_;
    SDL_FRect source_{};
    std::string path_;
    SDL_Texture* texture_ = nullptr;
    u32 width_ = 0, height_ = 0;

    void load(App& app, const std::string& path) {
        if (path == path_) return;
        path_ = path;
        if (texture_) SDL_DestroyTexture(texture_);
        texture_ = nullptr;
        if (path.empty()) return;
        const auto decode = tex1_picture_reader(app);
        std::optional<gt3r::Tex1::Image> img = decode(path);
        if (!img) img = mod_car_picture(app, path, decode); // a mod car's: its thumbnail, else its body car's icon
        if (!img || !img->width || !img->height) return;
        source_ = {0, 0, float(img->width), float(img->height)};
        if (trim_) {
            u32 x0 = img->width, y0 = img->height, x1 = 0, y1 = 0;
            for (u32 y = 0; y < img->height; ++y) {
                for (u32 x = 0; x < img->width; ++x) {
                    if ((img->rgba[size_t(y) * img->width + x] >> 24) < 10) continue;
                    x0 = std::min(x0, x);
                    y0 = std::min(y0, y);
                    x1 = std::max(x1, x + 1);
                    y1 = std::max(y1, y + 1);
                }
            }
            if (x1 <= x0 || y1 <= y0) return;
            source_ = {float(x0), float(y0), float(x1 - x0), float(y1 - y0)};
        }
        texture_ = SDL_CreateTexture(app.renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(img->width), int(img->height));
        if (!texture_) return;
        SDL_UpdateTexture(texture_, nullptr, img->rgba.data(), int(img->width) * 4);
        SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_BLEND);
        width_ = img->layout_width(), height_ = img->layout_height();
    }
};

class CarIcon : public DiscPicture {
public:
    static constexpr float kHeight = 36; // UI units, the pages' size for it (5:3, 60 wide)

    static std::string path(const std::string& label) { return label.empty() ? "" : "piece/car_mini/" + label + ".img"; }
    // Drawn kHeight tall in its own shape with its top left at (x, y); the width drawn, 0 when there is none.
    float draw(App& app, const std::string& label, float x, float y) {
        const float w = width(app, label);
        if (w > 0) draw_in(app, path(label), {x, y, w, kHeight});
        return w;
    }
    // Its width at kHeight for `label` (loaded), 0 when there is none.
    float width(App& app, const std::string& label) {
        load(app, path(label));
        return texture_ ? kHeight * float(width_) / float(height_) : 0;
    }
};

} // namespace gt4r
