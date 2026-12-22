#include "gt4r/app/pipeline_warm.h"

#include "base/log.h"

#include <SDL3/SDL_timer.h>

namespace gt4r {

using gt3r::u8;
using gt3r::render::AlphaWrite;
using gt3r::render::BlendMode;
using gt3r::render::CullMode;
using gt3r::render::PipelineKey;

namespace {

// The cars on the frame alpha (CarVisual::Options::frame_alpha), each pass by what it leaves in the stencil (PipelineKey::stencil):
// in the race and its mirror, then in the pictures over a transparent clear (a showroom's, the race's gap pop-ups).
void add_frame_alpha_keys(std::vector<PipelineKey>& keys) {
    const CullMode culls[] = {CullMode::Back, CullMode::None, CullMode::Front};
    const auto add = [&keys](BlendMode b, CullMode c, bool depth_write, AlphaWrite a, bool plain, u8 stencil) -> PipelineKey& {
        PipelineKey k;
        k.blend = b, k.cull = c, k.depth_write = depth_write, k.alpha = a, k.plain = plain, k.stencil = stencil;
        return keys.emplace_back(k);
    };
    for (CullMode c : culls) {
        for (u8 stencil : {u8(1), u8(2)}) {
            add(BlendMode::Opaque, c, true, AlphaWrite::Write, true, stencil);
            add(BlendMode::Alpha, c, true, AlphaWrite::Write, true, stencil);
            add(BlendMode::Opaque, c, false, AlphaWrite::Only, true, stencil);
            // Fast-path variants of GT4's frame-alpha car passes (avoids mid-race sync builds).
            if (c != CullMode::Front) {
                for (bool fu : {false, true}) {
                    PipelineKey& fa = add(BlendMode::Alpha, c, true, AlphaWrite::Write, true, stencil);
                    fa.fast_plain = true, fa.fast_uvr = fu, fa.no_discard = true;
                    PipelineKey& ao = add(BlendMode::Opaque, c, false, AlphaWrite::Only, true, stencil);
                    ao.fast_plain = true, ao.fast_uvr = fu;
                    if (stencil == 2 && c == CullMode::Back) {
                        PipelineKey& aoc = add(BlendMode::Opaque, c, false, AlphaWrite::Only, true, stencil);
                        aoc.fast_plain = true, aoc.fast_uvr = fu, aoc.clipped = true;
                    }
                }
            }
        }
        for (u8 stencil : {u8(2), u8(3)}) add(BlendMode::DestAlphaAdd, c, false, AlphaWrite::Write, false, stencil); // (the reflections)
        add(BlendMode::DestAlphaAdd, c, false, AlphaWrite::Write, true, 2); // (the glints)
        add(BlendMode::Opaque, c, false, AlphaWrite::Keep, false, 2).depth_only = true; // (a pass's full alpha into the stencil)
    }
    // The showroom rims' turned copies.
    for (CullMode c : {CullMode::Back, CullMode::None}) {
        for (u8 stencil : {u8(1), u8(2)}) add(BlendMode::Opaque, c, true, AlphaWrite::Write, false, stencil).spin_copy = true;
        for (u8 stencil : {u8(2), u8(3)}) add(BlendMode::DestAlphaAdd, c, false, AlphaWrite::Write, false, stencil).spin_copy = true;
        PipelineKey& full = add(BlendMode::Opaque, c, false, AlphaWrite::Keep, false, 2);
        full.spin_copy = full.depth_only = true;
    }
    // The alpha over the whole picture: before the cars, and where they cover a transparent one.
    for (u8 stencil : {u8(2), u8(4)}) add(BlendMode::Opaque, CullMode::None, false, AlphaWrite::Only, false, stencil).alpha_fill = true;
    for (CullMode c : culls) {
        for (u8 stencil : {u8(1), u8(2)}) {
            add(BlendMode::Opaque, c, true, AlphaWrite::Write, true, stencil).cover = true;
            if (c != CullMode::Front) {
                for (bool fu : {false, true}) {
                    for (bool nd : {false, true}) {
                        PipelineKey& fc = add(BlendMode::Opaque, c, true, AlphaWrite::Write, true, stencil);
                        fc.cover = true, fc.fast_plain = true, fc.fast_uvr = fu, fc.no_discard = nd;
                    }
                }
            }
        }
        for (u8 stencil : {u8(2), u8(3)}) add(BlendMode::DestAlphaAdd, c, false, AlphaWrite::Keep, false, stencil);
        add(BlendMode::DestAlphaAdd, c, false, AlphaWrite::Keep, true, 2);
        // The glass: as it is, where its alpha is full, and its coverage laid again at the end.
        PipelineKey& glass = add(BlendMode::Alpha, c, true, AlphaWrite::Keep, true, 0);
        glass.coverage = glass.cover = true;
        PipelineKey& full = add(BlendMode::Opaque, c, false, AlphaWrite::Keep, false, 0);
        full.coverage = full.cover = full.depth_only = true;
        for (u8 lay : {u8(1), u8(2)}) {
            PipelineKey& k = add(BlendMode::Alpha, c, false, AlphaWrite::Keep, true, 5);
            k.coverage = true, k.cover_alpha = lay;
        }
    }
}

} // namespace

std::vector<PipelineKey> gt4_warm_keys(bool stencil) {
    // The frame-alpha weighted overlays (GS ALPHA 0x58) in the general variant, clipped at the
    // guard band: the engine warms them only unclipped.
    std::vector<PipelineKey> keys;
    for (CullMode c : {CullMode::Back, CullMode::None, CullMode::Front}) {
        PipelineKey k;
        k.blend = BlendMode::DestAlphaAdd, k.cull = c, k.depth_write = false;
        k.depth_bias = k.clipped = true;
        keys.push_back(k);
    }
    if (stencil) add_frame_alpha_keys(keys);
    return keys;
}

void PipelineWarmer::start(gt3r::render::GpuContext& gpu) {
    stop();
    if (gpu.gles()) return; // (its programs are built on first use, quickly)
    stop_ = false;
    thread_ = std::thread([this, &gpu, keys = gt4_warm_keys(gpu.stencil())] {
        // (GpuContext::pipeline logs each as "built on first use": the engine builds its own list's
        // without a line, but has no way to take more keys.)
        LOG_INFO("GT4's 3D pipelines: building %zu (the next lines \"built on first use\" until \"GT4's 3D pipelines warmed\" are these)", keys.size());
        const Uint64 t0 = SDL_GetTicksNS();
        for (const PipelineKey& k : keys) {
            if (stop_) return;
            gpu.pipeline(k);
        }
        LOG_INFO("GT4's 3D pipelines warmed: %zu in %.0f ms", keys.size(), double(SDL_GetTicksNS() - t0) / 1e6);
    });
}

void PipelineWarmer::stop() {
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

} // namespace gt4r
