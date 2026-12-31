#pragma once

// Which road triangles a line cannot meet, told from their outlines seen from above, so the road query (ground.h) leaves
// out the program's arithmetic on them. The query's answers, and with them the races of an online game, stay what they are
// without it: a triangle is left out only where the program's own three side tests are certain to turn it down.
//
// The program (0x3E5FD8) takes the corners from the line's start a (p0, p1, p2 = corner - a) and with the line's d = b - a
// keeps a triangle only if none of
//     w0 = -d . (p1 x p2),   w1 = p2 . (d x p0),   w2 = -p1 . (d x p0)
// comes out below zero. Below, p and d are the values as the program has them, already rounded; w is exact; X, Y, Z are the
// largest |p.x|, |p.y|, |p.z| of the three corners; u = 2^-19.
//
// 1. The rounding (engine base/ee_float.h; test road_sift_rounding). A product is off by less than 2 units in the last
//    place, under 2^-22 of itself. A sum or difference is off by under 2^-22 of its larger operand: less than half a unit
//    of it dropped in lining up the smaller one, and the chop. Everything here counts u for each, eight times as much, so
//    it would hold for arithmetic eight times as coarse. Each w is six products of three, each through at most five such
//    operations, so it is off by less than
//        E = 5.01 u x 2 M,   M = |d.y| X Z + |d.z| X Y + |d.x| Y Z.
//    A triangle that is kept therefore has w0, w1, w2 >= -E.
// 2. Two identities hold for any corners and any d, with V = p0 . (p1 x p2) and N = (p1 - p0) x (p2 - p0):
//        w0 p0 + w1 p1 + w2 p2 = -V d,   w0 + w1 + w2 = -N . d.
//    The first in x and y without V:  |sum w p.x| = |d.x / d.y| |sum w p.y|.
// 3. Let the triangle lie on one side of the line's start in x, every p.x >= g > 0 (the other side and z are the same with
//    the signs or the axes changed), and let T >= Y max(|d.x|, |d.z|) / |d.y|, T < g: how far the line can lean over the
//    road's height. If it is kept, w' = w + E >= 0 and W = sum w' give in (2)
//        g W - 3 E X <= T (W + 3 E),   so W <= 3 E (X + T) / (g - T),
//    and as sum w = W - 3 E:  |N . d| <= 3 E (X + T) / (g - T).
// 4. With S >= X, Z the triangle's far side from the start, `line` asks for T <= g / 4 and for g past 32 of the errors of
//    the corners' places (`error_`), which changes g, X and Z by under a sixteenth of g. Then M / |d.y| <= 1.67 S^2 and
//    (3) says that a kept triangle has
//        |N . d| / |d.y| < 97 u S^3 / g.
//    `misses` wants area g > 128 u S^3 = 2^-12 S^3, where area is at most |N . d| / |d.y|: such a triangle is not kept.
//    The quarter between 97 and 128 is far more than the host's own rounding here (a few 2^-24) and the program's
//    results under 2^-126 that become zero (|d.y| >= 2^-20, S > 2^-8). Nothing comes near the program's largest value.
//
// `area` is twice the triangle's area from above, less what a leaning line (up to 1 in 16) and the corners' errors can take
// from it. A sliver, an upright triangle or one a long way off fails the last test and is left to the program's arithmetic,
// as is everything for a line that is not nearly upright, for one that starts off the road's bounds and on a road
// with places past 65,536 m. The comparisons are in host floats, but only what is certain is left out, so a processor that
// rounds them otherwise changes the time taken and not an answer.

#include "base/ee_float.h"
#include "gt4r/formats/course/runway.h"

#include <algorithm>
#include <vector>

namespace gt4r::sim {

class RoadSift {
public:
    explicit RoadSift(const course::Runway& road);

    // A line's start from above and how far beside it a triangle must lie to be told (infinite: none is).
    struct Line {
        float x = 0, z = 0, beside = 0;
    };
    Line line(const gt3r::ee::F a[3], const gt3r::ee::F d[3]) const;
    // True only for a triangle the program's side tests turn down. False says nothing.
    bool misses(const Line& l, size_t triangle) const {
        const Outline& o = outlines_[triangle];
        const float x0 = o.x0 - l.x, x1 = l.x - o.x1, z0 = o.z0 - l.z, z1 = l.z - o.z1;
        const float g = std::max(std::max(x0, x1), std::max(z0, z1)), s = -std::min(std::min(x0, x1), std::min(z0, z1));
        return g > l.beside && o.area * g > s * s * s * 0x1p-12f;
    }

private:
    struct Outline {
        float x0 = 0, x1 = 0, z0 = 0, z1 = 0;
        float area = 0; // 0: never told
    };
    std::vector<Outline> outlines_; // by triangle
    float bound_ = -1;              // the largest coordinate of a corner (below 0: no line is told)
    float error_ = 0;               // a corner's place from the line's start is off by less than this
    float low_ = 0, high_ = 0;      // the heights a line starts between
};

} // namespace gt4r::sim
