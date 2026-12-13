// Every race car body's levels of detail on the US disc (race/car_lods.h): what each level of the body program's
// switch draws without the wheels' callbacks. docs/formats/model.md "The second entry point".

#include "test_framework.h"

#include "gt4r/formats/model/car_model.h"
#include "gt4r/formats/model/mdls.h"
#include "gt4r/race/car_lods.h"

#include <cmath>
#include <cstdio>
#include <string>

using namespace gt4r;

TEST(car_body_size_level) {
    // Level 0 above the limit, 1 above 0.33 of it; half the limit (the followed car's) keeps each level twice as far.
    const auto at = [](float depth, float k, float limit) { return race::size_level(k * 3.0f / depth, limit); };
    CHECK(at(10.7f, 721.2f, 200) == 0 && at(10.9f, 721.2f, 200) == 1);
    CHECK(at(32.7f, 721.2f, 200) == 1 && at(32.9f, 721.2f, 200) == 2);
    CHECK(at(21.5f, 721.2f, 100) == 0 && at(21.7f, 721.2f, 100) == 1);
    CHECK(at(65.4f, 721.2f, 100) == 1 && at(65.7f, 721.2f, 100) == 2);
    CHECK(at(7.3f, 540.9f, 220) == 0 && at(7.5f, 540.9f, 220) == 1); // (Prologue's factor)
}

TEST(car_body_shown_level) {
    // Every level drawn: the program's own; an empty middle level: the farther one; the farther ones empty: the nearer.
    const bool all[3] = {true, true, true}, middle[3] = {true, false, true}, near_only[3] = {true, false, false};
    for (int k = 0; k < 3; ++k) CHECK((race::shown_level(k, 3, all, 3)) == (k));
    CHECK((race::shown_level(1, 3, middle, 3)) == (2));
    CHECK((race::shown_level(2, 3, near_only, 3)) == (0));
    CHECK((race::shown_level(2, 2, all, 3)) == (1)); // (clamped to the body's levels)
    CHECK((race::shown_level(0, 1, near_only, 3)) == (0));
}

TEST(disc_car_body_levels) {
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        int files = 0, switches = 0, wheel_faces = 0, first = 0;
        std::string missing;
        for (const std::string& name : disc->volume().list_dir("car/lod")) {
            if (name.empty() || name.find('.') != std::string::npos || name.back() == '/') continue;
            const gt3r::Volume::Entry* e = disc->volume().find("car/lod/" + name);
            if (!e) continue;
            const Bytes f = disc->volume().read(*e);
            if (!car::CarFile::is_car(f)) continue;
            ++files;
            const race::BodyLods l = race::body_lods(f);
            if (l.has_switch) {
                ++switches;
                CHECK(l.levels >= 1 && l.levels <= 4);
                CHECK(std::fabs(l.size - 3.0f) < 1e-4f);
            }
            wheel_faces += l.wheel_face ? 1 : 0;
            // (The body's switch is the program's first on the bodies whose far level draws its own wheels; on the others
            // it follows the wheels' constructs and their switches.)
            if (l.has_switch && !l.switches.empty() && l.switches[0].centre[1] == l.centre[1] && l.switches[0].centre[2] == l.centre[2]) ++first;
            if (l.any_missing()) missing += (missing.empty() ? "" : " ") + name;
            if (name == "benz0001") {
                // The disc's own body: level 1 draws the four wheels' callbacks and nothing else (its table's second
                // entry jumps past the far level to the end), level 2 its wheels alone (256 triangles, 1.12 m tall:
                // the rear wheels' height); only level 0 draws the body, and the race view shows it at every distance.
                CHECK((l.level.size()) == (size_t(3)));
                if (l.level.size() == 3) {
                    CHECK(l.level[0].triangles > 4000 && !l.level[0].missing);
                    CHECK((l.level[1].triangles) == (0));
                    CHECK(l.level[1].missing && l.level[2].missing);
                    CHECK(l.level[2].triangles > 200 && l.level[2].extent[1] < 1.2f);
                    // The race view shows level 0 wherever the program would pick 1 or 2 (a choice: the program draws
                    // the wheels alone there).
                    const bool drawn[3] = {!l.level[0].missing, !l.level[1].missing, !l.level[2].missing};
                    for (int k = 0; k < 3; ++k) CHECK((race::shown_level(k, 3, drawn, 3)) == (0));
                }
            }
        }
        std::printf("  car/lod: %d car files, %d with a level switch at the program's top level (%d its first), %d far levels with their own wheels; a level without a body: %s\n", files, switches, first, wheel_faces,
                    missing.c_str());
        CHECK((files) == (807));
        // (789 have it first, 785 of them with nothing before it but render states; 16 after the four wheels' constructs,
        // whose switches are their own; chry0001 and toyt0030 have none outside the wheels: one level.)
        CHECK((switches) == (805));
        CHECK((wheel_faces) == (785));
        CHECK((first) == (789));
        CHECK((missing) == (std::string("benz0001")));
        ran = true;
    }
    if (!ran) SKIP("no US disc");
}

