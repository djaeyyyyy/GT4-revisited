#include "gt4r/race/rim_texture_transfer.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <limits>
#include <vector>

namespace gt4r::race {

namespace {

struct Corner {
    float x, y, z; // the model's point
    float u, v;    // texture coordinates (0..1 over the picture)
};
struct Tri {
    std::array<Corner, 3> k;
    int texture;
    bool two_sided; // drawn from both sides (else only where its corners run counter-clockwise, as the renderer culls)
};

// The layers drawn over others: added, multiplied or laid on a surface already drawn, or writing no color.
constexpr u32 kOverlay = scene::kAdditive | scene::kMultiplyDest | scene::kCoplanarOverlay | scene::kDestAlphaAdd | scene::kAlphaOnly |
                         scene::kDepthOnly;

// The lit textured triangles of a model's color layers: not its reflection passes, nor the layers drawn over others (kOverlay).
std::vector<Tri> lit_triangles(const scene::Model& m) {
    std::vector<Tri> out;
    for (const scene::Mesh& mesh : m.meshes)
        for (const scene::Primitive& p : mesh.primitives) {
            if (p.texture < 0 || size_t(p.texture) >= m.textures.size() || (p.flags & (scene::kEnvironmentMap | kOverlay))) continue;
            for (u32 i = 0; i + 2 < p.index_count; i += 3) {
                Tri t;
                t.texture = p.texture, t.two_sided = (p.flags & scene::kDoubleSided) != 0;
                for (u32 j = 0; j < 3; ++j) {
                    const scene::Vertex& v = mesh.vertices[mesh.indices[p.first_index + i + j]];
                    t.k[j] = {v.pos[0], v.pos[1], v.pos[2], v.uv[0], v.uv[1]};
                }
                out.push_back(t);
            }
        }
    return out;
}

// Barycentric weights of (px, py) in the triangle (a, b, c); false when outside (or degenerate).
bool weights(float ax, float ay, float bx, float by, float cx, float cy, float px, float py, float w[3]) {
    const float d = (by - cy) * (ax - cx) + (cx - bx) * (ay - cy);
    if (std::fabs(d) < 1e-12f) return false;
    w[0] = ((by - cy) * (px - cx) + (cx - bx) * (py - cy)) / d;
    w[1] = ((cy - ay) * (px - cx) + (ax - cx) * (py - cy)) / d;
    w[2] = 1 - w[0] - w[1];
    constexpr float e = -1e-4f;
    return w[0] >= e && w[1] >= e && w[2] >= e;
}

// The race wheel's triangles in a grid across the axle (y, z), for finding the one under a point.
class Lookup {
public:
    explicit Lookup(const std::vector<Tri>& tris) : tris_(tris) {
        for (const Tri& t : tris)
            for (const Corner& c : t.k) y0_ = std::min(y0_, c.y), y1_ = std::max(y1_, c.y), z0_ = std::min(z0_, c.z), z1_ = std::max(z1_, c.z);
        if (tris.empty() || y1_ <= y0_ || z1_ <= z0_) return;
        cells_.resize(size_t(kCells) * kCells);
        for (size_t i = 0; i < tris.size(); ++i) {
            float ya = 1e30f, yb = -1e30f, za = 1e30f, zb = -1e30f;
            for (const Corner& c : tris[i].k) ya = std::min(ya, c.y), yb = std::max(yb, c.y), za = std::min(za, c.z), zb = std::max(zb, c.z);
            for (int gy = cell(ya, y0_, y1_); gy <= cell(yb, y0_, y1_); ++gy)
                for (int gz = cell(za, z0_, z1_); gz <= cell(zb, z0_, z1_); ++gz) cells_[size_t(gy) * kCells + size_t(gz)].push_back(u32(i));
        }
    }
    // The triangle under (y, z) whose point there lies nearest `x` along the axle, and its weights; null when none.
    const Tri* nearest(float x, float y, float z, float w[3]) const {
        if (cells_.empty() || y < y0_ || y > y1_ || z < z0_ || z > z1_) return nullptr;
        const Tri* best = nullptr;
        float best_d = std::numeric_limits<float>::max();
        for (u32 i : cells_[size_t(cell(y, y0_, y1_)) * kCells + size_t(cell(z, z0_, z1_))]) {
            const Tri& t = tris_[i];
            float b[3];
            if (!weights(t.k[0].y, t.k[0].z, t.k[1].y, t.k[1].z, t.k[2].y, t.k[2].z, y, z, b)) continue;
            const float d = std::fabs(b[0] * t.k[0].x + b[1] * t.k[1].x + b[2] * t.k[2].x - x);
            if (d < best_d) best_d = d, best = &t, w[0] = b[0], w[1] = b[1], w[2] = b[2];
        }
        return best;
    }

private:
    static constexpr int kCells = 64;
    static int cell(float v, float a, float b) { return std::clamp(int((v - a) / (b - a) * kCells), 0, kCells - 1); }
    const std::vector<Tri>& tris_;
    float y0_ = 1e30f, y1_ = -1e30f, z0_ = 1e30f, z1_ = -1e30f;
    std::vector<std::vector<u32>> cells_;
};

// The picture's color at texture coordinates (u, v), bilinear, wrapping or clamped as the texture is sampled.
u32 sample(const scene::Texture& t, float u, float v) {
    const auto at = [&](int x, int y) {
        x = t.clamp_u ? std::clamp(x, 0, int(t.width) - 1) : ((x % int(t.width)) + int(t.width)) % int(t.width);
        y = t.clamp_v ? std::clamp(y, 0, int(t.height) - 1) : ((y % int(t.height)) + int(t.height)) % int(t.height);
        return t.rgba[size_t(y) * t.width + size_t(x)];
    };
    const float fx = u * float(t.width) - 0.5f, fy = v * float(t.height) - 0.5f;
    const int x0 = int(std::floor(fx)), y0 = int(std::floor(fy));
    const float ax = fx - float(x0), ay = fy - float(y0);
    const u32 p[4] = {at(x0, y0), at(x0 + 1, y0), at(x0, y0 + 1), at(x0 + 1, y0 + 1)};
    // The color weighted by each texel's alpha too, so a transparent texel's color does not show at the picture's holes' edges.
    const float wt[4] = {(1 - ax) * (1 - ay), ax * (1 - ay), (1 - ax) * ay, ax * ay};
    float a = 0, plain[3] = {}, weighted[3] = {};
    for (int k = 0; k < 4; ++k) {
        const float ak = wt[k] * float(p[k] >> 24);
        a += ak;
        for (int c = 0; c < 3; ++c) {
            const float ch = float((p[k] >> (8 * c)) & 0xFF);
            plain[c] += wt[k] * ch, weighted[c] += ak * ch;
        }
    }
    u32 out = u32(std::clamp(std::lround(a), 0L, 255L)) << 24;
    for (int c = 0; c < 3; ++c) out |= u32(std::clamp(std::lround(a > 0 ? weighted[c] / a : plain[c]), 0L, 255L)) << (8 * c);
    return out;
}

// A picture's color at a point of a triangle (bilinear, weighted by alpha); 0 for an unusable picture.
u32 color_at(const scene::Model& m, const Tri& t, const float b[3]) {
    const scene::Texture& tex = m.textures[size_t(t.texture)];
    if (tex.width == 0 || tex.height == 0 || tex.rgba.size() < size_t(tex.width) * tex.height) return 0;
    return sample(tex, b[0] * t.k[0].u + b[1] * t.k[1].u + b[2] * t.k[2].u, b[0] * t.k[0].v + b[1] * t.k[1].v + b[2] * t.k[2].v);
}

constexpr int kTurnRings = 20;
constexpr float kTurnFrom = 0.05f, kTurnTo = 0.95f; // the rings' radii, of the wheel's largest
constexpr float kHub = 0.25f;                       // the hub and its bolt holes: the rings within this (of the largest radius)
constexpr float kTie = 0.05f;                       // turns matching within this of the best count as tied (decided by the hub)

// A wheel as seen along its axle from `from_x` (outside: -1, past the outer face at x = 0, the wheel running inwards to +x), on a
// polar grid: kTurnRings rings between kTurnFrom and kTurnTo of its largest radius, kTurnSteps angles each (from +y towards +z); each
// spot the alpha of the surface nearest the viewer there, times its brightness (half to all), 0 where nothing is drawn.
std::vector<float> face_pattern(const scene::Model& m, const Lookup& lookup, float rmax, float from_x) {
    std::vector<float> p(size_t(kTurnRings) * kTurnSteps, 0);
    for (int ring = 0; ring < kTurnRings; ++ring) {
        const float r = rmax * (kTurnFrom + (kTurnTo - kTurnFrom) * float(ring) / float(kTurnRings - 1));
        for (int a = 0; a < kTurnSteps; ++a) {
            const float th = float(a) * 6.2831853f / float(kTurnSteps);
            float b[3];
            const Tri* t = lookup.nearest(from_x, r * std::cos(th), r * std::sin(th), b); // (the surface nearest the viewer at from_x)
            if (!t) continue;
            const u32 c = color_at(m, *t, b);
            const float lum = (0.299f * float(c & 0xFF) + 0.587f * float((c >> 8) & 0xFF) + 0.114f * float((c >> 16) & 0xFF)) / 255.0f;
            p[size_t(ring) * kTurnSteps + size_t(a)] = float(c >> 24) / 255.0f * (0.5f + 0.5f * lum);
        }
    }
    return p;
}

} // namespace

std::array<double, kTurnSteps> turn_sums(const float* a, const float* b) {
    constexpr int kSide = 8; // turns summed side by side, each in the order of k
    static_assert(kTurnSteps % kSide == 0);
    std::array<double, 2 * kTurnSteps> twice; // (b twice round: no turn wraps)
    for (size_t k = 0; k < kTurnSteps; ++k) twice[k] = twice[k + kTurnSteps] = double(b[k]);
    std::array<double, kTurnSteps> out;
    for (int turn = 0; turn < kTurnSteps; turn += kSide) {
        double sum[kSide] = {};
        for (int k = 0; k < kTurnSteps; ++k) {
            const double x = double(a[k]);
            const double* y = &twice[size_t(k + turn)];
            for (int s = 0; s < kSide; ++s) sum[s] += x * y[s];
        }
        std::copy(sum, sum + kSide, &out[size_t(turn)]);
    }
    return out;
}

bool rim_color_layer(u32 flags) { return !(flags & (scene::kEnvironmentMap | kOverlay)); }

RimTransfer take_race_rim_colors(scene::Model& showroom_wheel, const scene::Model& race_wheel, float tire_width) {
    RimTransfer r;
    const std::vector<Tri> race = lit_triangles(race_wheel), own = lit_triangles(showroom_wheel);
    if (race.empty() || own.empty()) return r;
    const Lookup lookup(race);
    const float reach = kReach * tire_width;
    // 1. The two wheels lined up, as seen from outside: the turn about the axle at which the race wheel's pattern best matches the
    // showroom one's (circular correlation, ring by ring, each ring's mean taken off); a weak best match (under kMatch) leaves them as
    // loaded. First every surface as
    // the models have them; when that matches under kRetry, again with each wheel's surfaces as the renderer shows them from outside
    // (both-sided, or facing out: towards -x).
    float rmax = 0;
    for (const Tri& t : own)
        for (const Corner& c : t.k) rmax = std::max(rmax, std::hypot(c.y, c.z));
    // The match at every turn, over all rings and over the hub's alone (each ring's mean taken off, each correlation over its own
    // rings' spread). The best turn over all rings is taken, but among the turns tied with it (within kTie, each a local best) the one
    // whose hub matches best: a wheel's spokes repeat round it and can match nearly as well at several turns, its bolt holes then
    // telling which.
    const auto line_up = [&](std::vector<float> ps, std::vector<float> pr, float& turn, float& match) {
        int hub_rings = 0;
        while (hub_rings < kTurnRings && kTurnFrom + (kTurnTo - kTurnFrom) * float(hub_rings) / float(kTurnRings - 1) <= kHub) ++hub_rings;
        double ss = 0, rr = 0, hs = 0, hr = 0;
        for (int ring = 0; ring < kTurnRings; ++ring) {
            float* a = &ps[size_t(ring) * kTurnSteps];
            float* b = &pr[size_t(ring) * kTurnSteps];
            float ma = 0, mb = 0;
            for (int k = 0; k < kTurnSteps; ++k) ma += a[k], mb += b[k];
            ma /= kTurnSteps, mb /= kTurnSteps;
            double rs = 0, rb = 0;
            for (int k = 0; k < kTurnSteps; ++k) a[k] -= ma, b[k] -= mb, rs += double(a[k]) * a[k], rb += double(b[k]) * b[k];
            ss += rs, rr += rb;
            if (ring < hub_rings) hs += rs, hr += rb;
        }
        if (ss <= 1e-6 || rr <= 1e-6) return;
        std::vector<double> all(kTurnSteps, 0), hub(kTurnSteps, 0);
        for (int ring = 0; ring < kTurnRings; ++ring) {
            const std::array<double, kTurnSteps> sums = turn_sums(&ps[size_t(ring) * kTurnSteps], &pr[size_t(ring) * kTurnSteps]);
            for (size_t sft = 0; sft < sums.size(); ++sft) {
                all[sft] += sums[sft];
                if (ring < hub_rings) hub[sft] += sums[sft];
            }
        }
        const double norm = std::sqrt(ss * rr), hub_norm = hs > 1e-6 && hr > 1e-6 ? std::sqrt(hs * hr) : 0;
        int best_s = 0;
        for (int sft = 1; sft < kTurnSteps; ++sft)
            if (all[size_t(sft)] > all[size_t(best_s)]) best_s = sft;
        const double best = all[size_t(best_s)] / norm;
        if (hub_norm > 0) {
            int chosen = best_s;
            for (int sft = 0; sft < kTurnSteps; ++sft) {
                const double c = all[size_t(sft)] / norm;
                const bool local = all[size_t(sft)] >= all[size_t((sft + 1) % kTurnSteps)] && all[size_t(sft)] >= all[size_t((sft + kTurnSteps - 1) % kTurnSteps)];
                if (local && c >= best - kTie && hub[size_t(sft)] > hub[size_t(chosen)]) chosen = sft;
            }
            best_s = chosen;
        }
        match = float(all[size_t(best_s)] / norm);
        if (match >= kMatch) turn = float(best_s) * 360.0f / float(kTurnSteps);
    };
    const auto seen_outside = [](const std::vector<Tri>& tris) {
        std::vector<Tri> out;
        for (const Tri& t : tris) {
            const float nx = (t.k[1].y - t.k[0].y) * (t.k[2].z - t.k[0].z) - (t.k[1].z - t.k[0].z) * (t.k[2].y - t.k[0].y);
            if (t.two_sided || nx < 0) out.push_back(t); // (facing out: towards -x)
        }
        return out;
    };
    if (rmax > 0) {
        const Lookup own_all(own);
        line_up(face_pattern(showroom_wheel, own_all, rmax, -1.0f), face_pattern(race_wheel, lookup, rmax, -1.0f), r.turn,
                r.match);
        if (r.match < kRetry) {
            const std::vector<Tri> own_out = seen_outside(own), race_out = seen_outside(race);
            const Lookup own_view(own_out), race_view(race_out);
            r.culled = true;
            line_up(face_pattern(showroom_wheel, own_view, rmax, -1.0f), face_pattern(race_wheel, race_view, rmax, -1.0f),
                    r.turn, r.culled_match);
        }
    }
    const float ct = std::cos(r.turn * 3.14159265f / 180), st = std::sin(r.turn * 3.14159265f / 180);
    // 2. Each texel the showroom rim draws: the race color at its point across the axle (turned by the line-up), from the one race
    // color layer seen first there from outside (as the race draws it: its face in front, any band or barrel only through the face's
    // gaps), when that lies within kReach of the tire's width of the point along the axle, and from no other, laid over the showroom color by its alpha (a
    // transparent spot of that layer leaves the showroom color) times its surface's slope weight (full facing up to kSlopeFrom
    // degrees from the axle, none from kSlopeTo); the showroom texel's alpha kept.
    std::vector<std::vector<u32>> out(showroom_wheel.textures.size());
    std::vector<std::vector<bool>> took(showroom_wheel.textures.size()); // (a texel on two triangles' shared edge counted once)
    for (const Tri& t : own) {
        const scene::Texture& tex = showroom_wheel.textures[size_t(t.texture)];
        if (tex.width == 0 || tex.height == 0 || tex.rgba.size() < size_t(tex.width) * tex.height) continue;
        std::vector<u32>& o = out[size_t(t.texture)];
        if (o.empty()) o = tex.rgba.vec(), took[size_t(t.texture)].assign(o.size(), false);
        const float W = float(tex.width), H = float(tex.height);
        // The surface's slope from facing along the axle (either way): the race color in full up to kSlopeFrom degrees, fading to
        // none at kSlopeTo.
        const float ax = t.k[1].x - t.k[0].x, ay = t.k[1].y - t.k[0].y, az = t.k[1].z - t.k[0].z;
        const float bx = t.k[2].x - t.k[0].x, by = t.k[2].y - t.k[0].y, bz = t.k[2].z - t.k[0].z;
        const float nx = ay * bz - az * by, len = std::hypot(nx, az * bx - ax * bz, ax * by - ay * bx);
        if (len <= 0) continue;
        const float slope = std::acos(std::min(1.0f, std::fabs(nx) / len)) * 57.29578f;
        const float weight = std::clamp((kSlopeTo - slope) / (kSlopeTo - kSlopeFrom), 0.0f, 1.0f);
        if (weight <= 0) continue;
        float u0 = 1e30f, u1 = -1e30f, v0 = 1e30f, v1 = -1e30f;
        for (const Corner& c : t.k) u0 = std::min(u0, c.u * W), u1 = std::max(u1, c.u * W), v0 = std::min(v0, c.v * H), v1 = std::max(v1, c.v * H);
        // (texels of triangles whose coordinates leave the picture: as far as it reaches)
        const int xa = std::max(0, int(std::floor(u0))), xb = std::min(int(tex.width) - 1, int(std::ceil(u1)));
        const int ya = std::max(0, int(std::floor(v0))), yb = std::min(int(tex.height) - 1, int(std::ceil(v1)));
        for (int y = ya; y <= yb; ++y)
            for (int x = xa; x <= xb; ++x) {
                float w[3];
                const float px = float(x) + 0.5f, py = float(y) + 0.5f;
                if (!weights(t.k[0].u * W, t.k[0].v * H, t.k[1].u * W, t.k[1].v * H, t.k[2].u * W, t.k[2].v * H, px, py, w)) continue;
                const size_t i = size_t(y) * tex.width + size_t(x);
                if (took[size_t(t.texture)][i]) continue;
                const u32 mine = tex.rgba[i];
                const float mx = w[0] * t.k[0].x + w[1] * t.k[1].x + w[2] * t.k[2].x;
                const float my = w[0] * t.k[0].y + w[1] * t.k[1].y + w[2] * t.k[2].y;
                const float mz = w[0] * t.k[0].z + w[1] * t.k[1].z + w[2] * t.k[2].z;
                float b[3];
                const Tri* hit = lookup.nearest(-1e3f, my * ct - mz * st, my * st + mz * ct, b); // (the first seen from outside)
                if (!hit || std::fabs(b[0] * hit->k[0].x + b[1] * hit->k[1].x + b[2] * hit->k[2].x - mx) > reach) continue;
                const u32 c = color_at(race_wheel, *hit, b);
                const float a = float(c >> 24) / 255.0f * weight;
                u32 px_out = mine & 0xFF000000u;
                for (int ch = 0; ch < 3; ++ch) {
                    const float rc = float((c >> (8 * ch)) & 0xFF), oc = float((mine >> (8 * ch)) & 0xFF);
                    px_out |= u32(std::clamp(std::lround(rc * a + oc * (1 - a)), 0L, 255L)) << (8 * ch);
                }
                o[i] = px_out;
                took[size_t(t.texture)][i] = true;
            }
    }
    for (size_t k = 0; k < out.size(); ++k) {
        if (out[k].empty()) continue;
        r.texels += size_t(std::count(took[k].begin(), took[k].end(), true));
        showroom_wheel.textures[k].rgba.edit() = std::move(out[k]);
    }
    return r;
}

} // namespace gt4r::race
