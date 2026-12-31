#include "gt4r/race/posed_figure.h"

#include <algorithm>

namespace gt4r::race {

const gt3r::render::GpuModel* PosedFigure::pose(gt3r::render::GpuContext& ctx, const gt3r::render::GpuModel& stored, const FigureSkin& skin,
                                                const mdls::Palette& palette) {
    if (skin_ != &skin) model_.reset(), palette_.clear(), verts_.clear(), skin_ = &skin;
    if (skin.bound_.empty()) return nullptr;
    if (model_ && std::equal(palette.begin(), palette.end(), palette_.begin(), palette_.end(),
                             [](const gt3r::render::Mat4& a, const gt3r::render::Mat4& b) { return a.m == b.m; }))
        return model_.get();
    ++skin.made_;
    bool ok = false;
    if (!model_) {
        model_ = std::make_unique<gt3r::render::GpuModel>(ctx, stored);
        skin.bound_.pose(palette, skin.meshes_);
        ok = model_->update_geometry(skin.meshes_);
    } else {
        skin.bound_.pose_flat(palette, verts_, &bounds_);
        if (verts_.size() == model_->vertex_count() && model_->update_vertices(verts_)) {
            for (size_t mi = 0; mi < bounds_.size(); ++mi) {
                if (gt3r::render::GpuModel::MeshInfo* m = model_->mutable_mesh(mi)) {
                    m->center = bounds_[mi].center;
                    m->radius = bounds_[mi].radius;
                    m->primitive_spheres.clear();
                }
            }
            ok = true;
        } else {
            skin.bound_.pose(palette, skin.meshes_);
            ok = model_->update_geometry(skin.meshes_);
        }
    }
    if (ok) palette_ = palette;
    else model_.reset(), palette_.clear();
    return model_.get();
}

} // namespace gt4r::race
