#include "gt4r/race/exhaust_flames.h"

#include "gt4r/formats/model/mdls.h"

#include <algorithm>
#include <bit>
#include <cmath>
#include <cstring>

namespace gt4r::race {

namespace {

using render::Mat4;
using RVec = render::Vec3;

constexpr u32 kSeed = 0x54321098; // the object's seed at its start (0x3D6C18)
constexpr int kFrames = 6;        // the shapes a model switches between by the callback's id 0

float f32_at(ByteSpan d, size_t o) {
    float v;
    std::memcpy(&v, d.data() + o, 4);
    return v;
}

Mat4 columns(const RVec& x, const RVec& y, const RVec& z, const RVec& at) {
    Mat4 m;
    m.m = {x.x, x.y, x.z, 0, y.x, y.y, y.z, 0, z.x, z.y, z.z, 0, at.x, at.y, at.z, 1};
    return m;
}

// The end's heading about y: its axes with +z along the direction across the ground (+x when it points
// straight up or down).
void heading(const RVec& d, RVec& x, RVec& z) {
    const float h = std::sqrt(d.x * d.x + d.z * d.z);
    if (h > 1e-6f) x = {d.z / h, 0, -d.x / h}, z = {d.x / h, 0, d.z / h};
    else x = {1, 0, 0}, z = {0, 0, 1};
}

} // namespace

float flame_random(u32& seed) {
    seed = seed * 17u + 17u;
    const u32 v = seed ^ std::rotl(seed, 16);
    if (v == 0) return 0.0f;
    const int h = 31 - std::countl_zero(v); // the top set bit
    // The bit just under the top one is dropped; the rest makes the fraction, kept to 23 bits.
    float frac = 0;
    if (h >= 2) {
        u32 m = v & ((1u << (h - 1)) - 1u);
        int bits = h - 1;
        if (bits > 23) m >>= (bits - 23), bits = 23;
        frac = float(m) / float(1u << bits);
    }
    return std::ldexp(1.0f + frac, h - 32);
}

void ExhaustFlames::reset() {
    flames_ = {};
    strong_ = started_ = false;
    seed_ = kSeed;
}

void ExhaustFlames::step(float strength, float seconds) {
    const bool strong = strength > 0.1f;
    bool start = strong && !strong_;
    strong_ = strong;
    if (start && strength < flame_random(seed_)) start = false;
    for (Flame& f : flames_) {
        if (f.on) {
            f.t += seconds * f.rate;
            if (f.t > 1.0f) f.t = 0, f.on = false;
        } else if (start) {
            f.on = true;
            f.rate = 1.0f / (flame_random(seed_) * 0.1f + 0.1f);
            f.t = -f.rate * (flame_random(seed_) * 0.02f + 0.01f);
            f.roll = flame_random(seed_) * 360.0f;
            f.size = flame_random(seed_) * 0.4f + 0.8f;
            started_ = true;
        }
    }
}

bool ExhaustFlames::take_started() {
    const bool s = started_;
    started_ = false;
    return s;
}

bool ExhaustFlames::showing() const {
    for (const Flame& f : flames_)
        if (f.t > 0) return true;
    return false;
}

std::vector<ExhaustEnd> read_exhaust_ends(ByteSpan file) {
    std::vector<ExhaustEnd> out;
    if (file.size() < 0x40 || !gt3r::has_magic(file, "CAR4")) return out;
    const u32 info = rd32(file, 0x10);
    if (!info || info + 0x40 > file.size()) return out;
    // Info +0x38: count, offset from the file's start; 0x18 bytes each (position, direction), in the model's frame.
    const u32 n = rd32(file, info + 0x38), at = rd32(file, info + 0x3C);
    for (u32 i = 0; i < n && i < 16 && at + 0x18 * size_t(i) + 0x18 <= file.size(); ++i) {
        const size_t o = at + 0x18 * size_t(i);
        ExhaustEnd e;
        e.pos = {f32_at(file, o), f32_at(file, o + 4), f32_at(file, o + 8)};
        e.dir = {f32_at(file, o + 12), f32_at(file, o + 16), f32_at(file, o + 20)};
        const float len = render::length(e.dir);
        e.dir = len > 1e-6f ? e.dir * (1.0f / len) : RVec{0, 0, 1};
        out.push_back(e);
    }
    return out;
}

ExhaustFlameLook::ExhaustFlameLook(render::GpuContext& ctx, ByteSpan set, ByteSpan env0) {
    // The course's flame color and sizes (Env0 +0x17B4: RGBA, then the flame's size and the glow's); all six 1 when
    // the color is all 0 (0x397C38).
    float rgba[4] = {1, 1, 1, 1};
    if (env0.size() >= 0x17CC) {
        float v[6];
        std::memcpy(v, env0.data() + 0x17B4, sizeof v);
        if (v[0] != 0 || v[1] != 0 || v[2] != 0 || v[3] != 0) {
            for (int k = 0; k < 4; ++k) rgba[k] = v[k];
            size_[0] = v[4], size_[1] = v[5];
        }
    }
    const size_t set_at = set.size() >= 4 && gt3r::has_magic(set, "MDLS") ? 0 : [&] {
        const std::vector<size_t> sets = mdls::find_model_sets(set);
        if (sets.empty()) throw FormatError("after_fire: no model set");
        return sets[0];
    }();
    const ByteSpan mdl = set.subspan(set_at);
    gt3r::gtm1::SharedBuilds shared; // (pictures the frames have in common)
    for (int k = 0; k < kFrames; ++k)
        for (int w = 0; w <= kWeights; ++w) {
            mdls::Scene scene;
            scene.resolve_callbacks = true;
            scene.callback_values[0] = k;
            scene.morph_weight = float(w) / kWeights;
            mdls::Converted converted(mdl, scene, &shared);
            for (int model = 0; model < 2; ++model) {
                gt3r::gtm1::Options o;
                o.node = model;
                gt3r::scene::Model m = converted.build(o, "after_fire");
                // Both programs blend with ALPHA 0x48 (Cs x As + Cd: added to what is behind, without depth writes), which
                // the shared converter keeps as a plain blend outside a prize scene; under the course's color.
                for (gt3r::scene::Mesh& mesh : m.meshes) {
                    for (gt3r::scene::Primitive& p : mesh.primitives)
                        if (p.flags & gt3r::scene::kAlphaBlend) p.flags = (p.flags & ~u32(gt3r::scene::kAlphaBlend)) | gt3r::scene::kAdditive | gt3r::scene::kNoDepthWrite;
                    for (gt3r::scene::Vertex& vx : mesh.vertices) {
                        u32 c = 0;
                        for (int ch = 0; ch < 4; ++ch) {
                            const float x = float((vx.color >> (8 * ch)) & 0xFF) * rgba[ch];
                            c |= u32(std::clamp(int(std::lround(x)), 0, 255)) << (8 * ch);
                        }
                        vx.color = c;
                    }
                }
                frames_[size_t(model)].push_back(m.meshes.empty() ? nullptr : std::make_unique<render::GpuModel>(ctx, m));
            }
        }
}

ExhaustFlameLook::~ExhaustFlameLook() = default;

const render::GpuModel* ExhaustFlameLook::frame(int model, float t) const {
    // The callback's answer, int(6 t), picks the frame (past the sixth: none); the rest of 6 t is the blend.
    const float x = t * kFrames;
    const int k = int(x);
    if (k < 0 || k >= kFrames) return nullptr;
    const int w = int(std::lround(std::clamp(x - float(k), 0.0f, 1.0f) * kWeights));
    const auto& list = frames_[size_t(model)];
    const size_t i = size_t(k * (kWeights + 1) + w);
    return i < list.size() ? list[i].get() : nullptr;
}

void ExhaustFlameLook::add_flame_items(std::vector<render::DrawItem>& items, const Mat4& body, const std::vector<ExhaustEnd>& ends,
                                       const ExhaustFlames& flames) const {
    for (size_t i = 0; i < ends.size(); ++i) {
        const ExhaustFlames::Flame& f = flames.flames()[i & 3];
        if (!(f.t > 0)) continue;
        const render::GpuModel* g = frame(0, f.t);
        if (!g) continue;
        // Turned about y to the end's heading and about x to its slope: the model's +z along the direction.
        RVec x, z;
        heading(ends[i].dir, x, z);
        z = ends[i].dir;
        const RVec y = render::cross(z, x);
        const float s = size_[0] * f.size;
        const Mat4 m = body * columns(x, y, z, ends[i].pos) * render::rotate_z(f.roll * (3.14159265f / 180)) * render::scale({s, s, s});
        items.push_back({g, m, 0});
    }
}

void ExhaustFlameLook::add_glow_items(std::vector<render::DrawItem>& items, const Mat4& ground, const std::vector<ExhaustEnd>& ends,
                                      const ExhaustFlames& flames) const {
    for (size_t i = 0; i < ends.size(); ++i) {
        const ExhaustFlames::Flame& f = flames.flames()[i & 3];
        if (!(f.t > 0)) continue;
        const render::GpuModel* g = frame(1, f.t);
        if (!g) continue;
        // On the road under the end, turned about y to its heading only.
        RVec x, z;
        heading(ends[i].dir, x, z);
        const float s = size_[1] * f.size;
        const Mat4 m = ground * columns(x, {0, 1, 0}, z, {ends[i].pos.x, 0, ends[i].pos.z}) * render::scale({s, s, s});
        items.push_back({g, m, 0});
    }
}

} // namespace gt4r::race
