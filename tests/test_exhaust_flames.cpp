// The afterfire's flames: the flame object's rule (no disc), then the flame's model set and a car's exhaust ends on
// the discs of GT4R_DISC. docs/formats/model.md "The exhaust's flame".

#include "test_framework.h"

#include "gt4r/formats/model/mdls.h"
#include "gt4r/race/exhaust_flames.h"

#include <cmath>

using namespace gt4r;

// The random number: always in [0, 1), spread over the range.
TEST(exhaust_flame_random) {
    for (const bool online_test : {false, true}) {
        ProgramRandom random{0x54321098, online_test};
        float lo = 1, hi = 0, sum = 0;
        const int n = 100000;
        for (int i = 0; i < n; ++i) {
            const float r = random.next01();
            CHECK(r >= 0 && r < 1);
            lo = std::min(lo, r), hi = std::max(hi, r), sum += r;
        }
        CHECK(lo < 0.01f && hi > 0.99f);
        // (The bit after the top one is dropped, which leans the numbers low: a mean of about 0.42.)
        CHECK(sum / n > 0.35f && sum / n < 0.5f);
    }
}

// The online public test's flames are drawn with its own random numbers: another roll from the same start.
TEST(exhaust_flames_online_test) {
    race::ExhaustFlames retail, test(true);
    retail.step(1.0f), test.step(1.0f);
    CHECK(retail.take_started() && test.take_started());
    CHECK(retail.flames()[0].roll != test.flames()[0].roll);
    test.reset();
    const float first = [&] { test.step(1.0f); return test.flames()[0].roll; }();
    test.reset(), test.step(1.0f);
    CHECK(test.flames()[0].roll == first);
}

// A rise of a strength of 1 starts all four flames together, each living 0.1 .. 0.2 s after a delay of 0.01 .. 0.03 s;
// the latch is set once; a held strength starts nothing more; a weak one (0.1 or less) never starts any.
TEST(exhaust_flames_rule) {
    race::ExhaustFlames f;
    f.step(0.05f);
    CHECK(!f.take_started());
    f.step(1.0f);
    CHECK(f.take_started() && !f.take_started());
    for (const race::ExhaustFlames::Flame& x : f.flames()) {
        CHECK(x.on && x.t < 0);
        CHECK(x.rate >= 5.0f && x.rate <= 10.0f + 1e-4f);
        CHECK(-x.t / x.rate >= 0.01f - 1e-6f && -x.t / x.rate <= 0.03f + 1e-6f);
        CHECK(x.size >= 0.8f && x.size < 1.2f && x.roll >= 0 && x.roll < 360);
    }
    CHECK(!f.showing());
    int shown = 0, steps = 0;
    while (steps < 60) {
        f.step(1.0f); // held: no new rise
        CHECK(!f.take_started());
        ++steps;
        if (f.showing()) ++shown;
        bool any = false;
        for (const race::ExhaustFlames::Flame& x : f.flames()) any |= x.on;
        if (!any) break;
    }
    CHECK(shown >= 4 && steps <= 14); // within 0.23 s of the start
    // Let go and risen again: flames anew.
    f.step(0);
    f.step(1.0f);
    CHECK(f.take_started());
    // A strength of 0.5 starts on about half of its rises.
    race::ExhaustFlames g;
    int starts = 0;
    for (int i = 0; i < 2000; ++i) {
        g.step(0.5f);
        starts += g.take_started();
        for (int k = 0; k < 20; ++k) g.step(0);
    }
    CHECK(starts > 700 && starts < 1300);
}

namespace {

Disc* gt4_disc() {
    for (Disc* d : test::reference_discs())
        if (d->info().game == Game::GT4 && d->volume().find("race/after_fire.mdl")) return d;
    return nullptr;
}

} // namespace

// The model set: model 0 the flame (a cone along +z, 1 m long) and model 1 the glow (a quad on y = 0), each with six
// frames chosen by the callback's id 0 and two key shapes blended by the morph weight; a car's two exhaust ends at its
// back pointing back.
TEST(exhaust_flames_disc) {
    Disc* disc = gt4_disc();
    if (!disc) SKIP("needs a Gran Turismo 4 disc (GT4R_DISC)");
    const Bytes set = disc->volume().read(*disc->volume().find("race/after_fire.mdl"));
    CHECK(mdls::is_mdls(set));
    const mdls::Header h = mdls::read_header(set);
    CHECK(h.models == 2 && h.shapes == 12);
    float longest = 0;
    for (int model = 0; model < 2; ++model) {
        for (int k = 0; k < 6; ++k) {
            float zmin[2] = {1e9f, 1e9f}, zmax[2] = {-1e9f, -1e9f}, ymax[2] = {-1e9f, -1e9f};
            for (int w = 0; w < 2; ++w) { // (each key drawn)
                mdls::Options o;
                o.model = model;
                o.scene.resolve_callbacks = true;
                o.scene.callback_values[0] = k;
                o.scene.morph_weight = float(w);
                const gt3r::scene::Model m = mdls::build_model(set, o, "after_fire");
                size_t tris = 0;
                for (const gt3r::scene::Mesh& mesh : m.meshes) {
                    tris += mesh.indices.size() / 3;
                    for (const gt3r::scene::Vertex& v : mesh.vertices)
                        zmin[w] = std::min(zmin[w], v.pos[2]), zmax[w] = std::max(zmax[w], v.pos[2]), ymax[w] = std::max(ymax[w], std::fabs(v.pos[1]));
                }
                CHECK(tris > 0 && ymax[w] >= 0);
            }
            if (model == 0) CHECK(zmin[0] > -0.05f && zmax[1] < 1.05f && zmax[1] > zmin[1]);
            else CHECK(ymax[0] < 1e-3f && ymax[1] < 1e-3f && zmin[0] > -0.25f && zmax[0] < 1.0f);
            longest = std::max(longest, model == 0 ? zmax[1] : 0.0f);
            std::printf("  model %d frame %d: z %.3f .. %.3f, its second key %.3f .. %.3f, |y| %.3f\n", model, k, double(zmin[0]), double(zmax[0]),
                        double(zmin[1]), double(zmax[1]), double(ymax[0]));
        }
    }
    CHECK(longest > 0.9f); // the flame at its longest: a metre
    // The Nismo 400R: two ends, side by side at the back, pointing straight back.
    if (const gt3r::Volume::Entry* e = disc->volume().find("car/lod/nism0001")) {
        const std::vector<race::ExhaustEnd> ends = race::read_exhaust_ends(disc->volume().read(*e));
        CHECK(ends.size() == 2);
        for (const race::ExhaustEnd& x : ends) CHECK(x.pos.z > 1.5f && std::fabs(x.pos.x) > 0.2f && x.dir.z > 0.99f);
    }
}