TEST(disc_wheel_face_sets) {
    // The still face set each wheel's levels ask for (mdls::Scene::wheel_face), the turning one after it: 3, 5, 7 on 714 of
    // the 727 wheel sets of 9 or 15 texture sets; on those of 15 the rear wheels' own 9, 11, 13 on 46 (the 787B's gold rear
    // wheels) and the right wheels' own on 25. docs/formats/model.md "Wheels and tires".
    if (test::discs().empty()) SKIP("set GT4R_DISC");
    bool ran = false;
    for (const auto& disc : test::discs()) {
        if (disc->info().serial.rfind("SCUS_973.28", 0) != 0) continue;
        const std::vector<u16> front{3, 5, 7}, rear{9, 11, 13};
        int sets = 0, same = 0, rear_own = 0, right_own = 0, bad = 0;
        std::string mazd0013;
        for (const std::string& name : disc->volume().list_dir("car/lod")) {
            if (name.empty() || name.find('.') != std::string::npos || name.back() == '/') continue;
            const gt3r::Volume::Entry* e = disc->volume().find("car/lod/" + name);
            if (!e) continue;
            const Bytes f = disc->volume().read(*e);
            if (!car::CarFile::is_car(f)) continue;
            const car::CarFile c = car::CarFile::parse(f);
            if (!c.wheel) continue;
            ++sets;
            const ByteSpan set = ByteSpan(f).subspan(c.wheel);
            const mdls::Header h = mdls::read_header(set);
            std::string kind;
            for (u32 m = 0; m < 4 && m < h.models; ++m) {
                const std::vector<u16> ids = mdls::one_case_switches(set, m);
                for (u16 id : ids) bad += id >= 3 && id % 2 == 1 && u32(id) + 1 < h.texture_sets ? 0 : 1;
                kind += ids == front ? "f" : ids == rear ? "r" : "-";
            }
            same += kind == "ffff" ? 1 : 0;
            rear_own += h.texture_sets == 15 && kind == "ffrr" ? 1 : 0;
            right_own += h.texture_sets == 15 && kind == "frfr" ? 1 : 0;
            if (name == "mazd0013") mazd0013 = kind;
        }
        std::printf("  car/lod: %d wheel sets, %d with 3, 5, 7 on every wheel, %d the rear wheels' own, %d the right wheels' own\n", sets, same,
                    rear_own, right_own);
        CHECK((bad) == (0));
        CHECK((same) == (714));
        CHECK((rear_own) == (46));
        CHECK((right_own) == (25));
        CHECK((mazd0013) == (std::string("ffrr")));
        ran = true;
    }
    if (!ran) SKIP("no US disc");
}

TEST(mod_car_body_levels) {
    // A mod's body of its own: all three levels, one alone, and files that leave one out (the next nearer is drawn).
    const auto at = [](std::array<bool, 4> drawn) {
        return std::array<int, 3>{race::own_level(0, drawn.data(), 4), race::own_level(1, drawn.data(), 4), race::own_level(2, drawn.data(), 4)};
    };
    using Levels = std::array<int, 3>;
    CHECK(at({true, true, true, false}) == (Levels{0, 1, 2}));
    CHECK(at({true, false, false, false}) == (Levels{0, 0, 0}));
    CHECK(at({true, true, false, false}) == (Levels{0, 1, 1}));
    CHECK(at({true, false, true, false}) == (Levels{0, 0, 2}));
}
