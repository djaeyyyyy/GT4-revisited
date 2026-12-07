#pragma once

// A car's icon as the app's pages show it (the Car database, the save editor): the disc's piece/car_mini/<label>.img, the
// picture the dealers' and Arcade's car lists show (50 x 30), a mod car's own thumbnail or its body car's icon
// (mod_car_pictures.h). The last one drawn is kept.
//
// The disc's larger piece/car_pict pictures are not used: no page of the menus shows them, 81 of them are one picture of
// another car, 5 are blank, and some show the car in another paint than its icon.

#include "gt4r/app/app.h"
#include "gt4r/app/mod_car_pictures.h"

#include "formats/gs_memory.h"
#include "formats/tex1.h"

#include <SDL3/SDL_render.h>

#include <optional>
#include <string>

namespace gt4r {

class CarIcon {
public:
    static constexpr float kHeight = 36; // UI units, the pages' size for it (5:3, 60 wide)

    CarIcon() = default;
    CarIcon(const CarIcon&) = delete;
    CarIcon& operator=(const CarIcon&) = delete;
    ~CarIcon() {
        if (texture_) SDL_DestroyTexture(texture_);
    }
    // Drawn kHeight tall in its own shape with its top left at (x, y); the width drawn, 0 when there is none.
    float draw(App& app, const std::string& label, float x, float y) {
        if (label != label_) load(app, label);
        if (!texture_) return 0;
        const float w = width();
        const SDL_FRect at{x, y, w, kHeight};
        SDL_RenderTexture(app.renderer(), texture_, nullptr, &at);
        return w;
    }
    // Its width at kHeight for `label` (loaded), 0 when there is none.
    float width(App& app, const std::string& label) {
        if (label != label_) load(app, label);
        return texture_ ? width() : 0;
    }

private:
    std::string label_;
    SDL_Texture* texture_ = nullptr;
    u32 width_ = 0, height_ = 0;

    float width() const { return kHeight * float(width_) / float(height_); }
    void load(App& app, const std::string& label) {
        label_ = label;
        if (texture_) SDL_DestroyTexture(texture_);
        texture_ = nullptr;
        if (label.empty()) return;
        auto decode = [&app](const std::string& path) -> std::optional<gt3r::Tex1::Image> {
            try {
                const std::optional<Bytes> data = app.vfs()->read(path);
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
        const std::string path = "piece/car_mini/" + label + ".img";
        std::optional<gt3r::Tex1::Image> img = decode(path);
        if (!img) img = mod_car_picture(app, path, decode); // a mod car's: its thumbnail, else its body car's icon
        if (!img || !img->width || !img->height) return;
        texture_ = SDL_CreateTexture(app.renderer(), SDL_PIXELFORMAT_RGBA32, SDL_TEXTUREACCESS_STATIC, int(img->width), int(img->height));
        if (!texture_) return;
        SDL_UpdateTexture(texture_, nullptr, img->rgba.data(), int(img->width) * 4);
        SDL_SetTextureBlendMode(texture_, SDL_BLENDMODE_BLEND);
        width_ = img->layout_width(), height_ = img->layout_height();
    }
};

} // namespace gt4r
