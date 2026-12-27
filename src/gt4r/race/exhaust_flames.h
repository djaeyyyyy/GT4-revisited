#pragma once

// The afterfire: the flames at a car's exhaust ends and the glow they throw on the road. One
// object per car decides when flames start (and so when the backfire is heard) and how each
// lives; the look draws them from `race/after_fire.mdl`. docs/formats/model.md "The exhaust's
// flame".

#include "gt4r/base/program_random.h"
#include "gt4r/base/types.h"
#include "render/gpu_model.h"
#include "render/view3d.h"

#include <array>
#include <memory>
#include <vector>

namespace gt4r::race {

namespace render = gt3r::render;

class ExhaustFlames {
public:
    struct Flame {
        float t = 0;    // its life, 0 .. 1 (below 0: not shown yet)
        float size = 0; // 0.8 .. 1.2
        float roll = 0; // degrees about its axis
        float rate = 0; // of its life a second
        bool on = false;
    };
    static constexpr float kStep = 1.0f / 60;
    // `online_test`: the random numbers as the online public test draws them (ProgramRandom).
    explicit ExhaustFlames(bool online_test = false) : random_{0, online_test} { reset(); }
    void reset();
    // One step with the flame's strength (the car's chance at the end of a shift at full throttle, else 0).
    void step(float strength, float seconds = kStep);
    // Whether flames started since the last call (the sound's latch; cleared here).
    bool take_started();
    const std::array<Flame, 4>& flames() const { return flames_; }
    // Whether any flame shows (t > 0).
    bool showing() const;

private:
    std::array<Flame, 4> flames_{};
    bool strong_ = false;  // the strength was over 0.1 last step
    bool started_ = false; // the latch
    ProgramRandom random_; // (0x578598 on the object's own seed)
};

// A car's exhaust end in the model's frame (the car file's info +0x38): x right, y up, the front at -z.
struct ExhaustEnd {
    render::Vec3 pos{0, 0, 0};
    render::Vec3 dir{0, 0, 1};
};
std::vector<ExhaustEnd> read_exhaust_ends(ByteSpan car_file);

class ExhaustFlameLook {
public:
    // `set`: race/after_fire.mdl; `env0`: the course's environment block (its flame color and sizes). Throws FormatError.
    ExhaustFlameLook(render::GpuContext& ctx, ByteSpan set, ByteSpan env0);
    ~ExhaustFlameLook();
    // The flames of one car (`body`: the model's frame as drawn; `ground`: the body's axes at the road under it).
    void add_flame_items(std::vector<render::DrawItem>& items, const render::Mat4& body, const std::vector<ExhaustEnd>& ends,
                         const ExhaustFlames& flames) const;
    void add_glow_items(std::vector<render::DrawItem>& items, const render::Mat4& ground, const std::vector<ExhaustEnd>& ends,
                        const ExhaustFlames& flames) const;
    float flame_size() const { return size_[0]; }
    float glow_size() const { return size_[1]; }

    // The blend between a frame's two key shapes is drawn in this many steps.
    static constexpr int kWeights = 8;

private:
    // [model][frame * (kWeights + 1) + weight step]
    std::array<std::vector<std::unique_ptr<render::GpuModel>>, 2> frames_;
    float size_[2] = {1, 1};
    const render::GpuModel* frame(int model, float t) const;
};

} // namespace gt4r::race
