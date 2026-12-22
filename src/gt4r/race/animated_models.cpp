#include "gt4r/race/animated_models.h"

#include "base/log.h"
#include "gt4r/formats/model/mdls.h"
#include "render/deferred_uploads.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <future>
#include <map>
#include <set>
#include <thread>

namespace gt4r::race {

namespace {

namespace scene = gt3r::scene;

// What a model's draw program reads of the registers: the first key-shape switch and morph weight;
// `other`: it also moves, turns or colors by registers (not handled here).
struct ProgramUse {
    int switch_cell = -1, weight_cell = -1, cases = 0;
    int switch2_cell = -1, cases2 = 0; // a second switch on another register (Ice Arena's people)
    std::vector<AnimatedModels::Layer> layers; // each switch with the weight set before it (a sky's aeroplanes and their trails)
    bool other = false;
    std::set<u32> texture_sets;
    bool calls = false; // it draws other models by their numbers
    std::vector<AnimatedModels::Move> moves; // matrix commands by register, before any shape is drawn
    bool drawn = false;                     // a shape was drawn on some path
    std::array<float, 16> pivot{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1}; // the matrix at the first move
};

using Mat = std::array<float, 16>;
constexpr Mat kId{1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
Mat mul(const Mat& a, const Mat& b) {
    Mat r{};
    for (int i = 0; i < 4; ++i)
        for (int j = 0; j < 4; ++j)
            for (int k = 0; k < 4; ++k) r[size_t(i * 4 + j)] += a[size_t(i * 4 + k)] * b[size_t(k * 4 + j)];
    return r;
}
// The row-vector turn by an angle about an axis (as the shared engine's GTM1 reader turns).
Mat rotation(float ax, float ay, float az, float radians) {
    const float len = std::sqrt(ax * ax + ay * ay + az * az);
    if (!(len > 0)) return kId;
    ax /= len, ay /= len, az /= len;
    const float c = std::cos(radians), s = std::sin(radians), t = 1 - c;
    return Mat{t * ax * ax + c, t * ax * ay + s * az, t * ax * az - s * ay, 0, t * ax * ay - s * az, t * ay * ay + c, t * ay * az + s * ax, 0,
               t * ax * az + s * ay, t * ay * az - s * ax, t * az * az + c, 0, 0, 0, 0, 1};
}
// The inverse of a matrix of turns, scales and a translation (row vectors).
Mat inverse_affine(const Mat& m) {
    const float a = m[0], b = m[1], c = m[2], d = m[4], e = m[5], f = m[6], g = m[8], h = m[9], i = m[10];
    const float det = a * (e * i - f * h) - b * (d * i - f * g) + c * (d * h - e * g);
    if (std::fabs(det) < 1e-12f) return kId;
    Mat r = kId;
    r[0] = (e * i - f * h) / det, r[1] = (c * h - b * i) / det, r[2] = (b * f - c * e) / det;
    r[4] = (f * g - d * i) / det, r[5] = (a * i - c * g) / det, r[6] = (c * d - a * f) / det;
    r[8] = (d * h - e * g) / det, r[9] = (b * g - a * h) / det, r[10] = (a * e - b * d) / det;
    for (int j = 0; j < 3; ++j) r[size_t(12 + j)] = -(m[12] * r[size_t(j)] + m[13] * r[size_t(4 + j)] + m[14] * r[size_t(8 + j)]);
    return r;
}

// Walks a draw program from its start over every path. (The commands' sizes are the converter's:
// docs/formats/model.md "Draw programs".)
ProgramUse scan_program(ByteSpan b, size_t start) {
    ProgramUse use;
    std::set<size_t> seen;
    std::vector<size_t> work{start};
    int weight = -1; // the last weight's register, on the first path walked
    bool several = false, third = false;
    std::vector<Mat> stack{kId}; // the literal matrix commands' stack, on the first path walked
    auto s16_at = [&](size_t o) { return s32(s16(rd16(b, o))); };
    static const auto size = [](u8 op) -> int {
        switch (op) {
        case 0x01: case 0x0B: case 0x0C: case 0x0D: case 0x17: case 0x18: case 0x1A: case 0x1B: case 0x1D: case 0x1E: case 0x22: case 0x23: case 0x25: case 0x26:
        case 0x2D: case 0x2E: case 0x30: case 0x38: case 0x39: case 0x3A: case 0x3B: case 0x3C: case 0x3D: case 0x3E: case 0x3F: case 0x40: case 0x43: case 0x47:
        case 0x4E: case 0x4F: case 0x56: case 0x57: case 0x58:
            return 0;
        case 0x02: case 0x04: case 0x0E: case 0x19: case 0x1F: case 0x29: case 0x2A: case 0x2B: case 0x2F: case 0x50: case 0x59:
            return 1;
        case 0x03: case 0x05: case 0x1C: case 0x20: case 0x2C: case 0x44: case 0x45: case 0x46: case 0x48: case 0x49: case 0x4A: case 0x4B: case 0x4C: case 0x51:
        case 0x5A:
            return 2;
        case 0x41: case 0x42: return 3;
        case 0x14: case 0x15: case 0x16: case 0x21: case 0x24: case 0x27: case 0x32: case 0x34: case 0x35: case 0x36: return 4;
        case 0x54: case 0x55: return 8;
        case 0x11: case 0x12: case 0x31: return 12;
        case 0x13: case 0x28: case 0x33: case 0x37: case 0x52: case 0x53: return 16;
        case 0x0F: case 0x10: return 64;
        default: return -1;
        }
    };
    while (!work.empty()) {
        size_t pc = work.back();
        work.pop_back();
        while (pc < b.size() && seen.insert(pc).second) {
            const u8 op = b[pc];
            const size_t a = pc + 1;
            if (op == 0x00) break;
            if (op == 0x06 || op == 0x4D) {
                if (a + 3 > b.size()) return use;
                const u32 n = b[a + 2];
                const size_t tab = a + 3;
                if (tab + 2 * size_t(n) > b.size()) return use;
                for (u32 k = 0; k < n; ++k) work.push_back(size_t(s64(tab + 2 * k) + s16_at(tab + 2 * k)));
                if (op == 0x4D) {
                    const int cell = int(rd16(b, a));
                    bool known = false;
                    for (const AnimatedModels::Layer& l : use.layers) known |= l.switch_cell == cell;
                    if (!known) use.layers.push_back({weight, cell, int(n)});
                    if (use.switch_cell < 0) use.switch_cell = cell, use.cases = int(n);
                    else if (use.switch_cell != cell) {
                        // A second switch on its own register; a third is not handled.
                        if (use.switch2_cell < 0) use.switch2_cell = cell, use.cases2 = int(n);
                        else if (use.switch2_cell != cell) third = true;
                    }
                }
                pc = tab + 2 * size_t(n);
                continue;
            }
            if (op == 0x07) {
                if (a + 17 > b.size()) return use;
                const u32 n = b[a + 16];
                for (u32 k = 0; k < n && a + 19 + 2 * k <= b.size(); ++k) work.push_back(size_t(s64(a + 17 + 2 * k) + s16_at(a + 17 + 2 * k)));
                if (n) break;
                pc = a + 17;
                continue;
            }
            if (op == 0x08) {
                if (a + 1 > b.size()) return use;
                pc = size_t(s64(a) + std::int8_t(b[a]));
                continue;
            }
            if (op == 0x09) {
                if (a + 2 > b.size()) return use;
                pc = size_t(s64(a) + s16_at(a));
                continue;
            }
            if (op == 0x0A) {
                if (a + 1 > b.size()) return use;
                const size_t skip = a + 1 + 12 * size_t(b[a]);
                if (skip + 2 > b.size()) return use;
                work.push_back(size_t(s64(skip) + s16_at(skip)));
                pc = skip + 2;
                continue;
            }
            const int n = size(op);
            if (n < 0 || a + size_t(n) > b.size()) {
                use.other = true;
                return use;
            }
            if (op == 0x4C) {
                if (use.weight_cell < 0) use.weight_cell = int(rd16(b, a));
                else if (use.weight_cell != int(rd16(b, a))) several = true;
                weight = int(rd16(b, a));
            }
            if (op >= 0x02 && op <= 0x05) use.drawn = true;
            use.calls |= op == 0x02 || op == 0x03;
            if (use.moves.empty() && !use.drawn) { // the matrix the model's moves are made in
                auto f = [&](size_t o) {
                    float v;
                    std::memcpy(&v, b.data() + o, 4);
                    return v;
                };
                Mat& top = stack.back();
                if (op == 0x0C) stack.push_back(top);
                else if (op == 0x0D && stack.size() > 1) stack.pop_back();
                else if (op == 0x0F || op == 0x10) {
                    Mat m;
                    for (int k = 0; k < 16; ++k) m[size_t(k)] = f(a + 4 * size_t(k));
                    top = op == 0x0F ? m : mul(m, top);
                } else if (op == 0x11) {
                    for (int j = 0; j < 4; ++j) top[size_t(12 + j)] += f(a) * top[size_t(j)] + f(a + 4) * top[size_t(4 + j)] + f(a + 8) * top[size_t(8 + j)];
                } else if (op == 0x12) {
                    for (int r = 0; r < 3; ++r)
                        for (int j = 0; j < 4; ++j) top[size_t(r * 4 + j)] *= f(a + 4 * size_t(r));
                } else if (op == 0x13) {
                    top = mul(rotation(f(a), f(a + 4), f(a + 8), f(a + 12)), top);
                } else if (op >= 0x14 && op <= 0x16) {
                    top = mul(rotation(op == 0x14, op == 0x15, op == 0x16, f(a) * 3.14159265f / 180.0f), top);
                }
            }
            if (op >= 0x44 && op <= 0x4B && op != 0x47) {
                // A move of the whole model (before its shapes, once on every path) is taken; any other is not.
                AnimatedModels::Move m{op, int(rd16(b, a))};
                bool known = false;
                for (const AnimatedModels::Move& have : use.moves) known |= have.op == m.op && have.cell == m.cell;
                if (use.drawn) use.other = true;
                else if (!known) {
                    if (use.moves.empty()) use.pivot = stack.back();
                    use.moves.push_back(m);
                }
            }
            if (op == 0x54 || op == 0x55) use.other = true;
            if (op == 0x2B) use.texture_sets.insert(b[a]);
            if (op == 0x2C) use.texture_sets.insert(rd16(b, a));
            pc = a + size_t(n);
        }
    }
    // Several weights: each switch with its own. Else one weight, and no more than two switches.
    std::set<int> weights;
    for (const AnimatedModels::Layer& l : use.layers) weights.insert(l.weight_cell);
    const bool layered = several && use.moves.empty() && weights.size() == use.layers.size() && !weights.count(-1);
    if (!layered) use.layers.clear(), use.other |= several || third;
    return use;
}

float as_f(u32 v) {
    float f;
    std::memcpy(&f, &v, 4);
    return f;
}

} // namespace

AnimatedModels::AnimatedModels(ByteSpan set, float color_scale, const gt3r::gtm1::Options& decode) {
    if (!mdls::is_mdls(set)) return;
    const mdls::Header h = mdls::read_header(set);
    script_ = mdls::Script::parse(set);
    if (script_.empty()) return;
    state_ = mdls::ScriptState(script_);
    time_cell_ = script_.host_cell("time"), step_cell_ = script_.host_cell("deltaT");

    // The models to animate: a draw script, and a program that reads a key shape or a weight
    // from the registers and nothing else of them.
    std::set<u32> used_sets, calling;
    int most_cases = 1;
    bool any_weight = false;
    for (u32 i = 0; i < h.models && i < script_.models.size(); ++i) {
        if (script_.models[i].draw < 0 && script_.models[i].tick < 0) continue;
        const u32 program = rd32(set, h.model_table + 0x28 * size_t(i) + 0x18);
        if (!program || program >= h.size) continue;
        const ProgramUse use = scan_program(set.first(h.size), program);
        if (use.other || (use.switch_cell < 0 && use.weight_cell < 0 && use.moves.empty())) continue;
        Animated a;
        a.layers = use.layers;
        if (use.switch2_cell >= 0 && use.layers.empty() && use.cases * use.cases2 > 256) continue;
        a.model = i, a.switch_cell = use.switch_cell, a.weight_cell = use.weight_cell, a.moves = use.moves;
        if (use.switch2_cell >= 0 && a.layers.empty()) a.switch2_cell = use.switch2_cell, a.cases2 = std::max(use.cases2, 1);
        a.pivot = use.pivot, a.pivot_inverse = inverse_affine(use.pivot);
        a.keys.resize(size_t(use.switch_cell >= 0 && a.layers.empty() ? std::max(use.cases, 1) : 1) * size_t(a.cases2));
        if (a.switch2_cell < 0) most_cases = std::max(most_cases, int(a.keys.size()));
        any_weight |= use.weight_cell >= 0 && a.layers.empty();
        used_sets.insert(use.texture_sets.begin(), use.texture_sets.end());
        if (use.calls) calling.insert(i);
        models_.push_back(std::move(a));
    }
    if (models_.empty()) return;

    // A copy of the set that lists only the texture sets those models use: decoding it reads
    // those pictures alone.
    Bytes trimmed(set.begin(), set.begin() + h.size);
    for (u32 l = 0; l < h.texture_lists; ++l) {
        const u32 list = rd32(set, h.texture_table + 4 * size_t(l));
        for (u32 t = 0; t < h.texture_sets && list && list + 4 * size_t(t) + 4 <= h.size; ++t)
            if (!used_sets.count(t)) std::memset(trimmed.data() + list + 4 * size_t(t), 0, 4);
    }
    size_t meshes = 0;
    // A decode of one model: what its switches and weights read, and where its shapes go. Models whose decodes ask the
    // registers for nothing that disagrees are decoded together: one conversion of the set and one reading of its
    // pictures for all of them.
    struct Decode {
        const Animated* model = nullptr;
        int end = 0; // the end of the blend: every weight without one of its own
        std::vector<std::pair<u32, u32>> registers;
        std::vector<std::pair<u16, float>> weights;
        scene::Mesh* out = nullptr;
    };
    struct Batch {
        bool alone = false; // (a program that calls other models' needs them)
        int end = 0;
        std::set<u32> models;
        std::map<u32, u32> registers;
        std::map<u16, float> weights;
        std::vector<Decode> decodes;
    };
    std::vector<Batch> batches;
    const auto add = [&](Decode d) {
        const bool alone = calling.count(d.model->model) != 0;
        auto takes = [&](const Batch& b) {
            if (b.alone || b.end != d.end || b.models.count(d.model->model) || b.weights.empty() != d.weights.empty()) return false;
            for (const auto& [cell, value] : d.registers)
                if (const auto it = b.registers.find(cell); it != b.registers.end() && it->second != value) return false;
            for (const auto& [cell, value] : d.weights)
                if (const auto it = b.weights.find(cell); it != b.weights.end() && it->second != value) return false;
            return true;
        };
        auto it = alone ? batches.end() : std::find_if(batches.begin(), batches.end(), takes);
        if (it == batches.end()) it = batches.insert(it, Batch{}), it->alone = alone, it->end = d.end;
        it->models.insert(d.model->model);
        it->registers.insert(d.registers.begin(), d.registers.end());
        it->weights.insert(d.weights.begin(), d.weights.end());
        it->decodes.push_back(std::move(d));
    };
    const int ends = any_weight ? 2 : 1;
    // The models with one switch or none: a key per case, both ends of the blend (the models with two switches: a key per
    // pair of cases).
    for (int end = 0; end < ends; ++end)
        for (int k = 0; k < most_cases; ++k)
            for (Animated& a : models_) {
                if (!a.layers.empty() || a.switch2_cell >= 0 || size_t(k) >= a.keys.size()) continue;
                Decode d;
                d.model = &a, d.end = end, d.out = end ? &a.keys[size_t(k)].second : &a.keys[size_t(k)].first;
                if (a.switch_cell >= 0) d.registers.push_back({u32(a.switch_cell), u32(k)});
                add(std::move(d));
            }
    for (Animated& a : models_) {
        if (!a.layers.empty() || a.switch2_cell < 0) continue;
        for (size_t key = 0; key < a.keys.size(); ++key)
            for (int end = 0; end < ends; ++end) {
                Decode d;
                d.model = &a, d.end = end, d.out = end ? &a.keys[key].second : &a.keys[key].first;
                d.registers = {{u32(a.switch_cell), u32(key / size_t(a.cases2))}, {u32(a.switch2_cell), u32(key % size_t(a.cases2))}};
                add(std::move(d));
            }
    }
    // The models in layers: the model with every switch at its first case, then each layer's cases at both ends.
    std::map<const Animated*, scene::Mesh> bases;
    for (Animated& a : models_) {
        if (a.layers.empty()) continue;
        const auto one = [&](size_t layer, int k, float end, scene::Mesh& out) {
            Decode d;
            d.model = &a, d.out = &out;
            for (size_t l = 0; l < a.layers.size(); ++l) {
                d.weights.push_back({u16(a.layers[l].weight_cell), l == layer ? end : 0.0f});
                if (a.layers[l].switch_cell >= 0) d.registers.push_back({u32(a.layers[l].switch_cell), l == layer ? u32(k) : 0u});
            }
            add(std::move(d));
        };
        one(a.layers.size(), 0, 0, bases[&a]);
        for (size_t l = 0; l < a.layers.size(); ++l) {
            a.layers[l].keys.resize(size_t(a.layers[l].cases));
            for (int k = 0; k < a.layers[l].cases; ++k) one(l, k, 0, a.layers[l].keys[size_t(k)].first), one(l, k, 1, a.layers[l].keys[size_t(k)].second);
        }
    }
    // A batch's shapes, in its own list of pictures; and which of its models add to what is behind them.
    struct Built {
        scene::Model model;
        std::set<u32> adds;
    };
    const auto build = [&](const Batch& b) {
        mdls::Scene sc;
        sc.color_scale = color_scale;
        sc.only_models.assign(b.models.begin(), b.models.end());
        sc.others_empty = !b.alone;
        sc.registers.assign(script_.register_cells, 0);
        for (const auto& [cell, value] : b.registers)
            if (cell < sc.registers.size()) sc.registers[cell] = value;
        sc.morph_weight = float(b.end);
        sc.morph_weights = b.weights;
        const Bytes block = mdls::to_gtm1(trimmed, nullptr, sc);
        const gt3r::gtm1::Gtm1 g = gt3r::gtm1::Gtm1::parse(block);
        gt3r::gtm1::Options o = decode;
        o.textures = true;
        if (b.alone) o.node = int(*b.models.begin());
        Built out;
        out.model = gt3r::gtm1::build_model(g, o, "animated");
        // A model drawn with ALPHA 0x48 (Cs x As + Cd) adds to what is behind it: the
        // spectators' camera flashes (a star on black). The shared engine's decode adds
        // so only for cars; here the blended passes of such a model are made additive.
        for (u32 model : b.models)
            for (const gt3r::gtm1::Draw& d : g.run(model))
                if (d.alpha_mode == 0x48) out.adds.insert(model);
        return out;
    };
    const auto store = [&](const Batch& b, Built built) {
        // Its pictures into the one list every pose draws with.
        std::vector<int> to(built.model.textures.size(), -1);
        std::map<int, scene::Mesh*> by_node;
        for (scene::Mesh& mesh : built.model.meshes) by_node.try_emplace(mesh.node, &mesh);
        for (const Decode& d : b.decodes) {
            const u32 model = d.model->model;
            scene::Mesh mesh;
            if (const auto it = by_node.find(int(model)); it != by_node.end()) mesh = std::move(*it->second);
            for (scene::Primitive& prim : mesh.primitives) {
                if (built.adds.count(model) && (prim.flags & scene::kAlphaBlend)) prim.flags = (prim.flags & ~u32(scene::kAlphaBlend)) | scene::kAdditive | scene::kNoDepthWrite;
                if (prim.texture < 0 || size_t(prim.texture) >= to.size()) continue;
                int& at = to[size_t(prim.texture)];
                if (at < 0) {
                    scene::Texture& t = built.model.textures[size_t(prim.texture)];
                    const auto same = [&t](const scene::Texture& have) { return have.width == t.width && have.height == t.height && have.clamp_u == t.clamp_u && have.clamp_v == t.clamp_v && have.rgba == t.rgba; };
                    const auto it = std::find_if(textures_.textures.begin(), textures_.textures.end(), same);
                    at = int(it - textures_.textures.begin());
                    if (it == textures_.textures.end()) textures_.textures.push_back(std::move(t));
                }
                prim.texture = at;
            }
            mesh.node = int(model);
            mesh.name = "node" + std::to_string(model);
            ++meshes;
            *d.out = std::move(mesh);
        }
    };
    try {
        // The batches on a few threads, stored in their order.
        const size_t ahead = std::clamp<size_t>(std::thread::hardware_concurrency() / 4, 1, 3);
        std::vector<std::future<Built>> made(batches.size());
        for (size_t i = 0; i < batches.size(); ++i) {
            for (size_t k = i; k < batches.size() && k <= i + ahead; ++k)
                if (!made[k].valid()) made[k] = std::async([&build, &b = batches[k]] { return build(b); });
            store(batches[i], made[i].get());
            made[i] = {};
        }
        for (Animated& a : models_) {
            if (a.layers.empty()) {
                if (ends == 1)
                    for (Key& key : a.keys) key.second = key.first;
                continue;
            }
            scene::Mesh& base = bases[&a];
            for (Layer& l : a.layers)
                for (Key& key : l.keys)
                    for (scene::Mesh* m : {&key.first, &key.second})
                        if (m->vertices.size() != base.vertices.size() || m->indices.size() != base.indices.size()) *m = base;
            a.keys[0].first = a.keys[0].second = std::move(base);
        }
    } catch (const std::exception& e) {
        LOG_WARN("Animated models: %s; they stay still", e.what());
        models_.clear();
        return;
    }
    // A key whose two ends do not line up (another count of vertices) is shown at its first end.
    // Precompute sanitized indices, conservative bounding spheres (covering both ends of the morph
    // and any layers), and conservative minimum vertex alphas once at load time.
    const size_t tex_count = textures_.textures.size();
    for (Animated& a : models_) {
        a.key_pad.assign(a.keys.size(), 0.0f);
        float layer_pad = 0.0f;
        for (const Layer& l : a.layers) {
            for (const Key& lk : l.keys) {
                if (a.keys.empty() || lk.first.vertices.size() != a.keys[0].first.vertices.size()) continue;
                const auto& base = a.keys[0].first.vertices;
                for (const scene::Mesh* m : {&lk.first, &lk.second}) {
                    if (m->vertices.size() != base.size()) continue;
                    float md2 = 0.0f;
                    for (size_t v = 0; v < base.size(); ++v) {
                        const float dx = m->vertices[v].pos[0] - base[v].pos[0];
                        const float dy = m->vertices[v].pos[1] - base[v].pos[1];
                        const float dz = m->vertices[v].pos[2] - base[v].pos[2];
                        md2 = std::max(md2, dx * dx + dy * dy + dz * dz);
                        if (((m->vertices[v].color ^ base[v].color) & 0xFF000000u) != 0) a.alpha_anim = true;
                    }
                    layer_pad += md2 > 0.0f ? std::sqrt(md2) : 0.0f;
                }
            }
        }
        for (size_t ki = 0; ki < a.keys.size(); ++ki) {
            Key& key = a.keys[ki];
            if (key.first.vertices.size() != key.second.vertices.size() || key.first.indices.size() != key.second.indices.size())
                key.second = key.first;
            float max_d2 = 0.0f;
            for (size_t v = 0; v < key.first.vertices.size(); ++v) {
                const scene::Vertex &f = key.first.vertices[v], &t = key.second.vertices[v];
                const float dx = t.pos[0] - f.pos[0], dy = t.pos[1] - f.pos[1], dz = t.pos[2] - f.pos[2];
                const float d2 = dx * dx + dy * dy + dz * dz;
                if (d2 > max_d2) max_d2 = d2;
                if (((f.color ^ t.color) & 0xFF000000u) != 0) a.alpha_anim = true;
            }
            const float pad = (max_d2 > 0.0f ? std::sqrt(max_d2) : 0.0f) + layer_pad;
            a.key_pad[ki] = pad;
            const scene::Mesh& m = key.first;
            const u32 nv = u32(m.vertices.size());
            if (nv > 0) {
                float lo[3], hi[3];
                for (int k = 0; k < 3; ++k) lo[k] = hi[k] = m.vertices[0].pos[k];
                for (const scene::Vertex& v : m.vertices)
                    for (int k = 0; k < 3; ++k) lo[k] = std::min(lo[k], v.pos[k]), hi[k] = std::max(hi[k], v.pos[k]);
                key.center = {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f};
                float r2 = 0.0f;
                for (const scene::Vertex& v : m.vertices) {
                    const float dx = v.pos[0] - key.center.x, dy = v.pos[1] - key.center.y, dz = v.pos[2] - key.center.z;
                    r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
                }
                key.radius = std::sqrt(r2) + pad;
            }
            key.clean_indices.clear();
            key.clean_primitives.clear();
            key.primitive_spheres.clear();
            key.primitive_min_alpha.clear();
            for (const scene::Primitive& p : m.primitives) {
                scene::Primitive q = p;
                q.first_index = u32(key.clean_indices.size());
                const u32 end = std::min<u32>(p.first_index + p.index_count, u32(m.indices.size()));
                const u32 tri_end = p.first_index + (end > p.first_index ? (end - p.first_index) / 3 * 3 : 0);
                for (u32 i = p.first_index; i < tri_end; i += 3) {
                    const u32 i0 = m.indices[i], i1 = m.indices[i + 1], i2 = m.indices[i + 2];
                    if (i0 >= nv || i1 >= nv || i2 >= nv) continue;
                    key.clean_indices.insert(key.clean_indices.end(), {i0, i1, i2});
                }
                q.index_count = u32(key.clean_indices.size()) - q.first_index;
                if (q.texture >= int(tex_count)) q.texture = -1;
                if (!q.index_count) continue;
                key.clean_primitives.push_back(q);
                const u32* idx = key.clean_indices.data() + q.first_index;
                float lo[3], hi[3];
                for (int k = 0; k < 3; ++k) lo[k] = hi[k] = m.vertices[idx[0]].pos[k];
                for (u32 i = 0; i < q.index_count; ++i)
                    for (int k = 0; k < 3; ++k)
                        lo[k] = std::min(lo[k], m.vertices[idx[i]].pos[k]), hi[k] = std::max(hi[k], m.vertices[idx[i]].pos[k]);
                gt3r::render::GpuModel::MeshInfo::Sphere sp;
                sp.center = {(lo[0] + hi[0]) * 0.5f, (lo[1] + hi[1]) * 0.5f, (lo[2] + hi[2]) * 0.5f};
                float r2 = 0.0f;
                u8 min_a = a.alpha_anim ? u8(0) : u8(255);
                for (u32 i = 0; i < q.index_count; ++i) {
                    const scene::Vertex& vtx = m.vertices[idx[i]];
                    const float dx = vtx.pos[0] - sp.center.x, dy = vtx.pos[1] - sp.center.y, dz = vtx.pos[2] - sp.center.z;
                    r2 = std::max(r2, dx * dx + dy * dy + dz * dz);
                    if (!a.alpha_anim) min_a = std::min(min_a, u8(vtx.color >> 24));
                }
                sp.radius = std::sqrt(r2) + pad;
                key.primitive_spheres.push_back(sp);
                key.primitive_min_alpha.push_back(min_a);
            }
        }
    }
    // (Every script draws from one generator of random numbers, the main thread's.)
    if (!gt3r::render::DeferredUploads::current()) restart();
    LOG_INFO("Animated models: %zu of the set's, %d key shapes at most, %zu poses decoded", models_.size(), most_cases, meshes);
}

std::vector<u32> AnimatedModels::models() const {
    std::vector<u32> out;
    for (const Animated& a : models_) out.push_back(a.model);
    return out;
}

// The questions of a course's people (docs/formats/course.md): 0 the distance to the nearest
// car, 1 the time until one is level with the place, 2 the nearest car's bearing from the
// person's facing.
float AnimatedModels::ask(u32 id, std::span<const u32> cells, std::span<const CarState> cars) const {
    if (cells.size() < 3 || id > 2) return 0;
    const float x = as_f(cells[0]), y = as_f(cells[1]), z = as_f(cells[2]);
    if (id == 1) {
        float soonest = 1e9f;
        for (const CarState& c : cars) {
            const float dx = x - c.position.x, dy = y - c.position.y, dz = z - c.position.z;
            const float closing = c.velocity.x * dx + c.velocity.y * dy + c.velocity.z * dz;
            if (std::fabs(closing) > 1e-3f) {
                const float t = (dx * dx + dy * dy + dz * dz) / closing;
                if (std::fabs(t) < std::fabs(soonest)) soonest = t;
            }
        }
        return soonest;
    }
    float nearest2 = 1e18f;
    size_t best = cars.size();
    float bdx = 0, bdz = 0;
    for (size_t i = 0; i < cars.size(); ++i) {
        const CarState& c = cars[i];
        const float dx = x - c.position.x, dy = y - c.position.y, dz = z - c.position.z;
        const float d2 = dx * dx + dy * dy + dz * dz;
        if (d2 < nearest2) {
            nearest2 = d2;
            best = i;
            bdx = dx, bdz = dz;
        }
    }
    if (id == 0) return best < cars.size() ? std::sqrt(nearest2) : 1e9f;
    if (best < cars.size() && cells.size() >= 6) {
        const float fc = as_f(cells[3]), fs = as_f(cells[5]);
        return std::atan2(-bdx * fs + bdz * fc, -bdx * fc - bdz * fs);
    }
    return 0.0f;
}

void AnimatedModels::restart() {
    if (script_.empty()) return;
    state_ = mdls::ScriptState(script_);
    time_ = 0;
    const mdls::ScriptCallback none = [](u32, std::span<const u32>) { return 1e9f; };
    for (const mdls::Script::Entries& e : script_.models)
        if (e.setup >= 0) mdls::run_script(script_, e.setup, state_, none);
}

void AnimatedModels::tick(float seconds, std::span<const CarState> cars) {
    if (script_.empty()) return;
    // The time in whole milliseconds, moved on by each step's own.
    time_ += std::trunc(double(seconds) * 1000.0);
    state_.set_host(time_cell_, u32(s32(time_)));
    state_.set_host_f(step_cell_, seconds);
    const mdls::ScriptCallback cb = [&](u32 id, std::span<const u32> cells) { return ask(id, cells, cars); };
    for (const mdls::Script::Entries& e : script_.models)
        if (e.tick >= 0) mdls::run_script(script_, e.tick, state_, cb);
}

// The registers' matrix commands in program order, as the draw program applies them to its matrix
// (each multiplies it from the left, as 0x10 .. 0x16 do): 0x44 a 4 x 4 matrix (16 cells), 0x45
// translate (3), 0x46 scale (3), 0x48 a turn by an angle in degrees about an axis (4 cells: the angle,
// then the axis: builtin_ra, rx, ry, rz), 0x49 / 0x4A / 0x4B a turn about x / y / z (degrees).
std::array<float, 16> AnimatedModels::move_matrix(std::span<const Move> moves) const {
    auto f = [&](int cell) { return cell >= 0 && size_t(cell) < state_.registers.size() ? state_.register_f(u32(cell)) : 0.0f; };
    constexpr float kRad = 3.14159265f / 180.0f;
    Mat out = kId;
    for (const Move& mv : moves) {
        Mat r = kId;
        switch (mv.op) {
        case 0x44:
            for (int k = 0; k < 16; ++k) r[size_t(k)] = f(mv.cell + k);
            break;
        case 0x45: r[12] = f(mv.cell), r[13] = f(mv.cell + 1), r[14] = f(mv.cell + 2); break;
        case 0x46: r[0] = f(mv.cell), r[5] = f(mv.cell + 1), r[10] = f(mv.cell + 2); break;
        case 0x48: r = rotation(f(mv.cell + 1), f(mv.cell + 2), f(mv.cell + 3), f(mv.cell) * kRad); break;
        case 0x49: r = rotation(1, 0, 0, f(mv.cell) * kRad); break;
        case 0x4A: r = rotation(0, 1, 0, f(mv.cell) * kRad); break;
        case 0x4B: r = rotation(0, 0, 1, f(mv.cell) * kRad); break;
        default: break;
        }
        out = mul(r, out);
    }
    return out;
}

void AnimatedModels::pose(std::span<const CarState> cars) {
    const mdls::ScriptCallback cb = [&](u32 id, std::span<const u32> cells) { return ask(id, cells, cars); };
    poses_.resize(models_.size());
    auto weight = [&](int cell) { return cell >= 0 ? std::clamp(state_.register_f(u32(cell)), 0.0f, 1.0f) : 0.0f; };
    for (size_t i = 0; i < models_.size(); ++i) {
        const Animated& a = models_[i];
        Pose& p = poses_[i];
        // Each model's draw script, then what its program reads of the registers (a later model's script may change them).
        if (script_.models[a.model].draw >= 0) mdls::run_script(script_, script_.models[a.model].draw, state_, cb);
        p.key = -1;
        // A switch value without a case draws nothing.
        int k = a.switch_cell >= 0 && a.layers.empty() ? state_.register_i(u32(a.switch_cell)) : 0;
        if (a.switch2_cell >= 0) {
            const int kb = state_.register_i(u32(a.switch2_cell));
            if (k < 0 || kb < 0 || kb >= a.cases2 || size_t(k) >= a.keys.size() / size_t(a.cases2)) continue;
            k = k * a.cases2 + kb;
        }
        if (k < 0 || size_t(k) >= a.keys.size() || a.keys[size_t(k)].first.vertices.empty()) continue;
        p.key = k;
        p.weight = a.layers.empty() ? weight(a.weight_cell) : 0.0f;
        p.layers.clear();
        for (const Layer& l : a.layers) p.layers.push_back({state_.register_i(u32(l.switch_cell)), weight(l.weight_cell)});
        // The model moved and turned as its program asks by the registers (row vectors: v' = v M). The shapes as decoded
        // stand where the program's matrix put them without the moves: taken back into the frame the moves turn in (the
        // matrix at the first move), moved, and put back.
        if (!a.moves.empty()) p.move = mul(mul(a.pivot_inverse, move_matrix(a.moves)), a.pivot);
    }
}

void AnimatedModels::build(std::vector<scene::Mesh>& out, std::span<const u8> wanted) const {
    for (size_t i = 0; i < models_.size() && i < poses_.size(); ++i) {
        const Animated& a = models_[i];
        const Pose& p = poses_[i];
        if (p.key < 0 || (!wanted.empty() && (a.model >= wanted.size() || !wanted[a.model]))) continue;
        const Key& key = a.keys[size_t(p.key)];
        scene::Mesh mesh = key.first;
        // Vertex by vertex from `from` toward what it is at `end`, by the weight.
        auto toward = [&](const scene::Mesh& from_mesh, const scene::Mesh& end, float w) {
            for (size_t v = 0; v < mesh.vertices.size(); ++v) {
                scene::Vertex& vx = mesh.vertices[v];
                const scene::Vertex &from = from_mesh.vertices[v], &to = end.vertices[v];
                for (int j = 0; j < 3; ++j) vx.pos[j] += (to.pos[j] - from.pos[j]) * w, vx.normal[j] += (to.normal[j] - from.normal[j]) * w;
                for (int j = 0; j < 2; ++j) vx.uv[j] += (to.uv[j] - from.uv[j]) * w;
                if (from.color == to.color) continue;
                u32 color = 0;
                for (int j = 0; j < 32; j += 8) {
                    const float c = float((vx.color >> j) & 0xFF) + (float((to.color >> j) & 0xFF) - float((from.color >> j) & 0xFF)) * w;
                    color |= u32(std::clamp(std::lround(c), 0L, 255L)) << j;
                }
                vx.color = color;
            }
        };
        if (a.layers.empty() && p.weight > 0) toward(key.first, key.second, p.weight);
        // (A layer's vertices are its own: what each changes of the first cases' model adds up.)
        for (size_t l = 0; l < a.layers.size() && l < p.layers.size(); ++l) {
            const auto [c, w] = p.layers[l];
            if (c < 0 || size_t(c) >= a.layers[l].keys.size()) continue;
            const Key& lk = a.layers[l].keys[size_t(c)];
            toward(key.first, lk.first, 1), toward(lk.first, lk.second, w);
        }
        if (!a.moves.empty()) {
            const std::array<float, 16>& m = p.move;
            for (scene::Vertex& v : mesh.vertices) {
                const float q[3] = {v.pos[0], v.pos[1], v.pos[2]}, n[3] = {v.normal[0], v.normal[1], v.normal[2]};
                for (int j = 0; j < 3; ++j) {
                    v.pos[j] = q[0] * m[size_t(j)] + q[1] * m[size_t(4 + j)] + q[2] * m[size_t(8 + j)] + m[size_t(12 + j)];
                    v.normal[j] = n[0] * m[size_t(j)] + n[1] * m[size_t(4 + j)] + n[2] * m[size_t(8 + j)];
                }
            }
        }
        out.push_back(std::move(mesh));
    }
}

void AnimatedModels::build_gpu_fast(std::span<const u8> wanted, std::vector<scene::Vertex>& verts,
                                    std::vector<u32>& indices, std::vector<gt3r::render::GpuModel::MeshInfo>& meshes,
                                    gt3r::render::GpuModel* gpu, FastCache& cache, bool& unchanged, bool& verts_only) const {
    unchanged = false;
    verts_only = false;
    size_t idx = 0;
    bool same_topo = cache.valid;
    bool all_same = cache.valid;
    size_t total_verts = 0, total_indices = 0, mesh_count = 0;
    for (size_t i = 0; i < models_.size() && i < poses_.size(); ++i) {
        const Animated& a = models_[i];
        const Pose& p = poses_[i];
        if (p.key < 0 || (!wanted.empty() && (a.model >= wanted.size() || !wanted[a.model]))) continue;
        const Key& key = a.keys[size_t(p.key)];
        total_verts += key.first.vertices.size();
        total_indices += key.clean_indices.size();
        ++mesh_count;
        if (same_topo) {
            if (idx >= cache.keys.size() || cache.keys[idx].first != u32(i) || cache.keys[idx].second != p.key) {
                same_topo = false;
                all_same = false;
            } else if (all_same) {
                if (cache.weights[idx] != p.weight || cache.layers[idx] != p.layers ||
                    (!a.moves.empty() && cache.moves[idx] != p.move))
                    all_same = false;
            }
        }
        ++idx;
    }
    if (same_topo && idx != cache.keys.size()) same_topo = all_same = false;
    if (same_topo && all_same) {
        unchanged = true;
        verts_only = true;
        return;
    }

    auto transform_pt = [](const std::array<float, 16>& m, gt3r::render::Vec3 p) {
        return gt3r::render::Vec3{p.x * m[0] + p.y * m[4] + p.z * m[8] + m[12],
                                  p.x * m[1] + p.y * m[5] + p.z * m[9] + m[13],
                                  p.x * m[2] + p.y * m[6] + p.z * m[10] + m[14]};
    };
    auto move_scale = [](const std::array<float, 16>& m) {
        float s2 = 0.0f;
        for (int r = 0; r < 3; ++r) {
            const float x = m[size_t(r * 4)], y = m[size_t(r * 4 + 1)], z = m[size_t(r * 4 + 2)];
            s2 = std::max(s2, x * x + y * y + z * z);
        }
        return std::sqrt(s2);
    };
    auto fill_verts = [&](scene::Vertex* dst, const Animated& a, const Pose& p, const Key& key) {
        const size_t nv = key.first.vertices.size();
        const scene::Vertex* f0 = key.first.vertices.data();
        if (a.layers.empty() && p.weight <= 0.0f) {
            std::memcpy(dst, f0, nv * sizeof(scene::Vertex));
        } else if (a.layers.empty() && p.weight >= 1.0f) {
            std::memcpy(dst, key.second.vertices.data(), nv * sizeof(scene::Vertex));
        } else {
            std::memcpy(dst, f0, nv * sizeof(scene::Vertex));
            auto toward = [&](const scene::Mesh& from_mesh, const scene::Mesh& end, float w) {
                const scene::Vertex* from = from_mesh.vertices.data();
                const scene::Vertex* to = end.vertices.data();
                for (size_t v = 0; v < nv; ++v) {
                    scene::Vertex& vx = dst[v];
                    vx.pos[0] += (to[v].pos[0] - from[v].pos[0]) * w;
                    vx.pos[1] += (to[v].pos[1] - from[v].pos[1]) * w;
                    vx.pos[2] += (to[v].pos[2] - from[v].pos[2]) * w;
                    vx.normal[0] += (to[v].normal[0] - from[v].normal[0]) * w;
                    vx.normal[1] += (to[v].normal[1] - from[v].normal[1]) * w;
                    vx.normal[2] += (to[v].normal[2] - from[v].normal[2]) * w;
                    vx.uv[0] += (to[v].uv[0] - from[v].uv[0]) * w;
                    vx.uv[1] += (to[v].uv[1] - from[v].uv[1]) * w;
                    if (from[v].color != to[v].color) {
                        u32 color = 0;
                        for (int j = 0; j < 32; j += 8) {
                            const float c = float((vx.color >> j) & 0xFF) +
                                            (float((to[v].color >> j) & 0xFF) - float((from[v].color >> j) & 0xFF)) * w;
                            color |= u32(std::clamp(std::lround(c), 0L, 255L)) << j;
                        }
                        vx.color = color;
                    }
                }
            };
            if (a.layers.empty() && p.weight > 0.0f) toward(key.first, key.second, p.weight);
            for (size_t l = 0; l < a.layers.size() && l < p.layers.size(); ++l) {
                const auto [c, w] = p.layers[l];
                if (c < 0 || size_t(c) >= a.layers[l].keys.size()) continue;
                const Key& lk = a.layers[l].keys[size_t(c)];
                toward(key.first, lk.first, 1.0f);
                if (w > 0.0f) toward(lk.first, lk.second, w);
            }
        }
        if (!a.moves.empty()) {
            const std::array<float, 16>& m = p.move;
            for (size_t v = 0; v < nv; ++v) {
                scene::Vertex& vx = dst[v];
                const float q0 = vx.pos[0], q1 = vx.pos[1], q2 = vx.pos[2];
                const float n0 = vx.normal[0], n1 = vx.normal[1], n2 = vx.normal[2];
                vx.pos[0] = q0 * m[0] + q1 * m[4] + q2 * m[8] + m[12];
                vx.pos[1] = q0 * m[1] + q1 * m[5] + q2 * m[9] + m[13];
                vx.pos[2] = q0 * m[2] + q1 * m[6] + q2 * m[10] + m[14];
                vx.normal[0] = n0 * m[0] + n1 * m[4] + n2 * m[8];
                vx.normal[1] = n0 * m[1] + n1 * m[5] + n2 * m[9];
                vx.normal[2] = n0 * m[2] + n1 * m[6] + n2 * m[10];
            }
        }
    };

    verts.resize(total_verts);
    scene::Vertex* vdst = verts.data();
    if (same_topo && gpu && gpu->meshes().size() == mesh_count && gpu->vertex_count() == total_verts) {
        verts_only = true;
        size_t mi = 0;
        for (size_t i = 0; i < models_.size() && i < poses_.size(); ++i) {
            const Animated& a = models_[i];
            const Pose& p = poses_[i];
            if (p.key < 0 || (!wanted.empty() && (a.model >= wanted.size() || !wanted[a.model]))) continue;
            const Key& key = a.keys[size_t(p.key)];
            fill_verts(vdst, a, p, key);
            vdst += key.first.vertices.size();
            cache.weights[mi] = p.weight;
            cache.layers[mi] = p.layers;
            if (!a.moves.empty()) {
                cache.moves[mi] = p.move;
                if (auto* info = gpu->mutable_mesh(mi)) {
                    const float sc = move_scale(p.move);
                    info->center = transform_pt(p.move, key.center);
                    info->radius = key.radius * sc;
                    for (size_t pi = 0; pi < key.primitive_spheres.size() && pi < info->primitive_spheres.size(); ++pi) {
                        info->primitive_spheres[pi].center = transform_pt(p.move, key.primitive_spheres[pi].center);
                        info->primitive_spheres[pi].radius = key.primitive_spheres[pi].radius * sc;
                    }
                }
            }
            ++mi;
        }
        return;
    }

    // Topology changed: emit flat vertices, flat indices, and precomputed MeshInfos directly.
    indices.resize(total_indices);
    u32* idst = indices.data();
    meshes.clear();
    meshes.reserve(mesh_count);
    cache.keys.clear();
    cache.weights.clear();
    cache.moves.clear();
    cache.layers.clear();
    cache.keys.reserve(mesh_count);
    cache.weights.reserve(mesh_count);
    cache.moves.reserve(mesh_count);
    cache.layers.reserve(mesh_count);
    u32 voff = 0, ioff = 0;
    for (size_t i = 0; i < models_.size() && i < poses_.size(); ++i) {
        const Animated& a = models_[i];
        const Pose& p = poses_[i];
        if (p.key < 0 || (!wanted.empty() && (a.model >= wanted.size() || !wanted[a.model]))) continue;
        const Key& key = a.keys[size_t(p.key)];
        const size_t nv = key.first.vertices.size();
        const size_t ni = key.clean_indices.size();
        fill_verts(vdst, a, p, key);
        if (ni) std::memcpy(idst, key.clean_indices.data(), ni * sizeof(u32));
        gt3r::render::GpuModel::MeshInfo info;
        info.transform = gt3r::render::Mat4::from(key.first.transform);
        info.lod = key.first.lod;
        info.node = key.first.node;
        info.vertex_offset = s32(voff);
        info.index_offset = ioff;
        info.primitives = key.clean_primitives;
        info.primitive_min_alpha = key.primitive_min_alpha;
        if (!a.moves.empty()) {
            const float sc = move_scale(p.move);
            info.center = transform_pt(p.move, key.center);
            info.radius = key.radius * sc;
            info.primitive_spheres.resize(key.primitive_spheres.size());
            for (size_t pi = 0; pi < key.primitive_spheres.size(); ++pi) {
                info.primitive_spheres[pi].center = transform_pt(p.move, key.primitive_spheres[pi].center);
                info.primitive_spheres[pi].radius = key.primitive_spheres[pi].radius * sc;
            }
        } else {
            info.center = key.center;
            info.radius = key.radius;
            info.primitive_spheres = key.primitive_spheres;
        }
        meshes.push_back(std::move(info));
        cache.keys.push_back({u32(i), p.key});
        cache.weights.push_back(p.weight);
        cache.moves.push_back(p.move);
        cache.layers.push_back(p.layers);
        vdst += nv, idst += ni;
        voff += u32(nv), ioff += u32(ni);
    }
    cache.valid = true;
}

std::vector<scene::Mesh> AnimatedModels::meshes(std::span<const CarState> cars) {
    pose(cars);
    std::vector<scene::Mesh> out;
    out.reserve(models_.size());
    build(out, {});
    return out;
}

} // namespace gt4r::race
