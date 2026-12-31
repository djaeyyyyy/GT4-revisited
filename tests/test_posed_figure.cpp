// The people skinned as they are drawn (race/posed_figure.h): the pit crew and the license tests' staff. On the discs of
// GT4R_DISC; the test that draws them also needs GT3R_TEST_GPU=1 and a Vulkan or Metal device.
#include "test_framework.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/race/license_scene.h"
#include "gt4r/race/pit_scene.h"

#include <SDL3/SDL.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <memory>

using namespace gt4r;
namespace render = gt3r::render;

namespace {

std::optional<Bytes> pit_file(Disc& disc, const std::string& name) {
    const gt3r::Volume::Entry* e = disc.volume().find(name);
    if (!e) e = disc.volume().find(name + "_PAL");
    if (!e) return std::nullopt;
    return disc.volume().read(*e);
}

// The farthest a vertex and a normal's component of the bound pose are from the exact one's, over every motion of the file.
void check_people(const Bytes& file, const char* name) {
    std::map<std::string, menu::SkeletonMotion::Name> names;
    const auto motions = menu::SkeletonMotion::parse_all(ByteSpan(file).subspan(rd32(file, 4)), names);
    for (const size_t section : {size_t(12), size_t(16)}) {
        const ByteSpan set = ByteSpan(file).subspan(rd32(file, section));
        const auto bones = mdls::read_bones(set);
        const auto table = mdls::SkinTable::of(set);
        gt3r::gtm1::Options o;
        for (const mdls::Symbol& s : mdls::read_symbols(set))
            if (s.name == "SKINNING") o.node = int(s.value);
        const auto stored = mdls::build_model(set, o, mdls::Scene{}, name).meshes;
        const mdls::BoundSkin bound(stored, table);
        CHECK(bound.skinned() > 0);
        std::vector<gt3r::scene::Mesh> exact, fast;
        float position = 0, normal = 0;
        for (const auto& m : motions)
            for (size_t q = 0; q < m.sequences.size(); ++q)
                for (float t = 0; t < m.sequences[q].length; t += 0.25f) {
                    const mdls::Palette p = menu::palette(bones, m.nodes(m.pose(int(q), t, 0), render::Mat4::identity()));
                    mdls::pose(stored, table, p, exact);
                    bound.pose(p, fast);
                    for (size_t k = 0; k < exact.size(); ++k)
                        for (size_t v = 0; v < exact[k].vertices.size(); ++v)
                            for (int r = 0; r < 3; ++r) {
                                position = std::max(position, std::fabs(exact[k].vertices[v].pos[r] - fast[k].vertices[v].pos[r]));
                                normal = std::max(normal, std::fabs(exact[k].vertices[v].normal[r] - fast[k].vertices[v].normal[r]));
                            }
                }
        std::printf("  %s, section %zu: off by %.3g m, normals %.3g\n", name, section / 4, double(position), double(normal));
        CHECK(position < 5e-6f && normal < 2e-6f);
    }
}

} // namespace

TEST(posed_people_near_exact_pose_disc) {
    size_t ran = 0;
    for (const auto& disc : test::discs())
        for (const char* name : {"pit/pit_001", "pit/license_001"})
            if (const std::optional<Bytes> file = pit_file(*disc, name)) ++ran, check_people(*file, name);
    if (!ran) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
}

// A person's vertices are moved once for a step of the scene however many pictures show it, and not at all while he holds still.
TEST(posed_people_skinned_when_they_move_disc) {
    const char* mode = SDL_getenv("GT3R_TEST_GPU");
    if (!mode || SDL_strcmp(mode, "1") != 0) SKIP("needs GT3R_TEST_GPU and a Vulkan or Metal device");
    std::optional<Bytes> pit, license;
    for (const auto& disc : test::discs())
        if (!pit || !license) pit = pit_file(*disc, "pit/pit_001"), license = pit_file(*disc, "pit/license_001");
    if (!pit || !license) SKIP("set GT4R_DISC to a Gran Turismo 4 disc");
    const bool video = SDL_InitSubSystem(SDL_INIT_VIDEO);
    CHECK(video);
    if (!video) return;
    struct QuitVideo {
        ~QuitVideo() { SDL_QuitSubSystem(SDL_INIT_VIDEO); }
    } quit;
    std::unique_ptr<SDL_Window, decltype(&SDL_DestroyWindow)> window(
        SDL_CreateWindow("Posed people test", 320, 180, SDL_WINDOW_HIDDEN | SDL_WINDOW_NOT_FOCUSABLE), SDL_DestroyWindow);
    CHECK(window);
    if (!window) return;
    render::GpuOptions options;
    options.msaa = 1, options.vsync = false;
    const auto ctx = render::GpuContext::create(window.get(), options);
    CHECK(ctx);
    if (!ctx) return;

    const float dt = 1 / 60.0f;
    std::vector<render::DrawItem> items;
    {
        using race::PitScene;
        PitScene scene(ctx.get(), *pit);
        scene.set_shadow_shear({0.5f, 0, 0.5f});
        scene.set_car(0, {});
        PitScene::Car c;
        c.has_box = true;
        std::vector<PitScene::Wheel> wheels;
        const auto step = [&] { scene.step({&c, 1}, 0, dt, [](const char*) {}); };
        const auto draw = [&] {
            const size_t before = scene.skinned();
            items.clear(), wheels.clear();
            scene.add_items(items, wheels, 0);
            return scene.skinned() - before;
        };
        step();
        c.stage = 1, c.kind = 2, c.service = 0x1C; // tires and fuel
        for (int i = 0; i < 120; ++i) step();
        CHECK(scene.active(0));
        CHECK(draw() == 2 * PitScene::kMen); // each man and his shadow
        const size_t shown = items.size();
        CHECK(draw() == 0 && items.size() == shown);
        step();
        const size_t moved = draw();
        CHECK(moved > 0 && moved <= 2 * PitScene::kMen && draw() == 0);
        // Two crews shown in turn (a split screen's halves), the second a little behind: each picture gets its own car's.
        scene.set_car(1, {});
        PitScene::Car cars[2] = {c, c};
        for (int i = 0; i < 100; ++i) cars[1].stage = i < 23 ? 0 : 1, scene.step(cars, 0, dt, [](const char*) {});
        CHECK(scene.active(1));
        for (int i = 0; i < 2; ++i) {
            CHECK(draw() > 0);
            const size_t before = scene.skinned();
            items.clear(), wheels.clear();
            scene.add_items(items, wheels, 1);
            CHECK(scene.skinned() > before);
        }
        // Back to a stop's earlier step, as a replay does.
        const auto keyframe = scene.running();
        for (int i = 0; i < 30; ++i) step();
        CHECK(draw() > 0);
        scene.set_running(keyframe);
        CHECK(draw() > 0 && draw() == 0 && items.size() == shown);
    }
    {
        using race::LicenseScene;
        LicenseScene scene(ctx.get(), *license);
        scene.set_shadow_shear({0.5f, 0, 0.5f});
        course::Runway::Place place;
        scene.start({place, place}, {}, [](float, float, float& y, render::Vec3*) { return y = 0, true; });
        const auto draw = [&] {
            const size_t before = scene.skinned();
            items.clear();
            scene.add_items(items);
            return scene.skinned() - before;
        };
        CHECK(draw() == 2 * LicenseScene::kMen && draw() == 0);
        scene.step(dt);
        const size_t moved = draw();
        CHECK(moved > 0 && moved <= 2 * LicenseScene::kMen && draw() == 0);
    }
}
