#pragma once

// Where a texture pack's picture shows its art across the picture, against the disc's: a pack's icon drawn narrow for a 16:9 TV
// can keep its edge beside the text next to it instead of its middle (the credits icon in Gran Turismo mode's header), so
// widened about the picture's middle it lies beside the disc icon's place.

#include "formats/gs_memory.h"
#include "formats/tex1.h"

#include <algorithm>
#include <cmath>
#include <optional>

namespace gt4r::shape {

// 4/3 when `img` (a mod's picture) is 4/3 wider in shape than the disc's it stands for (its layout size), else 1.
inline float squeeze_of(const gt3r::Tex1::Image& img) {
    const double lw = img.layout_width(), lh = img.layout_height();
    if (!img.width || !img.height || lw <= 0 || lh <= 0) return 1.0f;
    const double r = (double(img.width) / lw) / (double(img.height) / lh);
    return r > 1.2 && r < 1.45 ? 4.0f / 3.0f : 1.0f;
}

} // namespace gt4r::shape

namespace gt4r::menu {

// A picture's art across it, each pixel by its opacity: its middle and its spread about that, in parts of the picture's width.
struct PictureArt {
    float x = 0.5f, spread = 0;
};

inline std::optional<PictureArt> picture_art(const gt3r::Tex1::Image& img) {
    if (!img.width || !img.height || img.rgba.size() < size_t(img.width) * img.height) return std::nullopt;
    double sum = 0, sum_x = 0, sum_xx = 0;
    for (gt3r::u32 y = 0; y < img.height; ++y)
        for (gt3r::u32 x = 0; x < img.width; ++x) {
            const double a = img.rgba[size_t(y) * img.width + x] >> 24, at = (x + 0.5) / img.width;
            sum += a, sum_x += a * at, sum_xx += a * at * at;
        }
    if (sum <= 0) return std::nullopt;
    const double middle = sum_x / sum;
    return PictureArt{float(middle), float(std::sqrt(std::max(0.0, sum_xx / sum - middle * middle)))};
}

// How unlike the disc's picture the pack's is (0: the same), drawn `factor` wider about its middle and moved by `move` (parts of
// its width): colors by their opacity over the disc's pixels, and what lies beside the picture counted too.
inline double picture_difference(const gt3r::Tex1::Image& pack, const gt3r::Tex1::Image& disc, float factor, float move) {
    constexpr int kSamples = 3; // (each way, over a disc pixel)
    const int w = int(disc.width), h = int(disc.height), beside = w / 5 + 2;
    double sum = 0;
    for (int y = 0; y < h; ++y)
        for (int x = -beside; x < w + beside; ++x) {
            float d[4] = {0, 0, 0, 0}; // (the pack's less the disc's)
            for (int j = 0; j < kSamples; ++j)
                for (int i = 0; i < kSamples; ++i) {
                    const float u = ((x + (i + 0.5f) / kSamples) / w - move - 0.5f) / factor + 0.5f, v = (y + (j + 0.5f) / kSamples) / h;
                    if (u < 0 || u >= 1) continue;
                    const gt3r::u32 c = pack.rgba[size_t(v * pack.height) * pack.width + size_t(u * pack.width)];
                    const float a = float(c >> 24) / 255 / (kSamples * kSamples);
                    for (int k = 0; k < 3; ++k) d[k] += a * float(c >> (8 * k) & 255) / 255;
                    d[3] += a;
                }
            if (x >= 0 && x < w) {
                const gt3r::u32 c = disc.rgba[size_t(y) * disc.width + x];
                const float a = float(c >> 24) / 255;
                for (int k = 0; k < 3; ++k) d[k] -= a * float(c >> (8 * k) & 255) / 255;
                d[3] -= a;
            }
            for (const float k : d) sum += k * k;
        }
    return sum;
}

// A pack's picture's art and that of the disc's picture it stands for.
struct PicturePlace {
    PictureArt pack, disc;
    // Whether the pack's art is narrow against the disc's, as drawn for a TV that widens it: it is drawn wider. A pack for such a
    // TV has its art at 3/4 of the disc's width (logos, icons) or at all of it (plates, backgrounds, which fill their box either way).
    bool narrow = false;

    static std::optional<PicturePlace> of(const gt3r::Tex1::Image& pack, const gt3r::Tex1::Image& disc) {
        const std::optional<PictureArt> p = picture_art(pack), d = picture_art(disc);
        if (!p || !d) return std::nullopt;
        PicturePlace out{*p, *d};
        const float width = d->spread > 0 ? p->spread / d->spread : 1.0f;
        out.narrow = width < 0.875f;
        if (!out.narrow && width < 0.98f) { // (an icon on a faint panel, or art a little smaller: wider when that is by far more like the disc's)
            const float f = shape::squeeze_of(pack);
            out.narrow = picture_difference(pack, disc, f, out.move(f)) * 2 < picture_difference(pack, disc, 1, 0);
        }
        return out;
    }
    // For the first picture of `set` (uploaded into `gs`); none for a pack's picture in the disc's own shape.
    static std::optional<PicturePlace> of_wide(const gt3r::Tex1::Image& pack, const gt3r::Tex1& set, const gt3r::GsMemory& gs) {
        if (shape::squeeze_of(pack) == 1.0f) return std::nullopt;
        return of(pack, set.decode(gs, 0));
    }
    // How far across the picture, drawn `factor` wider about its middle, moves for its art to lie on the disc's (parts of the
    // picture's width before widening). 0 when its art is not as wide as the disc's (a quarter more or less): other art;
    // and when it is already within a sixteenth of the width: the same place, its art or shadow drawn a little differently.
    float move(float factor) const {
        const float wide = pack.spread * factor;
        if (wide > disc.spread * 1.25f || disc.spread > wide * 1.25f) return 0;
        const float off = disc.x - (0.5f + (pack.x - 0.5f) * factor);
        return std::fabs(off) < 1.0f / 16 ? 0 : off;
    }
};

} // namespace gt4r::menu
