#include "gt4r/sim/road_sift.h"

#include <cmath>
#include <limits>

namespace gt4r::sim {

using gt3r::ee::F;

RoadSift::RoadSift(const course::Runway& road) : outlines_(road.triangles.size()) {
    constexpr float kMost = 65536.0f;
    float bound = 64, low = road.min.y, high = road.max.y;
    const auto within = [&](float v) { return bound = std::max(bound, std::fabs(v)), std::fabs(v) <= kMost; }; // (false of a NaN)
    if (!within(low) || !within(high)) return;
    for (const course::Runway::Vertex& v : road.vertices) {
        if (!within(v.pos.x) || !within(v.pos.y) || !within(v.pos.z)) return;
        low = std::min(low, v.pos.y), high = std::max(high, v.pos.y);
    }
    bound_ = bound, error_ = bound * 0x1p-19f, low_ = low, high_ = high;
    for (size_t i = 0; i < outlines_.size(); ++i) {
        const auto& v = road.triangles[i].v;
        if (v[0] >= road.vertices.size() || v[1] >= road.vertices.size() || v[2] >= road.vertices.size()) continue;
        const course::Vec3 &a = road.vertices[v[0]].pos, &b = road.vertices[v[1]].pos, &c = road.vertices[v[2]].pos;
        // N of the corners, and how far their errors (2 `error_` a side's coordinate) can move it.
        const double ux = double(b.x) - double(a.x), uy = double(b.y) - double(a.y), uz = double(b.z) - double(a.z);
        const double vx = double(c.x) - double(a.x), vy = double(c.y) - double(a.y), vz = double(c.z) - double(a.z);
        const double nx = uy * vz - uz * vy, ny = uz * vx - ux * vz, nz = ux * vy - uy * vx;
        const double side = std::max(std::max(std::max(std::fabs(ux), std::fabs(uy)), std::max(std::fabs(uz), std::fabs(vx))),
                                     std::max(std::fabs(vy), std::fabs(vz)));
        const double moved = 16.0 * double(error_) * (side + double(error_));
        const double area = std::fabs(ny) - (std::fabs(nx) + std::fabs(nz)) / 16.0 - moved;
        outlines_[i] = {std::min(std::min(a.x, b.x), c.x), std::max(std::max(a.x, b.x), c.x), std::min(std::min(a.z, b.z), c.z),
                        std::max(std::max(a.z, b.z), c.z), area > 0 ? float(area) : 0.0f};
    }
}

RoadSift::Line RoadSift::line(const F a[3], const F d[3]) const {
    Line l{a[0].host(), a[2].host(), std::numeric_limits<float>::infinity()};
    const float y = a[1].host(), drop = std::fabs(d[1].host());
    const float lean = std::max(std::fabs(d[0].host()), std::fabs(d[2].host()));
    if (std::fabs(l.x) > bound_ || std::fabs(l.z) > bound_ || y < low_ - 0.25f || y > high_ + 0.25f || std::fabs(y) > bound_) return l;
    if (!(drop >= 0x1p-20f && drop <= 0x1p20f) || lean * 16.0f > drop) return l;
    // (a corner is within high_ - low_ + 1 of the start in height)
    l.beside = std::max(32.0f * error_, lean == 0 ? 0.0f : 4.0f * (high_ - low_ + 1.0f) * (lean / drop));
    return l;
}

} // namespace gt4r::sim
