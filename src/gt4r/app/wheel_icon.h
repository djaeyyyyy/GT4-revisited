#pragma once

#include "formats/tex1.h"
#include "gt4r/base/types.h"

#include <algorithm>
#include <cmath>

namespace gt4r {

// The disc's shop icons show the face to the left and the barrel behind it
// to the right. Project the face texture and shade a barrel in that view
// for wheels that have no authored picture.
inline gt3r::Tex1::Image angled_wheel_icon(const gt3r::Tex1::Image& face) {
    constexpr u32 size = 128;
    constexpr float face_width = 29.0f;
    constexpr float face_height = 49.0f;
    constexpr float barrel_width = 24.0f;
    constexpr float barrel_drop = 10.0f;
    gt3r::Tex1::Image icon{size, size, std::vector<u32>(size * size)};
    for (u32 y = 0; y < size; ++y) {
        for (u32 x = 0; x < size; ++x) {
            const float dy = float(y) + 0.5f - 57.0f;
            const float dx = float(x) + 0.5f - 51.0f + 0.16f * dy;
            const float u = dx / face_width;
            const float v = dy / face_height;

            // Closest point on the barrel's axis, in the face ellipse's coordinates.
            constexpr float bu = (barrel_width + 0.16f * barrel_drop) / face_width;
            constexpr float bv = barrel_drop / face_height;
            const float t = std::clamp((u * bu + v * bv) / (bu * bu + bv * bv), 0.0f, 1.0f);
            const float hull = std::hypot(u - t * bu, v - t * bv);
            const float coverage = std::clamp((1.0f - hull) * face_width + 0.5f, 0.0f, 1.0f);
            if (coverage == 0.0f) continue;

            const float face_mix = std::clamp((1.0f - std::hypot(u, v)) * face_width + 0.5f, 0.0f, 1.0f);
            const auto coord = [](float n, u32 extent) {
                return u32(std::clamp((n + 1.0f) * 0.5f * float(extent), 0.0f, float(extent - 1)));
            };
            const u32 texel = face.rgba[size_t(coord(v, face.height)) * face.width + coord(u, face.width)];
            const float side = v - t * bv;
            const float highlight = std::max(0.0f, 1.0f - 2.5f * std::abs(side + 0.35f));
            const float barrel = 22.0f + 72.0f * highlight + 19.0f * t;
            const float face_light = 1.03f - 0.12f * v;
            u32 pixel = u32(std::lround(255.0f * coverage)) << 24;
            for (int shift : {0, 8, 16}) {
                const float channel = float((texel >> shift) & 255u) * face_light;
                pixel |= u32(std::lround(std::clamp(std::lerp(barrel, channel, face_mix), 0.0f, 255.0f))) << shift;
            }
            icon.rgba[size_t(y) * size + x] = pixel;
        }
    }
    return icon;
}

} // namespace gt4r
