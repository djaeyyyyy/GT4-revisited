#pragma once
// The showroom wheel in a race with the race wheel's colors.
//
// Both wheels are built in the same space, units of the rim's radius with the outer face at x = 0 towards -x (each modelled as a
// left wheel, running inwards to +x) and the axle along x;
// `tire_width` is the tire's width in those units. First they are lined up: each wheel's face, seen along the axle from outside,
// is sampled on a polar grid (its front color layer's alpha times its brightness), and the turn about the axle at which the race
// wheel's pattern best matches the showroom one's is taken (circular correlation from a twentieth of the radius out; among turns
// all but as good, the one whose hub and bolt holes match best; a best match under kMatch leaves them as loaded). First with every surface as the models have them; when that matches under kRetry, again with each wheel's surfaces as
// the renderer shows them from outside (both-sided, or facing out, towards -x), and that turn taken. Then every texel the showroom
// rim's lit triangles draw finds its point on the rim (the triangle's corners at its place
// in the triangle's texture coordinates), turned by that line-up, and the one race color layer seen first at that point across the axle from outside (as the race draws it: its face in front, a band or barrel behind it only through the face's gaps), when it lies
// within kReach of the tire's width of the point along the axle: that layer's color there (bilinear, weighted by alpha) is laid over the showroom texel's color
// by its alpha times the showroom surface's slope weight (1 facing up to kSlopeFrom degrees from the axle, falling evenly to 0 at
// kSlopeTo), and no layer further on is read through a transparent spot. The showroom texel keeps its alpha. Only color layers on
// either wheel: layers drawn over others (added, multiplied, laid on a surface already drawn) are neither read from nor written to, nor
// are reflection passes (environment-mapped). Texels with no race layer within reach keep the showroom color.

#include "gt4r/base/types.h"
#include "scene/model.h"

#include <array>
#include <vector>

namespace gt4r::race {

namespace scene = gt3r::scene;

inline constexpr float kMatch = 0.3f;        // the line-up's correlation below which the wheels are left as loaded
inline constexpr float kRetry = 0.1f;        // the first line-up's correlation below which it is tried again as the renderer culls
inline constexpr float kReach = 0.5f;        // how far along the axle a race color layer is looked for (of the tire's width)
inline constexpr float kSlopeFrom = 85.0f;   // degrees from facing along the axle where the race color starts fading
inline constexpr float kSlopeTo = 89.0f;     // and where it is gone (the showroom color alone)

struct RimTransfer {
    size_t texels = 0; // the showroom texels a race color layer lay over
    float turn = 0;    // the line-up (degrees about the axle, the race wheel's pattern from the showroom one's): 0 when weak
    float match = 0;   // the first line-up's correlation (-1 .. 1), every surface as the models have them
    bool culled = false;     // the line-up tried again as the renderer culls (`match` under kRetry); `turn` is then that one's
    float culled_match = 0;  // its correlation
};

// Whether a primitive with `flags` is a color layer the transfer reads or writes (not a reflection pass, nor drawn over others).
bool rim_color_layer(u32 flags);

inline constexpr int kTurnSteps = 360; // the angles of the line-up's polar grid: the turns it tries

// For every turn, the sum over a ring's kTurnSteps angles k of a[k] x b[k + turn] (b's angles going on round the ring).
std::array<double, kTurnSteps> turn_sums(const float* a, const float* b);

RimTransfer take_race_rim_colors(scene::Model& showroom_wheel, const scene::Model& race_wheel, float tire_width = 1.0f);

} // namespace gt4r::race
