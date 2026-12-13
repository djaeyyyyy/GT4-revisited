#include "gt4r/app/race_hybrid_monitor.h"

#include "formats/gs_memory.h"

#include <algorithm>
#include <cmath>

namespace gt4r {

bool HybridMonitor::load(ByteSpan set, gt3r::Tex1::Image& image) {
    Bytes copy(set.begin(), set.end());
    const gt3r::Tex1 tex = gt3r::Tex1::parse(copy);
    const gt3r::Tex1::Buffer* clut = nullptr;
    for (const auto& buffer : tex.buffers)
        if (buffer.width == 16 && buffer.height == 16) clut = &buffer;
    if (tex.textures.empty() || !clut || size_t(clut->offset) + 1024 > copy.size()) return false;
    const auto decode = [&] {
        gt3r::GsMemory gs;
        tex.upload(copy, gs);
        return tex.decode(gs, 0);
    };
    image = decode();
    // (each palette entry replaced by its own index, so the picture decoded again gives each pixel's index)
    for (u32 k = 0; k < 256; ++k) {
        u32 x = 0, y = 0;
        gt3r::csm1_position(k, x, y);
        u8* at = &copy[clut->offset + 4 * (y * 16 + x)];
        palette_[k] = u32(at[0]) | u32(at[1]) << 8 | u32(at[2]) << 16 | u32(std::min(255, at[3] * 2)) << 24;
        at[0] = u8(k), at[1] = at[2] = 0, at[3] = 0x80;
    }
    const gt3r::Tex1::Image indices = decode();
    if (indices.width != image.width || indices.rgba.size() != image.rgba.size()) return false;
    index_.resize(size_t(image.width) * image.height);
    for (size_t k = 0; k < index_.size(); ++k) index_[k] = u8(indices.rgba[k]);
    width_ = int(image.width);
    return true;
}

// (Gran Turismo 4's 0x3AA5D8 .. 0x3AA790, Prologue's 0x393718 .. 0x393E50) The flows by their palette rows: 0xD by the flags'
// bit 0, 0xC by bits 1-2 (1: its waves run up the row), 0xB by bit 3, 0xA's first two by bits 4-5; then the store's eighths
// at 0x90.
const std::vector<u32>& HybridMonitor::pixels(u8 flags, float store, double seconds) {
    constexpr float kPi = 3.14159265f;
    phase_ = float(std::fmod(double(phase_) + 3 * seconds, 1.0));
    std::array<u32, 256> colors = palette_;
    struct Flow {
        u32 row, start, count;
        bool up;
        std::array<float, 3> color;
    };
    const std::array<float, 3> orange{0.99f, 0.39f, 0.01f}, green{0.2f, 0.93f, 0.11f}, yellow{0.98f, 0.89f, 0}, none{};
    const int motor = (flags >> 1) & 3, charge = (flags >> 4) & 3;
    const Flow list[] = {{0xD, 0, 8, false, flags & 1 ? orange : none},
                         {0xC, 0, 8, motor == 1, motor == 1 ? green : motor == 2 ? yellow : none},
                         {0xB, 0, 8, false, flags & 8 ? orange : none},
                         {0xA, 1, 1, false, charge == 1 ? green : charge == 3 ? yellow : none},
                         {0xA, 0, 1, false, charge == 2 ? yellow : none}};
    for (const Flow& f : list)
        for (u32 k = 0; k < f.count; ++k) {
            const float x = float(k) / float(f.count) + (f.up ? phase_ : -phase_);
            const float v = (std::sin(x * 2 * kPi) * 0.5f + 0.5f) * 255;
            colors[f.row * 16 + f.start + k] = u32(v * f.color[0]) | u32(v * f.color[1]) << 8 | u32(v * f.color[2]) << 16 | 0xFF000000u;
        }
    for (u32 k = 0; k < 8; ++k) colors[0x90 + k] = float(k + 1) / 8 <= store ? 0xFF00E3FAu : 0xFF202020u;
    pixels_.resize(index_.size());
    for (size_t k = 0; k < pixels_.size(); ++k) pixels_[k] = colors[index_[k]];
    return pixels_;
}

} // namespace gt4r
