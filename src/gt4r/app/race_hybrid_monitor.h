#pragma once

// The hybrid's energy monitor (`prius_monitor`, Gran Turismo 4's RacePriusHybridDisplay and Prologue's own): the picture's
// colors come from its palette, whose rows the monitor relights each picture: the energy's flows along their eight colors in
// waves (three a second), and the store's eighths. Both programs' displays share it.

#include "gt4r/base/types.h"
#include "formats/tex1.h"

#include <array>
#include <vector>

namespace gt4r {

class HybridMonitor {
public:
    // Reads the picture's set (its palette's indices kept, its colors set aside). False when it is not a 256-color picture;
    // `image`: the picture as it is, for its texture.
    bool load(ByteSpan set, gt3r::Tex1::Image& image);
    bool loaded() const { return !index_.empty(); }
    int width() const { return width_; }
    // The picture's pixels (RGBA8) for the box's flags (sim::rules::HybridState) and its store 0 .. 1 (in eighths), the waves
    // moved on by `seconds`.
    const std::vector<u32>& pixels(u8 flags, float store, double seconds);

private:
    std::vector<u8> index_;
    std::array<u32, 256> palette_{};
    std::vector<u32> pixels_;
    int width_ = 0;
    float phase_ = 0;
};

} // namespace gt4r
