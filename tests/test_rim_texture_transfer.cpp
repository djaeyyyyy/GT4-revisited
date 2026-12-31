// The showroom wheel taking the race wheel's colors (race/rim_texture_transfer.h): the two lined up, then each texel the
// color of the race wheel's nearest color layer at the same point of the rim, whatever each picture's layout, laid over its own by
// that layer's alpha, its own alpha kept.

#include "test_framework.h"

#include "gt4r/race/rim_texture_transfer.h"

#include <algorithm>
#include <array>
#include <cmath>

using namespace gt4r;
namespace scene = gt3r::scene;

namespace {

// A round face across the axle, radius 1 at x = 0 (a 64-sided fan), drawn with one picture laid out by `uv` across y and
// (z + 1) / 2 down.
scene::Model face(u32 size, u32 color, float (*uv)(float)) {
    scene::Model m;
    scene::Mesh mesh;
    constexpr int kSides = 64;
    const auto vertex = [&](float y, float z) {
        scene::Vertex v;
        v.pos[1] = y, v.pos[2] = z;
        v.uv[0] = uv(y), v.uv[1] = (z + 1) / 2;
        mesh.vertices.push_back(v);
    };
    vertex(0, 0);
    for (int k = 0; k < kSides; ++k) vertex(std::cos(6.2831853f * float(k) / kSides), std::sin(6.2831853f * float(k) / kSides));
    for (u32 k = 0; k < kSides; ++k) mesh.indices.insert(mesh.indices.end(), {0u, 1 + k, 1 + (k + 1) % kSides});
    scene::Primitive p;
    p.index_count = 3 * kSides, p.texture = 0;
    mesh.primitives.push_back(p);
    m.meshes.push_back(mesh);
    scene::Texture t;
    t.width = t.height = size;
    t.rgba.edit().assign(size_t(size) * size, color);
    m.textures.push_back(t);
    return m;
}

// A texel of a `size` picture laid out as `face`'s whose middle lies well inside the face (radius under 0.85).
bool inside(u32 size, u32 x, u32 y) { return std::hypot((float(x) + 0.5f) / float(size) * 2 - 1, (float(y) + 0.5f) / float(size) * 2 - 1) < 0.85f; }

} // namespace

TEST(rim_texture_transfer_takes_the_race_color_at_each_point) {
    // The showroom picture as laid out across y; the race's mirrored, at twice the size, red rising across its width.
    scene::Model showroom = face(8, 0xC8FFFFFFu, [](float y) { return (y + 1) / 2; });
    scene::Model race = face(16, 0, [](float y) { return 1 - (y + 1) / 2; });
    std::vector<u32>& r = race.textures[0].rgba.edit();
    for (u32 y = 0; y < 16; ++y)
        for (u32 x = 0; x < 16; ++x) r[y * 16 + x] = 0xFF000000u | (y * 16) << 8 | x * 16;
    const race::RimTransfer done = race::take_race_rim_colors(showroom, race);
    CHECK(done.texels >= 40);
    CHECK(done.turn == 0); // (an even showroom face: nothing to line up by)
    const scene::Texture& t = showroom.textures[0];
    for (u32 y = 0; y < 8; ++y)
        for (u32 x = 0; x < 8; ++x) {
            if (!inside(8, x, y)) continue;
            const u32 px = t.rgba[y * 8 + x];
            // The race picture's texel under the showroom texel's middle: mirrored across, the same way down.
            CHECK(int(px & 0xFF) == int(232 - 32 * x));
            CHECK(int((px >> 8) & 0xFF) == int(32 * y + 8));
            CHECK((px >> 24) == 0xC8); // (the showroom rim's own alpha)
        }
}

TEST(rim_texture_transfer_leaves_a_wheel_without_race_triangles) {
    scene::Model showroom = face(4, 0xFF808080u, [](float y) { return (y + 1) / 2; });
    scene::Model none;
    CHECK(race::take_race_rim_colors(showroom, none).texels == 0);
    CHECK(showroom.textures[0].rgba[5] == 0xFF808080u);
}

