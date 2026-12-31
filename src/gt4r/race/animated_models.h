#pragma once

// A course's animated models: the flags, banners and people whose draw programs pick a key shape
// and a blend weight from registers that the set's script sets (docs/formats/course.md "Scripts
// of the model sets"). Each such model is decoded once per key shape, at both ends of the blend;
// every frame the script runs and the shown shape is the blend the registers ask for.
//
// Models whose programs move or turn the whole model by registers (the walking people of icerace,
// the turning signs of lasvegas and seoul) are moved so; a model that moves only some of its shapes
// stays still in the scenery.

#include "formats/model/gtm1.h"
#include "gt4r/formats/model/model_script.h"
#include "gt4r/race/simulation.h"
#include "render/gpu_model.h"
#include "scene/model.h"

#include <array>
#include <atomic>
#include <future>
#include <memory>
#include <span>
#include <vector>

namespace gt4r::race {

class AnimatedModels {
public:
    // A matrix command of a draw program that takes its values from registers (0x44 .. 0x4B).
    struct Move {
        u8 op = 0;
        int cell = -1;
    };
    struct Key {
        gt3r::scene::Mesh first, second; // the ends of the blend (the same shape when it has one end)
        gt3r::render::Vec3 center{};
        float radius = 0;
        std::vector<gt3r::render::GpuModel::MeshInfo::Sphere> primitive_spheres;
        std::vector<u8> primitive_min_alpha;
        std::vector<u32> clean_indices;
        std::vector<gt3r::scene::Primitive> clean_primitives;
    };
    // A layer of a model: a key shape and a blend of its own (a sky's aeroplane and its trail: each case the pair of shapes the weight is between).
    struct Layer {
        int weight_cell = -1, switch_cell = -1, cases = 0;
        std::vector<Key> keys;
    };
    // `set`: the model set (a course's slot 1); `decode`: the options its still models are decoded
    // with; `color_scale`: the factor on its stored colors.
    // On a thread with a DeferredUploads installed the set-up scripts are not run: restart() is the caller's to defer.
    // `beside`: while it is true another thread is at work for the same load, so one decoding thread fewer.
    AnimatedModels(ByteSpan set, float color_scale, const gt3r::gtm1::Options& decode, const std::atomic<bool>* beside = nullptr);
    AnimatedModels() = default;
    // The same made on a thread of its own (by get() with fewer than four processors, under 7 GB of memory, or no thread to be
    // had), what it throws thrown by get(). It has one decoding thread fewer until get() waits: as many are busy as when the
    // caller makes it. The set-up scripts are not run: restart() is the caller's. `set` stays until the Making is gone.
    class Making;
    static Making begin(ByteSpan set, float color_scale, const gt3r::gtm1::Options& decode);

    bool empty() const { return models_.empty(); }
    // The set's models that are animated here, ascending: to leave out of the still scenery.
    std::vector<u32> models() const;
    // A model holding the pictures the animated models draw with (no shapes): theirs are indices
    // into its list.
    const gt3r::scene::Model& textures() const { return textures_; }

    // The start of a race: time 0, the set-up scripts run.
    void restart();
    // A step of the race: the time moves on and the per-step scripts run. `cars`: what the
    // people of a course ask about (the nearest car, how soon one arrives).
    void tick(float seconds, std::span<const CarState> cars);
    // Once per drawn frame: the draw scripts run, and what each model's program reads of the
    // registers (its key shape, weights and moves) is kept for build.
    void pose(std::span<const CarState> cars);
    // The models as pose left them, a mesh each (Mesh::node its number in the set): each model's
    // key shape blended by its weight. `wanted`: by model number, the ones to make (empty: all).
    void build(std::vector<gt3r::scene::Mesh>& out, std::span<const u8> wanted) const;
    // Fast-path cache for GPU animated sets: handles morphs, layers, moves, and key switches
    // with precomputed bounding spheres and zero per-frame scene::Mesh deep copies.
    struct FastCache {
        std::vector<std::pair<u32, int>> keys;
        std::vector<float> weights;
        std::vector<std::array<float, 16>> moves;
        std::vector<std::vector<std::pair<int, float>>> layers;
        bool valid = false;
    };
    // Writes posed geometry into `verts` (and `indices`/`meshes` when topology changed).
    // Sets `unchanged = true` when identical to `cache`; `verts_only = true` when topology matches
    // (only `verts` and any moved mesh spheres in `gpu` need updating).
    void build_gpu_fast(std::span<const u8> wanted, std::vector<gt3r::scene::Vertex>& verts,
                        std::vector<u32>& indices, std::vector<gt3r::render::GpuModel::MeshInfo>& meshes,
                        gt3r::render::GpuModel* gpu, FastCache& cache, bool& unchanged, bool& verts_only) const;
    // pose, then build all of them.
    std::vector<gt3r::scene::Mesh> meshes(std::span<const CarState> cars);

    const mdls::ScriptState& state() const { return state_; }
    // Where the scripts are (their registers and time), to be put back (ours: the free photo mode animates each picture
    // on from the moment shown, then puts the moment back).
    struct Saved {
        mdls::ScriptState state;
        double time = 0;
    };
    Saved saved() const { return {state_, time_}; }
    void restore(const Saved& s) { state_ = s.state, time_ = s.time; }

private:
    struct Animated {
        u32 model = 0;
        int switch_cell = -1, weight_cell = -1; // the registers its program reads; -1: none
        int switch2_cell = -1, cases2 = 1;      // a second switch on another register, and its cases
        std::vector<Layer> layers;              // several switches each with its own weight, drawing shapes of their own
        std::vector<Move> moves;                // its moves by register, in program order
        std::array<float, 16> pivot{}, pivot_inverse{}; // the program's matrix at its first move, and its inverse
        std::vector<Key> keys;                  // one per case of the switch (one without a switch)
        bool alpha_anim = false;                // any key changes vertex alpha between first and second
    };
    // What pose read for a model: its key (-1: nothing drawn), weight, each layer's case and
    // weight, and the matrix of its moves.
    struct Pose {
        int key = -1;
        float weight = 0;
        std::vector<std::pair<int, float>> layers;
        std::array<float, 16> move{};
    };
    float ask(u32 id, std::span<const u32> cells, std::span<const CarState> cars) const;
    std::array<float, 16> move_matrix(std::span<const Move> moves) const;

    mdls::Script script_;
    mdls::ScriptState state_;
    std::vector<Animated> models_;
    std::vector<Pose> poses_; // one per models_ entry
    gt3r::scene::Model textures_;
    int time_cell_ = -1, step_cell_ = -1;
    double time_ = 0;
};

class AnimatedModels::Making {
public:
    AnimatedModels get() {
        *beside_ = false;
        return made_.get();
    }

private:
    friend class AnimatedModels;
    std::shared_ptr<std::atomic<bool>> beside_ = std::make_shared<std::atomic<bool>>(true);
    std::future<AnimatedModels> made_; // (its destructor waits for the thread)
};

} // namespace gt4r::race
