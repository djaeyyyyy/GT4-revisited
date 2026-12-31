#pragma once

// People moved by their bones and drawn standing in a scene (the pit crew, the license tests' staff, the GT Auto page's
// mechanic): the model's vertices bound to its bones once, and each figure's posed geometry on the GPU, made anew only when
// its bones have moved since the last picture.

#include "gt4r/formats/model/mdls_skin.h"
#include "render/gpu_model.h"
#include "scene/model.h"

#include <memory>
#include <vector>

namespace gt4r::race {

// A skinned model bound to its bones, shared by every figure drawn with it.
class FigureSkin {
public:
    FigureSkin() = default;
    FigureSkin(const std::vector<gt3r::scene::Mesh>& meshes, const mdls::SkinTable& skin) : bound_(meshes, skin) {}
    // How many times a figure's vertices have been moved (for checks).
    size_t made() const { return made_; }

private:
    friend class PosedFigure;
    mdls::BoundSkin bound_;
    mutable std::vector<gt3r::scene::Mesh> meshes_; // the last figure's posed meshes, written over by the next one's
    mutable size_t made_ = 0;
};

// One figure drawn with a skin.
class PosedFigure {
public:
    // Its geometry with the bones at `palette`, drawn with `stored`'s textures (which must outlive it); null when it cannot
    // be sent to the GPU.
    const gt3r::render::GpuModel* pose(gt3r::render::GpuContext& ctx, const gt3r::render::GpuModel& stored, const FigureSkin& skin, const mdls::Palette& palette);

private:
    std::unique_ptr<gt3r::render::GpuModel> model_;
    const FigureSkin* skin_ = nullptr; // what the geometry was made of,
    mdls::Palette palette_;            // and the bones it was made by
    std::vector<gt3r::scene::Vertex> verts_;
    std::vector<mdls::BoundSkin::Bounds> bounds_;
};

} // namespace gt4r::race