TEST(rim_texture_transfer_keeps_the_showroom_color_without_a_race_layer) {
    // A race wheel over half the rim (y < 0): the other half keeps the showroom grey.
    scene::Model showroom = face(8, 0x80808080u, [](float y) { return (y + 1) / 2; });
    scene::Model race = face(8, 0xFF2020C0u, [](float y) { return (y + 1) / 2; });
    for (scene::Vertex& v : race.meshes[0].vertices) v.pos[1] = std::min(v.pos[1], 0.0f);
    race::take_race_rim_colors(showroom, race);
    const scene::Texture& t = showroom.textures[0];
    for (u32 y = 2; y < 6; ++y) {
        CHECK(t.rgba[y * 8 + 1] == 0x802020C0u);
        CHECK(t.rgba[y * 8 + 6] == 0x80808080u);
    }
}

TEST(rim_texture_transfer_reads_the_front_color_layer_only) {
    // The race wheel's face drawn three times about one place: red 1 cm out (towards -x, the outer side), a plain blue layer 5 mm
    // out, and an added green one at the showroom face (not a color layer). The showroom face takes the red seen first from outside.
    scene::Model showroom = face(4, 0xFF808080u, [](float y) { return (y + 1) / 2; });
    scene::Model race = face(4, 0xFF0000FFu, [](float y) { return (y + 1) / 2; });
    const auto layer = [&](float x, u32 color, u32 flags) {
        scene::Mesh m = race.meshes[0];
        for (scene::Vertex& v : m.vertices) v.pos[0] = x;
        m.primitives[0].texture = int(race.textures.size()), m.primitives[0].flags |= flags;
        scene::Texture t = race.textures[0];
        t.rgba.edit().assign(16, color);
        race.textures.push_back(t);
        race.meshes.push_back(m);
    };
    for (scene::Vertex& v : race.meshes[0].vertices) v.pos[0] = -0.01f;
    layer(-0.005f, 0xFFFF0000u, 0);
    layer(0.0f, 0xFF00FF00u, scene::kAdditive);
    race::take_race_rim_colors(showroom, race);
    for (u32 y = 0; y < 4; ++y)
        for (u32 x = 0; x < 4; ++x)
            if (inside(4, x, y)) CHECK(showroom.textures[0].rgba[y * 4 + x] == 0xFF0000FFu);
}

TEST(rim_texture_transfer_blends_by_the_race_layers_alpha) {
    // The race layer seen first from outside see-through over the picture's left half (black there) and solid blue on the right, a
    // solid red layer behind it (inwards, +x). Through the see-through half nothing further is read: the showroom grey stays; the right half takes the blue.
    scene::Model showroom = face(8, 0xFF808080u, [](float y) { return (y + 1) / 2; });
    scene::Model race = face(8, 0xFFFF0000u, [](float y) { return (y + 1) / 2; });
    std::vector<u32>& f = race.textures[0].rgba.edit();
    for (u32 y = 0; y < 8; ++y)
        for (u32 x = 0; x < 8; ++x) f[y * 8 + x] = x < 4 ? 0x00000000u : (x == 4 ? 0x80FF0000u : 0xFFFF0000u);
    scene::Mesh back = race.meshes[0];
    for (scene::Vertex& v : back.vertices) v.pos[0] = 0.2f;
    back.primitives[0].texture = 1;
    scene::Texture red = race.textures[0];
    red.rgba.edit().assign(64, 0xFF0000FFu);
    race.textures.push_back(red);
    race.meshes.push_back(back);
    race::take_race_rim_colors(showroom, race);
    const scene::Texture& t = showroom.textures[0];
    for (u32 y = 2; y < 6; ++y) {
        CHECK(t.rgba[y * 8 + 1] == 0xFF808080u); // (see-through: the showroom grey, not the red behind)
        CHECK(t.rgba[y * 8 + 6] == 0xFFFF0000u); // (solid: the blue)
        const u32 half = t.rgba[y * 8 + 4];      // (half alpha: half way between)
        CHECK(std::abs(int((half >> 16) & 0xFF) - 0xC0) <= 1 && std::abs(int(half & 0xFF) - 0x40) <= 1);
    }
}

