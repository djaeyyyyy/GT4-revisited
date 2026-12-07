// A car's lamps (race/car_lamps.h) and a mod car's [lamps] section (the engine's race/car_lamp_list.h): the section
// read from a car file, and every disc car's lamps written as one and read back to the same lamps.

#include "test_framework.h"

#include "gt4r/formats/db/mod_cars.h"
#include "gt4r/formats/model/car_model.h"
#include "gt4r/race/car_lamps.h"

#include <cmath>
#include <string>

using namespace gt4r;

namespace {

Disc* first_gt4_disc() {
    for (const auto& disc : test::discs())
        if (disc->info().game == Game::GT4) return disc.get();
    return nullptr;
}

// format_lamps's text read back as a car file's [lamps] section is.
gt3r::race::ModLamps read_back(const std::string& text) {
    gt3r::race::ModLamps m;
    size_t at = text.find('\n') + 1; // (past "[lamps]")
    while (at < text.size()) {
        const size_t end = text.find('\n', at), eq = text.find('=', at);
        std::string e;
        if (gt3r::race::parse_lamps_key(m, text.substr(at, eq - 1 - at), text.substr(eq + 1, end - eq - 1), &e) != 1) {
            std::printf("  %s\n", e.c_str());
            CHECK(false);
        }
        at = end + 1;
    }
    return m;
}

} // namespace

TEST(mod_car_lamps_section) {
    const std::string car = "[car]\nlabel = lamps_26\nname = Lamps `26\ndonor = _350z_03\n[model]\nfile = models/own.glb\n[lamps]\n";
    std::string error;
    std::vector<std::string> warnings;
    std::optional<db::ModCarDef> d = db::parse_mod_car(car + "head = 0.62 0.62 2.07, -0.62 0.62 2.07\ntail = 0.62 0.86 -2.08 scale 1.5, -0.62 0.86 -2.08\n"
                                                             "brake_scale = 2.7 0.25\n",
                                                       &error, &warnings);
    CHECK(d && warnings.empty());
    if (d) {
        CHECK(d->lamps.lists[0] && d->lamps.lists[0]->size() == 2 && d->lamps.lists[1]->size() == 2 && !d->lamps.lists[2]);
        CHECK(d->lamps.scale[2] && (*d->lamps.scale[2])[1] == 0.25f);
    }
    // the sizes in metres the first [lamps] had: said, not read
    d = db::parse_mod_car(car + "head = 0 0.6 2\nbrake_size = 0.08 0.05\n", &error, &warnings);
    CHECK(d && warnings.size() == 1 && warnings[0].find("brake_scale") != std::string::npos);
    CHECK(!db::parse_mod_car(car + "head = 0 0.6\n", &error) && error.find("[lamps] head") != std::string::npos);
}

TEST(car_lamps_round_trip_disc) {
    Disc* disc = first_gt4_disc();
    if (!disc) SKIP("no Gran Turismo 4 disc");
    gt3r::Volume& vol = disc->volume();
    size_t cars = 0, lamps = 0, flashing = 0, spoiler = 0;
    for (const std::string& name : vol.list_dir("car/lod/")) {
        if (name.empty() || name.back() == '/' || name.find('.') != std::string::npos) continue;
        const gt3r::Volume::Entry* e = vol.find("car/lod/" + name);
        if (!e) continue;
        const Bytes file = vol.read(*e);
        if (!car::CarFile::is_car(file)) continue;
        const gt3r::race::LampDefs defs = race::read_car_lamps(file, car::CarFile::parse(file).info);
        ++cars;
        // read back against no body car: whole lamps need none
        std::vector<std::string> warnings;
        const gt3r::race::LampDefs back = gt3r::race::resolve_lamps(read_back(gt3r::race::format_lamps(defs, 0.13f)), {}, 0.13f, &warnings);
        CHECK(warnings.empty());
        for (size_t l = 0; l < 3; ++l) {
            CHECK(back[l].size() == defs[l].size());
            for (size_t i = 0; i < back[l].size() && i < defs[l].size(); ++i) {
                const gt3r::race::LampDef &a = back[l][i], &b = defs[l][i];
                const auto same = [](const gt3r::render::Vec3& x, const gt3r::render::Vec3& y, float tol) {
                    return std::fabs(x.x - y.x) <= tol && std::fabs(x.y - y.y) <= tol && std::fabs(x.z - y.z) <= tol;
                };
                const bool ok = same(a.rec.pos, b.rec.pos, 1e-6f) && same(a.rec.test, b.rec.test, 1e-6f) && same(a.rec.view_axis, b.rec.view_axis, 0) &&
                                same(a.rec.xaxis, b.rec.xaxis, 0) && a.rec.a == b.rec.a && a.rec.b == b.rec.b && a.rec.rgb == b.rec.rgb &&
                                a.rec.exponent == b.rec.exponent && a.rec.fade == b.rec.fade && a.flash == b.flash &&
                                (!b.flash || a.flash_phase == b.flash_phase) && a.spoiler == b.spoiler;
                if (!ok) std::printf("  car/lod/%s: list %zu lamp %zu read back differently\n", name.c_str(), l, i);
                CHECK(ok);
                ++lamps, flashing += b.flash != 0, spoiler += b.spoiler;
            }
        }
    }
    std::printf("  %zu cars, %zu lamps (%zu flashing, %zu on a spoiler)\n", cars, lamps, flashing, spoiler);
    CHECK(cars > 500);
}