TEST(rim_texture_transfer_lines_the_wheels_up) {
    // The same solid wedge on both faces (from +y towards +z, 0 to 60 degrees; open elsewhere), the race one turned 90 degrees on:
    // the line-up finds 90, and the showroom wedge takes the race wedge's color.
    const auto wedge = [](u32 color, float from) {
        scene::Model m = face(64, 0, [](float y) { return (y + 1) / 2; });
        std::vector<u32>& p = m.textures[0].rgba.edit();
        for (u32 y = 0; y < 64; ++y)
            for (u32 x = 0; x < 64; ++x) {
                const float py = (float(x) + 0.5f) / 32 - 1, pz = (float(y) + 0.5f) / 32 - 1;
                float a = std::atan2(pz, py) * 57.29578f - from;
                while (a < 0) a += 360;
                const float r = std::hypot(py, pz);
                p[y * 64 + x] = a < 60 && r > 0.3f && r < 0.95f ? color : 0x00000000u;
            }
        return m;
    };
    scene::Model showroom = wedge(0xFF808080u, 0);
    const scene::Model race = wedge(0xFF2020C0u, 90);
    const race::RimTransfer done = race::take_race_rim_colors(showroom, race);
    CHECK(std::fabs(done.turn - 90) <= 1);
    CHECK(done.match >= race::kMatch);
    // A texel inside the showroom wedge (30 degrees, half way out): the race blue.
    const u32 x = u32((0.6f * std::cos(0.5236f) + 1) * 32), y = u32((0.6f * std::sin(0.5236f) + 1) * 32);
    CHECK((showroom.textures[0].rgba[y * 64 + x] & 0x00FFFFFFu) == 0x002020C0u);
}

TEST(rim_texture_transfer_sums_every_turn) {
    // Two rings of multiples of 1/4096, whose products and sums a double holds exactly: each turn's sum against the plain one.
    std::array<float, race::kTurnSteps> a, b;
    u32 seed = 1;
    const auto next = [&] { return float(int((seed = seed * 1664525u + 1013904223u) >> 19) - 4096) / 4096; };
    for (float& v : a) v = next();
    for (float& v : b) v = next();
    const std::array<double, race::kTurnSteps> sums = race::turn_sums(a.data(), b.data());
    int same = 0;
    for (size_t turn = 0; turn < sums.size(); ++turn) {
        double sum = 0;
        for (size_t k = 0; k < a.size(); ++k) sum += double(a[k]) * double(b[(k + turn) % b.size()]);
        same += sums[turn] == sum;
    }
    CHECK(same == race::kTurnSteps);
}

TEST(rim_texture_transfer_reaches_only_so_far) {
    // The race face 0.4 rim radii deeper than the showroom face: reached within half a 1.0-wide tire (0.5), not a 0.6-wide one's.
    const auto run = [](float width) {
        scene::Model showroom = face(8, 0xFF808080u, [](float y) { return (y + 1) / 2; });
        scene::Model race = face(8, 0xFF2020C0u, [](float y) { return (y + 1) / 2; });
        for (scene::Vertex& v : race.meshes[0].vertices) v.pos[0] = -0.4f;
        race::take_race_rim_colors(showroom, race, width);
        return showroom.textures[0].rgba[3 * 8 + 3];
    };
    CHECK(run(1.0f) == 0xFF2020C0u);
    CHECK(run(0.6f) == 0xFF808080u);
}

TEST(rim_texture_transfer_fades_with_the_slope) {
    // The showroom face tilted about z: at 80 degrees from facing along the axle the race color in full, at 87 half of it, from 89
    // (and a spoke's side, 90) none.
    const auto run = [](float degrees) {
        scene::Model showroom = face(8, 0xFF808080u, [](float y) { return (y + 1) / 2; });
        const float a = degrees / 57.29578f;
        for (scene::Vertex& v : showroom.meshes[0].vertices) {
            const float y = v.pos[1];
            v.pos[0] = y * std::sin(a), v.pos[1] = y * std::cos(a);
        }
        scene::Model race = face(8, 0xFF2020C0u, [](float y) { return (y + 1) / 2; });
        race::take_race_rim_colors(showroom, race, 1.0f);
        return showroom.textures[0].rgba[3 * 8 + 3];
    };
    CHECK(run(80) == 0xFF2020C0u);
    const u32 half = run(87);
    CHECK(std::abs(int(half & 0xFF) - 0xA0) <= 2 && std::abs(int((half >> 16) & 0xFF) - 0x50) <= 2);
    CHECK(run(89.5f) == 0xFF808080u);
    CHECK(run(90) == 0xFF808080u);
}
